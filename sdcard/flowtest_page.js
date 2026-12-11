// ============================================================================
// flowtest_page.js  -  TEMPORARY: the flow test and test shots for predicted
// weight (flowtest.html; the machine side is flow_lab.h). Remove both files once
// the numbers in the machine's config.h section 14 are measured.
// ============================================================================
(() => {
  const $ = (id) => document.getElementById(id);
  const get = () => fetch('/api/flowtest').then((r) => r.json());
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

  function draw(j) {
    last = j;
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

  function refresh() { get().then(draw).catch(() => say('No answer from the machine (is it on V2.3.0?)')); }

  $('arm').addEventListener('click', () => {
    const powers = $('powers').value.split(/[^0-9]+/).filter(Boolean).map(Number);
    act({ action: 'arm', powers, seconds: parseInt($('seconds').value, 10) });
  });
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
  setInterval(refresh, 700);
})();
