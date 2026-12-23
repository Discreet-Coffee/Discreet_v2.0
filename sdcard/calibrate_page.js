// ============================================================================
// calibrate_page.js  -  calibrating predicted weight (calibrate.html; the machine side
// is flow_lab.h, GET/POST /api/flowtest). Three parts:
//   1. the pump test: START, brew switch on, it runs Skorch's 12 powers into a jug on
//      the scale; SAVE PUMP TEST makes the averages the flow table.
//   2. learning: every shot logged, cup weights from the scale, the pop-up or typed in
//      below; the machine refits after each one (2026-12-21). The first 5 keep it on.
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

  function inUse(m) {
    return '<b>' + (m.ready ? 'Switched on' : 'Switched off') + '</b>. Learning: <b>' + (m.learning ? 'on' : 'off') + '</b>.<br>' +
      'Numbers: <b>' + (m.builtIn ? 'built in (Skorch\'s machine)' : 'your own (predict.json)') + '</b>. ' +
      'Held back: ' + f1(m.retainG) + ' g + ' + f2(m.highLossGPerS) + ' g/s above ' + f1(m.highBar) + ' bar.';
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
    let t = fl.armed && !j.live.brewSwitchOn ? 'Now turn the brew switch on within 10 seconds, and leave it on' : fl.phase === 'idle' && !fl.armed && !fl.forgotten ? '' : fl.message;
    if (fl.phase === 'pump' || fl.phase === 'drain') t += ': ' + f1(fl.liveG) + ' g';
    if (!fl.scale && !running) t = t || 'No scale answering: connect the Bluetooth scale, or check the load cell';
    $('flowStatus').textContent = Date.now() < noteUntil ? noteText : t;
    $('flowStart').classList.toggle('dimmed', running || fl.armed);
    $('flowSave').disabled = !j.flowFit.ok || running;
  }

  function showShots(j) {
    const lg = j.log, sf = j.shotFit, ln = j.learn || { shots: 0, need: 5, done: true };
    const locked = !!j.model.ready && !ln.done;            // the first learning stays on until 5 shots
    $('logSwitch').checked = !!lg.on;
    $('logSwitch').disabled = locked;
    let st = lg.logging ? 'Logging this shot...' : lg.on ? 'Learning: pull a shot' : '';
    if (locked) st += (st ? '. ' : '') + ln.shots + ' of ' + ln.need + ' shots: learning stays on until ' + ln.need;
    $('logStatus').textContent = st;
    const shots = lg.shots || [];
    $('shotTable').classList.toggle('hidden', !shots.length);
    if (!typing) {
      $('shotTable').tBodies[0].innerHTML = shots.map((s, i) => {
        const cup = s.cupG >= 0 ? s.cupG : s.scaleG >= 0 ? s.scaleG : null;
        return '<tr' + (s.used === false ? ' class="unused"' : '') + '><td>' + (i + 1) + '</td><td>' + f1(s.seconds) + '</td><td>' + f1(s.highS || 0) + '</td><td>' + f1(s.pumpedG) +
          '</td><td>' + f1(s.predictedG) + '</td><td><input type="number" step="0.1" min="0" data-shot="' + i + '" value="' +
          (cup === null ? '' : f1(cup)) + '" placeholder="g"></td></tr>';
      }).join('');
    }
    $('unusedNote').classList.toggle('hidden', !shots.some((s) => s.used === false && (s.cupG >= 0 || s.scaleG >= 0)));
    // the numbers are refitted after every shot that counts (the newest 20), so the fit is what is in use
    $('fit').innerHTML = sf.shots ? 'With the numbers in use, the last ' + (sf.shots > 1 ? sf.shots + ' shots are' : 'shot is') +
      ' off by about <b class="ok">' + f1(sf.rmsNowG) + ' g</b>.' : '';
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
    act({ action: 'arm' }, 'Ready: portafilter out, jug on the scale, then brew switch on within 10 seconds');
  });
  $('flowStop').addEventListener('click', () => act({ action: 'stop' }, 'Stopped'));
  $('flowSave').addEventListener('click', () => {
    // the shots so far were counted with the old pump numbers: the machine forgets them and learns again
    const learnt = last && last.shotFit.shots > 0;
    if (learnt && !confirm('Use this pump test? The learning starts again: the shots so far were counted with the old pump numbers.')) return;
    act({ action: 'saveFlow' }, learnt ? 'Saved: the pump test is in use. Learning starts again' : 'Saved: the pump test is now the flow table');
  });
  $('flowClear').addEventListener('click', () => {
    if (confirm('Clear the pump test results and the logged shots from this list? (The files on the card stay.)')) act({ action: 'clear' }, 'Cleared');
  });
  $('logSwitch').addEventListener('change', (e) => act({ action: 'log', on: e.target.checked }));
  $('builtIn').addEventListener('click', () => {
    if (confirm('Go back to the built-in numbers? Your saved pump test and learnt numbers are deleted, and the learning starts again.')) act({ action: 'builtIn' }, 'Back to the built-in numbers');
  });
  // a typed cup weight is sent when the box is left (or Enter), if it was changed. 0 leaves the shot out
  const table = $('shotTable');
  table.addEventListener('focusin', () => { typing = true; });
  table.addEventListener('focusout', (e) => {
    typing = false;
    const i = e.target.dataset && e.target.dataset.shot;
    const g = parseFloat(e.target.value);
    if (i !== undefined && g >= 0 && e.target.value !== e.target.defaultValue) act({ action: 'cup', shot: Number(i), grams: g });
  });
  table.addEventListener('keydown', (e) => { if (e.key === 'Enter') e.target.blur(); });

  refresh();
  setInterval(refresh, 700);
})();
