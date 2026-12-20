// ============================================================================
// flowtest_page.js  -  TEMPORARY: the flow test and test shots for predicted
// weight (flowtest.html; the machine side is flow_lab.h). Remove both files once
// the numbers in the machine's config.h section 14 are measured.
// ============================================================================
(() => {
  const $ = (id) => document.getElementById(id);
  let opvRows = [];                   // the OPV test's readings so far: [seconds, bar, power]
  const get = () => fetch('/api/flowtest?opvFrom=' + opvRows.length).then((r) => r.json());
  const post = async (body) => {
    const r = await fetch('/api/flowtest', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) });
    if (!r.ok) { let m = r.statusText; try { m = (await r.json()).error || m; } catch (e) { /* plain */ } throw new Error(m); }
  };
  const f1 = (v) => (typeof v === 'number' && v >= 0 ? v.toFixed(1) : '');
  let last = null;
  let editing = false;                 // a grams box has focus: do not redraw the tables under it

  function say(text) { $('msg').textContent = text; }

  async function act(body) {
    try { await post(body); refresh(); } catch (e) { say('Not done: ' + e.message); }
  }

  function gramsBox(value, onSave) {
    const i = document.createElement('input');
    i.type = 'number'; i.step = '0.1'; i.min = '0'; i.placeholder = 'g';
    if (value >= 0) i.value = value.toFixed(1);
    i.addEventListener('focus', () => { editing = true; });
    i.addEventListener('blur', () => { editing = false; });
    i.addEventListener('change', () => { const g = parseFloat(i.value); if (g >= 0) onSave(g); });
    return i;
  }

  function cell(tr, content) {
    const td = document.createElement('td');
    if (content instanceof Node) td.appendChild(content); else td.textContent = content;
    tr.appendChild(td);
  }

  function kept(s) {
    const cup = s.cupG >= 0 ? s.cupG : s.scaleG;
    return cup >= 0 ? s.pumpedG - cup : null;
  }

  function report(j) {
    const lines = ['# Discreet ' + j.firmware + ' flow test', 'power,pumpSeconds,grams,gPerS,avgBar,maxBar,weighedBy'];
    j.flow.results.forEach((r) => {
      const s = r.pumpMs / 1000;
      lines.push([r.power, s.toFixed(2), f1(r.grams), r.grams >= 0 ? (r.grams / s).toFixed(3) : '', r.avgBar.toFixed(2), r.maxBar.toFixed(2), r.scale ? 'scale' : 'hand'].join(','));
    });
    lines.push('', '# test shots', 'file,pumpSeconds,avgBar,pumpedG,predictedG,scaleG,cupG,keptG');
    j.log.shots.forEach((s) => {
      const k = kept(s);
      lines.push(['shotlog_' + s.file + '.csv', s.seconds.toFixed(1), s.avgBar.toFixed(2), f1(s.pumpedG), f1(s.predictedG), f1(s.scaleG), f1(s.cupG), k === null ? '' : k.toFixed(1)].join(','));
    });
    return lines.join('\n');
  }

  // ---- OPV test: the pressure curve, with the moments marked
  function drawOpv(o) {
    if (o.rowCount < opvRows.length) opvRows = [];          // a new run started
    opvRows = opvRows.concat(o.rows);
    $('opvMsg').textContent = o.message;
    const c = $('opvChart'), g = c.getContext('2d'), W = c.width, H = c.height, L = 34, B = 22;
    const tMax = Math.max(10, Math.ceil(opvRows.length ? opvRows[opvRows.length - 1][0] : 0));
    const x = (t) => L + (t / tMax) * (W - L - 6), y = (b) => H - B - (b / 16) * (H - B - 6);
    g.clearRect(0, 0, W, H);
    g.font = '12px sans-serif'; g.fillStyle = '#888'; g.strokeStyle = '#8884'; g.lineWidth = 1;
    for (let b = 0; b <= 16; b += 2) { g.beginPath(); g.moveTo(L, y(b)); g.lineTo(W, y(b)); g.stroke(); g.fillText(b, 6, y(b) + 4); }
    for (let t = 0; t <= tMax; t += Math.max(1, Math.round(tMax / 10))) g.fillText(t + 's', x(t) - 6, H - 6);
    g.strokeStyle = '#E8462F'; g.setLineDash([6, 4]);                         // 12 bar: the OPV
    g.beginPath(); g.moveTo(L, y(12)); g.lineTo(W, y(12)); g.stroke();
    if (o.riseBarPerS > 0 && o.predict12Ms >= 0) {                            // the rise at the chosen power, carried on past 12 bar
      const m = o.riseBarPerS, t12 = o.predict12Ms / 1000, at = (t) => 12 + m * (t - t12);
      const tFrom = Math.max(0, t12 - 2 / m);                                 // from 10 bar
      const tTo = Math.min(tMax, Math.max(o.stopMs, o.waterMs, opvRows.length ? opvRows[opvRows.length - 1][0] * 1000 : 0, o.predict13Ms) / 1000);
      const t16 = t12 + 4 / m, tEnd = Math.min(tTo, t16);
      g.strokeStyle = '#2D7FF9'; g.lineWidth = 2; g.beginPath(); g.moveTo(x(tFrom), y(at(tFrom))); g.lineTo(x(tEnd), y(at(tEnd))); g.stroke(); g.lineWidth = 1;
      if (o.waterMs >= 0 && o.waterLineBar > 0) {                             // where the line is at WATER SEEN
        const wb = Math.min(16, o.waterLineBar); g.setLineDash([]); g.fillStyle = '#2D7FF9';
        g.beginPath(); g.arc(x(o.waterMs / 1000), y(wb), 5, 0, 7); g.fill(); g.fillText(o.waterLineBar.toFixed(1) + ' bar?', x(o.waterMs / 1000) + 8, y(wb) + 4);
      }
    }
    g.setLineDash([]);
    const mark = (ms, colour, label) => { if (ms < 0) return; const px = x(ms / 1000); g.strokeStyle = colour; g.fillStyle = colour;
      g.beginPath(); g.moveTo(px, 6); g.lineTo(px, H - B); g.stroke(); g.fillText(label, px + 3, 16); };
    mark(o.topMs, '#F5A623', 'top'); mark(o.stopMs, '#E8462F', 'stop'); mark(o.waterMs, '#2D7FF9', 'water');
    g.strokeStyle = '#43A047'; g.lineWidth = 2; g.beginPath();
    opvRows.forEach((r, i) => { if (i) g.lineTo(x(r[0]), y(r[1])); else g.moveTo(x(r[0]), y(r[1])); });
    g.stroke();
    const s = (ms) => (ms >= 0 ? (ms / 1000).toFixed(2) + ' s' : '-');
    const lines = [];
    if (o.phase !== 'idle') {
      lines.push('Highest reading ' + o.maxBar.toFixed(2) + ' bar.  Rise ' + o.riseBarPerS.toFixed(2) + ' bar/s at power ' + o.power + ' (fitted from 10 bar to the top; power ' + o.fastPower + ' before that)');
      lines.push('Predicted 12 bar at ' + s(o.predict12Ms) + ', 13 bar at ' + s(o.predict13Ms) + '.  Sensor read its top at ' + s(o.topMs));
      if (o.stopMs >= 0) lines.push('Pump stopped at ' + s(o.stopMs) + ', reading ' + o.stopBar.toFixed(2) + ' bar (' + o.why + ')');
      if (o.waterMs >= 0) lines.push('WATER SEEN at ' + s(o.waterMs) + (o.topMs >= 0 ? ', ' + ((o.waterMs - o.topMs) / 1000).toFixed(2) + ' s after the sensor top' : '') + ' (the tap reaches the machine a moment late)');
      if (o.waterLineBar > 0) lines.push('The blue line carried on past 12 bar reads about ' + o.waterLineBar.toFixed(1) + ' bar at WATER SEEN (an estimate: the real rise may slow)');
      if (o.answer) lines.push('OPV opened: ' + (o.answer === 1 ? 'yes' : 'no'));
      if (opvRows.length) lines.push('Now ' + opvRows[opvRows.length - 1][1].toFixed(2) + ' bar');
    }
    $('opvResult').textContent = lines.join('\n');
  }

  function draw(j) {
    last = j;
    if (j.opv) drawOpv(j.opv);
    const fl = j.flow, lv = j.live;
    say(fl.message + (fl.armed ? '  (' + Math.min(fl.next + 1, fl.powers.length) + ' of ' + fl.powers.length + ')' : ''));
    $('live').textContent = 'Brew switch ' + (lv.brewSwitchOn ? 'ON' : 'off') + '   pump ' + lv.pumpPower +
      '   ' + lv.pressureBar.toFixed(1) + ' bar' + (fl.scale ? '   scale ' + lv.scaleG.toFixed(1) + ' g' : '   (no scale)') +
      (fl.phase === 'pump' || fl.phase === 'drain' ? '   this run ' + fl.liveG.toFixed(1) + ' g' : '');
    if (!editing) {
      const tb = $('results'); tb.textContent = '';
      fl.results.forEach((r, i) => {
        const tr = document.createElement('tr'); const s = r.pumpMs / 1000;
        cell(tr, String(r.power)); cell(tr, s.toFixed(1));
        cell(tr, f1(r.grams));
        cell(tr, r.grams >= 0 ? (r.grams / s).toFixed(2) : ''); cell(tr, r.avgBar.toFixed(1)); cell(tr, r.maxBar.toFixed(1));
        tb.appendChild(tr);
      });
      const sb = $('shots'); sb.textContent = '';
      j.log.shots.forEach((s, i) => {
        const tr = document.createElement('tr'); const k = kept(s);
        cell(tr, String(i + 1)); cell(tr, s.file ? 'shotlog_' + s.file + '.csv' : 'not saved');
        cell(tr, s.seconds.toFixed(1)); cell(tr, s.avgBar.toFixed(1)); cell(tr, f1(s.pumpedG)); cell(tr, f1(s.scaleG));
        cell(tr, gramsBox(s.cupG, (g) => act({ action: 'cup', shot: i, grams: g })));
        cell(tr, k === null ? '' : k.toFixed(1));
        sb.appendChild(tr);
      });
    }
    const ks = j.log.shots.map(kept).filter((k) => k !== null);
    $('logMsg').textContent = 'Logging ' + (j.log.on ? 'ON' : 'off') + (j.log.logging ? ': recording a shot' : '') +
      (ks.length ? '.  The puck kept ' + (ks.reduce((a, b) => a + b, 0) / ks.length).toFixed(1) + ' g on average (' + ks.length + ' shots)' : '');
    $('report').value = report(j);
    const m = j.model;
    $('model').textContent = (m.ready ? 'IN USE: shots stop on predicted weight with no scale.' : 'NOT IN USE YET: placeholder numbers, shots never stop on them.') +
      '\nFlow table (power: g/s with no pressure): ' + m.table.map((r) => r.power + ': ' + r.gPerS.toFixed(1)).join(', ') +
      '\nStall pressure ' + m.stallBar.toFixed(1) + ' bar, puck keeps ' + m.retainG.toFixed(1) + ' g' +
      '\nLast shot: pumped ' + lv.pumpedG.toFixed(1) + ' g, predicted in the cup ' + lv.predictedG.toFixed(1) + ' g';
  }

  let busy = false;                    // one request at a time, so no OPV reading is fetched twice
  function refresh() {
    if (busy) return;
    busy = true;
    get().then(draw).catch(() => say('No answer from the machine (is it on V2.3.5?)')).finally(() => { busy = false; });
  }

  $('arm').addEventListener('click', () => {
    const powers = $('powers').value.split(/[^0-9]+/).filter(Boolean).map(Number);
    act({ action: 'arm', powers, seconds: parseInt($('seconds').value, 10) });
  });
  $('opvArm').addEventListener('click', () => act({ action: 'opv', power: parseInt($('opvPower').value, 10) }));
  $('opvStop').addEventListener('click', () => act({ action: 'stop' }));
  $('opvWater').addEventListener('click', () => act({ action: 'water' }));
  $('opvNoWater').addEventListener('click', () => act({ action: 'nowater' }));
  $('stop').addEventListener('click', () => act({ action: 'stop' }));
  $('logOn').addEventListener('click', () => act({ action: 'log', on: true }));
  $('logOff').addEventListener('click', () => act({ action: 'log', on: false }));
  $('clear').addEventListener('click', () => { if (confirm('Clear all flow test and test shot results? (The files on the card stay.)')) act({ action: 'clear' }); });
  $('copy').addEventListener('click', () => {
    $('report').select();
    try { navigator.clipboard.writeText($('report').value); } catch (e) { document.execCommand('copy'); }
  });
  $('download').addEventListener('click', () => {
    if (!last) return;
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([report(last)], { type: 'text/csv' }));
    a.download = 'flowtest_results.csv';
    a.click();
  });

  refresh();
  setInterval(refresh, 400);
})();
