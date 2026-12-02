// The file manager. File names are put on the page as text, never as HTML, so a
// strange file name cannot run anything in the browser.
const $ = (id) => document.getElementById(id);

async function loadFileList() {
  const container = $('fileList');
  container.textContent = '';
  let files;
  try {
    files = await api.files();
  } catch (error) {
    container.textContent = 'Could not read the file list.';
    return;
  }
  if (files.length === 0) {
    container.textContent = 'No files found';
    return;
  }
  files.forEach((file) => {
    const row = document.createElement('div');
    row.className = 'file-entry';
    const name = document.createElement('strong');
    name.textContent = file.name;
    const size = document.createElement('span');
    size.textContent = ' (' + file.size + ' bytes)';
    const remove = document.createElement('button');
    remove.className = 'delete-btn';
    remove.textContent = '[Delete]';
    remove.addEventListener('click', () => deleteFile(file.name));
    row.append(name, size, remove);
    container.appendChild(row);
  });
}

async function deleteFile(name) {
  if (!confirm('Are you sure you want to delete "' + name + '"?')) return;
  try {
    await api.deleteFile(name);
  } catch (error) {
    alert(error.message);
  }
  loadFileList();
}

window.addEventListener('load', () => {
  if (window.location.search.includes('success=1')) {
    $('status').textContent = 'File uploaded successfully.';
    setTimeout(() => history.replaceState(null, '', '/upload.html'), 3000);
  }
  $('fileUpload').addEventListener('change', (event) => {
    const file = event.target.files[0];
    $('fileName').textContent = file ? file.name : 'No file chosen';
  });
  loadFileList();
});
