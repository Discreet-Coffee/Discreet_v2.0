// ============================================================================
// calibrate_page.js  -  calibrating predicted weight (calibrate.html; the machine side
// is flow_lab.h, GET/POST /api/flowtest). Three parts:
//   1. the pump test: START, brew switch on, it runs Skorch's 12 powers into a jug on
//      the scale; SAVE PUMP TEST makes the averages the flow table.
//   2. test shots: LOG SHOTS on, pull shots, type in any cup weights the scale did not
//      catch; once 4 have a weight, SAVE SHOT FIT.
//   3. back to the built-in numbers.
// The fits are worked out on the machine (the touchscreen shows the same).
// ============================================================================
(() => {
  const $ = (id) => document.getElementById(id);
  let busy = false, last = null, noteText = '', noteUntil = 0, typing = false;
  const note = (t) => { noteText = t; noteUntil = Date.now() + 5000; $('flowStatus').textContent = t; };

  const call = async (method, body) => {
    const r = await fetch('/api/flowtest', method === 'GET' ? {} :
      { method, headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) });
    let j = {}; try { j = await r.json(); } catch (e) { /* none */ }
    if (!r.ok) throw new Error(j.error || r.statusText);
    return j;
  };
  const f1 = (v) => (Math.round(v * 10) / 10).toFixed(1);
  const f2 = (v) => (Math.round(v * 100) / 100).toFixed(2);
  const sign = (v) => (v > 0 ? '+' : '') + f1(v);

  function inUse(m) {
    return '<b>' + (m.ready ? 'Switched on' : 'Switched off') + '</b>. Ask the cup weight: <b>' + (m.ask ? 'on' : 'off') + '</b>.<br>' +
      'Numbers: <b>' + (m.builtIn ? 'built in (Skorch\'s machine)' : 'your own (predict.json)') + '</b>. ' +
      'Held back: ' + f1(m.retainG) + ' g + ' + f2(m.highLossGPerS) + ' g/s above ' + f1(m.highBar) + ' bar. ' +
      'Learnt trim: ' + sign(m.trimG) + ' g.';
  }

  function showFlow(j) {
    const fl = j.flow, inTable = {}, measured = {};
    (j.model.table || []).forEach((r) => { inTable[r.power] = r.gPerS; });
    if (j.flowFit.ok) j.flowFit.table.forEach((r) => { measured[r.power] = r.gPerS; });
    const powers = Object.keys(Object.assign({}, inTable, measured)).map(Number).sort((a, b) => a - b);
    const body = $('flowTable').tBodies[0];
    body.innerHTML = powers.map((p) => '<tr><td>' + p + '</td><td>' + (p in measured ? f2(measured[p]) : '') +
      '</td><td>' + (p in inTable ? f2(inTable[p]) : '') + '</td></tr>').join('');
    $('flowTable').classList.remove('hidden');
    const running = ['settle', 'zero', 'pump', 'drain'].includes(fl.phase);
    let t = fl.armed && !j.live.brewSwitchOn ? 'Now turn the brew switch on, and leave it on' : fl.phase === 'idle' && !fl.armed ? '' : fl.message;
    if (fl.phase === 'pump' || fl.phase === 'drain') t += ': ' + f1(fl.liveG) + ' g';
    if (!fl.scale && !running) t = t || 'No scale answering: connect the Bluetooth scale, or check the load cell';
    $('flowStatus').textContent = Date.now() < noteUntil ? noteText : t;
    $('flowStart').classList.toggle('dimmed', running || fl.armed);
    $('flowSave').disabled = !j.flowFit.ok || running;
  }

  function showShots(j) {
    const lg = j.log, sf = j.shotFit;
    $('logSwitch').checked = !!lg.on;
    $('logStatus').textContent = lg.logging ? 'Logging this shot...' : lg.on ? 'Logging: pull a shot' : '';
    const shots = lg.shots || [];
    $('shotTable').classList.toggle('hidden', !shots.length);
    if (!typing) {
      $('shotTable').tBodies[0].innerHTML = shots.map((s, i) => {
        const cup = s.cupG >= 0 ? s.cupG : s.scaleG >= 0 ? s.scaleG : null;
        return '<tr><td>' + (i + 1) + '</td><td>' + f1(s.seconds) + '</td><td>' + f1(s.highS || 0) + '</td><td>' + f1(s.pumpedG) +
          '</td><td>' + f1(s.predictedG) + '</td><td><input type="number" step="0.1" min="0" data-shot="' + i + '" value="' +
          (cup === null ? '' : f1(cup)) + '" placeholder="g"></td></tr>';
      }).join('');
    }
    let fit = '';
    if (sf.shots) fit = 'In use, these shots are off by about ' + f1(sf.rmsNowG) + ' g.';
    if (sf.ok) fit += ' <b class="ok">With the fit: about ' + f1(sf.rmsFitG) + ' g</b> (' + f1(sf.retainG) + ' g + ' + f2(sf.highLossGPerS) + ' g/s above 7 bar).';
    else fit += (fit ? ' ' : '') + (sf.needShots - sf.shots > 0 ? (sf.needShots - sf.shots) + ' more shot' + (sf.needShots - sf.shots > 1 ? 's' : '') + ' with a cup weight to go.' : '');
    $('fit').innerHTML = fit;
    $('shotSave').disabled = !sf.ok;
  }

  function show(j) {
    last = j;
    $('inUse').innerHTML = inUse(j.model);
    showFlow(j);
    showShots(j);
  }

  async function refresh() {
    if (busy) return;
    busy = true;
    try { show(await call('GET')); }
    catch (e) { $('inUse').textContent = 'No answer from the machine'; }
    finally { busy = false; }
  }

  async function act(body, done) {
    try { await call('POST', body); } catch (e) { note('Not done: ' + e.message); return; }
    if (done) note(done);
    refresh();
  }

  $('flowStart').addEventListener('click', () => {
    if (last && last.live.brewSwitchOn) { note('Turn the brew switch off first'); return; }
    act({ action: 'arm' }, 'Ready: portafilter out, jug on the scale, then brew switch on');
  });
  $('flowStop').addEventListener('click', () => act({ action: 'stop' }, 'Stopped'));
  $('flowSave').addEventListener('click', () => act({ action: 'saveFlow' }, 'Saved: the pump test is now the flow table'));
  $('flowClear').addEventListener('click', () => {
    if (confirm('Clear the pump test results and the logged shots from this list? (The files on the card stay.)')) act({ action: 'clear' }, 'Cleared');
  });
  $('logSwitch').addEventListener('change', (e) => act({ action: 'log', on: e.target.checked }));
  $('shotSave').addEventListener('click', () => act({ action: 'saveShots' }, 'Saved: the shot fit is in use, and the trim is back to 0'));
  $('builtIn').addEventListener('click', () => {
    if (confirm('Go back to the built-in numbers? Your saved pump test and shot fit are deleted, and the trim goes back to 0.')) act({ action: 'builtIn' }, 'Back to the built-in numbers');
  });
  // a typed cup weight is sent when the box is left (or Enter)
  const table = $('shotTable');
  table.addEventListener('focusin', () => { typing = true; });
  table.addEventListener('focusout', (e) => {
    typing = false;
    const i = e.target.dataset && e.target.dataset.shot;
    const g = parseFloat(e.target.value);
    if (i !== undefined && g > 0) act({ action: 'cup', shot: Number(i), grams: g });
  });
  table.addEventListener('keydown', (e) => { if (e.key === 'Enter') e.target.blur(); });

  refresh();
  setInterval(refresh, 700);
})();
