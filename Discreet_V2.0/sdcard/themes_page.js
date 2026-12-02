// The theme manager. A theme is any .css file on the card except global.css (the
// theme in use) and base.css (the page layout).
const NOT_THEMES = ['global.css', 'base.css'];

async function loadThemeList() {
  const container = document.getElementById('themeList');
  container.textContent = '';
  let files, current;
  try {
    [files, current] = await Promise.all([api.files(), api.currentTheme()]);
  } catch (error) {
    container.textContent = 'Could not read the theme list.';
    return;
  }
  const currentName = String((current && current.raw) || '').trim();
  files
    .filter((file) => file.name.endsWith('.css') && !NOT_THEMES.includes(file.name))
    .forEach((file) => {
      const row = document.createElement('div');
      row.className = 'file-entry';
      const name = document.createElement('strong');
      name.textContent = file.name;
      const apply = document.createElement('button');
      apply.className = 'apply-btn';
      if (file.name === currentName) {
        apply.textContent = '[ACTIVE]';
        apply.classList.add('active-theme');
      } else {
        apply.textContent = '[Apply]';
        apply.addEventListener('click', () => applyTheme(file.name));
      }
      row.append(name, apply);
      container.appendChild(row);
    });
}

async function applyTheme(name) {
  try {
    await api.applyTheme(name);
  } catch (error) {
    alert(error.message);
    return;
  }
  location.href = '/?t=' + Date.now();
}

window.addEventListener('load', loadThemeList);
