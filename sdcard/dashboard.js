// ============================================================================
// dashboard.js  -  the main page. Asks the machine for its status, shows it, and
// sends the button presses back.
//
// It asks for the next status only after the last answer has come back (the old
// page asked four times a second whatever happened, which piled up requests),
// and it stops asking while the page is hidden.
// ============================================================================
const POLL_MS = 250;

const el = (id) => document.getElementById(id);

function setText(id, text) {
  const node = el(id);
  if (node) node.textContent = text;
}

function showOnline(online) {
  const dot = el('connectionDot');
  if (dot) dot.classList.toggle('online', online);
  setText('connectionText', online ? 'Connected' : 'Machine not reachable');
}

function render(s) {
  setText('pressureBar', s.pressureBar.toFixed(2));
  setText('pumpPower', s.pumpPower);
  setText('shotSeconds', s.shotSeconds);
  setText('weightText', s.scaleOn ? s.weightG.toFixed(1) + ' g' : '--');

  setText('brewTemp', Math.trunc(s.targetTempC) + '\u00b0C');
  setText('extractionPressure', s.live.extractionPressureBar + ' Bar');
  setText('preinfusionTime', s.live.preinfusionS + ' S');
  setText('preinfusionPressure', s.live.preinfusionPressureBar + ' Bar');
  setText('targetWeight', s.settings.targetWeightG + ' g');
  setText('bloomTime', s.live.bloomS + ' S');
  setText('pidValues', s.settings.pidKp + ' Kp - ' + s.settings.pidKi + ' Ki - ' + s.settings.pidKd + ' Kd');

  gaugeView.set(s.pressureBar);
  chartView.add(new Date().toLocaleTimeString(), s.temperatureC, s.pressureBar, s.targetTempC, s.weightG, s.settings.targetWeightG);
}

async function poll() {
  if (!document.hidden) {
    try {
      render(await api.status());
      showOnline(true);
    } catch (error) {
      console.error('Status failed', error);
      showOnline(false);
    }
  }
  setTimeout(poll, POLL_MS);
}

// Buttons carry what they do in data attributes:
//   data-adjust="targetWeightG" data-delta="1"      a + or - button
//   data-command="tare"                             steamOn, steamOff, pumpPause, pumpResume, tare
async function onButton(event) {
  const button = event.target.closest('button');
  if (!button) return;
  try {
    if (button.dataset.adjust) await api.adjust(button.dataset.adjust, Number(button.dataset.delta));
    else if (button.dataset.command) await api.command(button.dataset.command);
    else return;
    render(await api.status());
  } catch (error) {
    console.error('Button failed', error);
  }
}

window.addEventListener('load', () => {
  gaugeView.create(el('gauge'));
  chartView.create(el('tempChart'));
  document.body.addEventListener('click', onButton);
  poll();
});
