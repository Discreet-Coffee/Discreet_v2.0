// ============================================================================
// config_page.js  -  the settings page. The allowed ranges come from the machine
// (/api/limits), so they can never differ from what the machine enforces.
// ============================================================================
const NUMBER_FIELDS = ['pidKp', 'pidKi', 'pidKd', 'brewTempC', 'tempOffsetC', 'steamTempC', 'targetWeightG', 'weightOffsetG'];
const $ = (id) => document.getElementById(id);

function showMessage(id, text, kind) {
  const node = $(id);
  node.textContent = text;
  node.className = 'message' + (kind ? ' ' + kind : '');
}

async function loadLimits() {
  const limits = await api.limits();
  limits.settings.forEach((spec) => {
    const input = $(spec.key);
    if (input && input.type === 'number') {
      input.min = spec.min;
      input.max = spec.max;
      input.placeholder = String(spec.default);
    }
    document.querySelectorAll('[data-hint-for="' + spec.key + '"]').forEach((hint) => {
      hint.textContent = 'Allowed ' + spec.min + ' to ' + spec.max + (spec.unit ? ' ' + spec.unit : '') + ', default ' + spec.default + '.';
    });
  });
  $('wifiSsid').maxLength = limits.wifi.ssidMaxLength;
  $('wifiPassword').maxLength = limits.wifi.passwordMaxLength;
}

async function loadConfig() {
  const config = await api.getConfig();
  $('wifiSsid').value = config.wifiSsid || '';
  $('wifiPassword').value = config.wifiPassword || '';
  // On the machine's own network the saved password is not sent (anyone can join it): blank keeps it
  $('wifiPassword').placeholder = config.wifiPasswordHidden ? 'Hidden on the machine\'s own Wi-Fi. Leave blank to keep it' : '';
  NUMBER_FIELDS.forEach((key) => { if (config[key] !== undefined) $(key).value = config[key]; });
  $('pidOnly').checked = !!config.pidOnly;
}

async function saveConfig() {
  const config = { wifiSsid: $('wifiSsid').value, wifiPassword: $('wifiPassword').value, pidOnly: $('pidOnly').checked };
  NUMBER_FIELDS.forEach((key) => { if ($(key).value !== '') config[key] = Number($(key).value); });
  try {
    const answer = await api.saveConfig(config);
    if (answer.result === 'savedWithDefaults') {
      showMessage('saveMessage', 'Saved, but some values were outside the allowed range and were reset to their defaults.', 'warn');
    } else {
      showMessage('saveMessage', 'Configuration saved.', 'ok');
    }
    await loadConfig();
  } catch (error) {
    showMessage('saveMessage', 'Save failed: ' + error.message, 'error');
  }
}

async function runCalibration() {
  const known = Number($('knownWeight').value);
  try {
    await api.calibrate(known);
  } catch (error) {
    showMessage('calibrationMessage', error.message, 'error');
    return;
  }
  showMessage('calibrationMessage', 'Calibrating, keep the weight still...', 'warn');
  for (let i = 0; i < 20; i++) {
    await new Promise((resolve) => setTimeout(resolve, 500));
    const state = await api.calibration();
    if (state.state === 'done') {
      showMessage('calibrationMessage', 'Calibrated and saved (factor ' + state.factor.toFixed(2) + ').', 'ok');
      await loadConfig();
      return;
    }
    if (state.state === 'failed') {
      showMessage('calibrationMessage', state.message, 'error');
      return;
    }
  }
  showMessage('calibrationMessage', 'No answer from the machine.', 'error');
}

async function tare() {
  try {
    await api.command('tare');
    showMessage('calibrationMessage', 'Scale zeroed.', 'ok');
  } catch (error) {
    showMessage('calibrationMessage', 'Tare failed: ' + error.message, 'error');
  }
}

window.addEventListener('load', async () => {
  $('saveButton').addEventListener('click', saveConfig);
  $('calibrateButton').addEventListener('click', runCalibration);
  $('tareButton').addEventListener('click', tare);
  try {
    await loadLimits();
    await loadConfig();
  } catch (error) {
    showMessage('saveMessage', 'Could not load the configuration: ' + error.message, 'error');
  }
});
