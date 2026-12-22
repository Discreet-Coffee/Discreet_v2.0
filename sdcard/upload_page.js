// The file manager (upload.html). Uploads the chosen files one after another to
// POST /api/files/upload, lists the card (GET /api/files) and deletes (DELETE
// /api/files?name=, tap DELETE then CONFIRM). File names are put on the page as
// text, never as HTML, so a strange file name cannot run anything in the browser.
const $ = (id) => document.getElementById(id);
let chosen = [];
let busy = false;

function sizeText(bytes) {
  if (bytes < 1024) return bytes + ' B';
  if (bytes < 1024 * 1024) return (bytes / 1024).toFixed(1) + ' KB';
  return (bytes / 1024 / 1024).toFixed(1) + ' MB';
}

function say(text, kind) {
  const s = $('status');
  s.textContent = text;
  s.className = 'sub small ' + (kind || '');
}

function showChosen() {
  $('chosen').textContent = chosen.length ? chosen.map((f) => f.name + ' (' + sizeText(f.size) + ')').join(', ') : 'No files chosen';
}

async function uploadOne(file) {
  const body = new FormData();
  body.append('upload', file, file.name);
  const response = await fetch('/api/files/upload', { method: 'POST', body });
  if (!response.ok) throw new Error((await response.text()) || 'the machine said ' + response.status);
}

async function uploadAll() {
  if (busy) return;
  if (!chosen.length) { say('Choose some files first.', 'bad'); return; }
  busy = true;
  $('upload').classList.add('dimmed');
  let done = 0;
  const failed = [];
  for (const file of chosen) {
    say('Uploading ' + file.name + ' (' + (done + failed.length + 1) + ' of ' + chosen.length + ')...');
    try { await uploadOne(file); done++; }
    catch (e) { failed.push(file.name); }                 // a shot running drops the connection
  }
  if (failed.length) say(done + ' uploaded. Not uploaded: ' + failed.join(', ') + '. Is a shot running? Try again.', 'bad');
  else say(done === 1 ? 'Uploaded.' : 'All ' + done + ' uploaded.', 'ok');
  chosen = [];
  $('fileUpload').value = '';
  showChosen();
  $('upload').classList.remove('dimmed');
  busy = false;
  loadFileList();
}

async function loadFileList() {
  const list = $('fileList');
  let files;
  try {
    files = await api.files();
  } catch (error) {
    list.textContent = 'Could not read the file list. Is the SD card in?';
    return;
  }
  list.textContent = '';
  files.sort((a, b) => a.name.localeCompare(b.name));
  $('total').textContent = files.length + ' files, ' + sizeText(files.reduce((t, f) => t + f.size, 0));
  if (files.length === 0) { list.textContent = 'No files on the card.'; return; }
  files.forEach((file) => {
    const row = document.createElement('div');
    row.className = 'file-row';
    const name = document.createElement('div');
    name.className = 'file-name';
    name.textContent = file.name;
    const size = document.createElement('div');
    size.className = 'file-size';
    size.textContent = sizeText(file.size);
    const remove = document.createElement('button');
    remove.type = 'button';
    remove.className = 'btn plain';
    remove.textContent = 'DELETE';
    remove.addEventListener('click', () => deleteFile(file.name, remove));
    row.append(name, size, remove);
    list.appendChild(row);
  });
}

// first tap: CONFIRM (red) for 3 seconds; second tap deletes
async function deleteFile(name, button) {
  if (!button.classList.contains('confirm')) {
    button.classList.add('confirm');
    button.textContent = 'CONFIRM';
    setTimeout(() => { button.classList.remove('confirm'); button.textContent = 'DELETE'; }, 3000);
    return;
  }
  try {
    await api.deleteFile(name);
    say('Deleted ' + name + '.', 'ok');
  } catch (error) {
    say('Could not delete ' + name + ': ' + error.message, 'bad');
  }
  loadFileList();
}

window.addEventListener('load', () => {
  $('choose').addEventListener('click', () => $('fileUpload').click());
  $('fileUpload').addEventListener('change', (event) => { chosen = Array.from(event.target.files); say(''); showChosen(); });
  $('upload').addEventListener('click', uploadAll);
  showChosen();
  loadFileList();
});
