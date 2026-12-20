// ============================================================================
// opv_page.js  -  the OPV check page (opv.html; the machine side is opv_check.h).
// Pick "I know my OPV" or "Not sure", set the OPV, START, then the brew switch on.
// The graph shows the reading, the OPV and the target; past what the sensor can
// read (11.5 bar) the rise at power 150 is carried on as a dashed line.
// ============================================================================
(() => {
  const $ = (id) => document.getElementById(id);
  const MIN = 6, MAX = 15, STEP = 0.5;
  let opv = 12, known = true, rows = [], busy = false, last = null;
  let nextStep = null;                 // the result card's button: { label, go }

  const call = async (method, body, query) => {
    const r = await fetch('/api/opvcheck' + (query || ''), method === 'GET' ? {} :
      { method, headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) });
    let j = {}; try { j = await r.json(); } catch (e) { /* none */ }
    if (!r.ok) throw new Error(j.error || r.statusText);
    return j;
  };
  const colour = (name, fallback) => getComputedStyle(document.documentElement).getPropertyValue(name).trim() || fallback;
  const f1 = (v) => (Math.round(v * 10) / 10).toString();

  function setOpv(v) { opv = Math.min(MAX, Math.max(MIN, v)); $('opv').textContent = f1(opv); }
  function setKnown(k) { known = k; $('known').classList.toggle('sel', k); $('unsure').classList.toggle('sel', !k); }

  // The result, and the next step (a button), from the last check and its answer.
  function result(j) {
    const t = f1(j.targetBar), o = f1(j.opvBar), off = ' Brew switch off first.';
    const again = (bar, above, label) => ({ label, go: () => { setOpv(bar); rows = []; act({ action: 'start', opvBar: bar, known, aboveBar: above }); } });
    if (j.result === 'noDrop') return { html: '<b class="bad">The pressure did not drop after the flush.</b> This check needs the valve relay (version 2 board).' };
    if (j.result === 'stopped') return { html: 'Stopped before the end.' };
    if (!j.answer) return { html: '' };
    const yes = j.answer === 1;
    if (j.result === 'notReached') {
      return { html: yes ? 'The OPV opened by ' + f1(j.stopBar) + ' bar on the sensor, below the target.'
                         : '<b class="bad">The pump could not get past ' + f1(j.stopBar) + ' bar.</b> Check the blind basket is locked in, and try again.' };
    }
    if (j.known) {
      if (j.aboveBar < 2) {
        return yes ? { html: '<b class="ok">The sensor reads right.</b> Water by ' + t + ' bar' + (j.predicted ? ' (predicted)' : '') + ', just past your ' + o + ' bar OPV.' }
                   : { html: '<b class="bad">No water by ' + t + ' bar.</b> Try once more, going 1 bar further.' + off, next: again(j.opvBar, 2, 'GO 1 BAR FURTHER') };
      }
      return yes ? { html: '<b class="ok">Water between ' + f1(j.opvBar + 1) + ' and ' + t + ' bar.</b> The sensor reads about 1 bar high, or your OPV is set a little higher than ' + o + ' bar.' }
                 : { html: '<b class="bad">No water even at ' + t + ' bar.</b> Are you sure your OPV is ' + o + ' bar? Try NOT SURE to find it.',
                     next: { label: 'NOT SURE', go: () => { setKnown(false); $('status').textContent = 'Set a guess, then START'; } } };
    }
    if (yes) return { html: 'Your OPV opens at about ' + t + ' bar or less.' + (j.opvBar - 1 >= MIN ? ' Try lower to narrow it down.' + off : ''),
                      next: j.opvBar - 1 >= MIN ? again(j.opvBar - 1, 1, 'TRY ' + f1(j.opvBar - 1) + ' BAR') : null };
    return { html: 'Your OPV opens above about ' + t + ' bar.' + (j.opvBar + 1 <= MAX ? ' Try higher.' + off : ''),
             next: j.opvBar + 1 <= MAX ? again(j.opvBar + 1, 1, 'TRY ' + f1(j.opvBar + 1) + ' BAR') : null };
  }

  function draw(j) {
    const c = $('chart'), g = c.getContext('2d'), W = c.width, H = c.height, L = 30, B = 20;
    const tMax = Math.max(15, Math.ceil(rows.length ? rows[rows.length - 1][0] + 1 : 0));
    const x = (t) => L + (t / tMax) * (W - L - 6), y = (b) => H - B - (Math.min(16, Math.max(0, b)) / 16) * (H - B - 6);
    const dim = colour('--dim', '#7B8794'), grid = colour('--border', '#DADFE6');
    g.clearRect(0, 0, W, H);
    g.font = '11px sans-serif'; g.lineWidth = 1; g.setLineDash([]);
    for (let b = 0; b <= 16; b += 4) { g.strokeStyle = grid; g.beginPath(); g.moveTo(L, y(b)); g.lineTo(W, y(b)); g.stroke(); g.fillStyle = dim; g.fillText(b, 6, y(b) + 4); }
    const step = tMax > 40 ? 10 : 5;
    for (let t = 0; t <= tMax; t += step) g.fillText(t + 's', x(t) - 6, H - 5);
    const hline = (b, col, label) => { g.strokeStyle = col; g.fillStyle = col; g.setLineDash([6, 4]); g.beginPath(); g.moveTo(L, y(b)); g.lineTo(W, y(b)); g.stroke(); g.setLineDash([]); g.fillText(label, W - 60, y(b) - 4); };
    hline(j.opvBar, colour('--red', '#E8462F'), 'OPV ' + f1(j.opvBar));
    hline(j.targetBar, colour('--amber', '#F2A33A'), 'target ' + f1(j.targetBar));
    const blue = colour('--blue', '#3AA7F5');
    if (j.lineSlope > 0 && j.climbMs >= 0) {                                  // the rise at 150, carried on past the sensor
      const a = j.climbMs / 1000, b = (j.stopMs >= 0 ? j.stopMs : rows.length ? rows[rows.length - 1][0] * 1000 : 0) / 1000;
      g.strokeStyle = blue; g.setLineDash([5, 4]); g.beginPath();
      g.moveTo(x(a), y(j.lineSlope * a + j.lineAt0)); g.lineTo(x(b), y(j.lineSlope * b + j.lineAt0)); g.stroke(); g.setLineDash([]);
    }
    g.strokeStyle = blue; g.lineWidth = 2; g.beginPath();
    rows.forEach((r, i) => { if (i) g.lineTo(x(r[0]), y(r[1])); else g.moveTo(x(r[0]), y(r[1])); });
    g.stroke();
    if (j.stopMs >= 0) { g.strokeStyle = dim; g.lineWidth = 1; g.beginPath(); g.moveTo(x(j.stopMs / 1000), 6); g.lineTo(x(j.stopMs / 1000), H - B); g.stroke(); }
  }

  function show(j) {
    last = j;
    if (j.rowCount < rows.length) rows = [];                 // a new run
    rows = rows.concat(j.rows || []);
    const running = ['flush', 'dump', 'settle', 'climb'].includes(j.phase);
    $('status').textContent = j.message || (j.armed ? '' : 'Blind basket in, then START');
    $('now').textContent = 'Brew switch ' + (j.brewSwitchOn ? 'on' : 'off') + (running ? '   ' + j.pressureBar.toFixed(1) + ' bar' : '');
    const asking = (j.phase === 'hold' || j.phase === 'done') && (j.result === 'target' || j.result === 'notReached');
    $('ask').classList.toggle('hidden', !asking || j.answer > 0);
    const r = result(j);
    $('resultCard').classList.toggle('hidden', !r.html);
    $('result').innerHTML = r.html;
    nextStep = r.next || null;
    $('next').classList.toggle('hidden', !nextStep);
    if (nextStep) $('next').textContent = nextStep.label;
    $('start').classList.toggle('dimmed', running || j.armed);
    draw(j);
  }

  async function refresh() {
    if (busy) return;
    busy = true;
    try { show(await call('GET', null, '?from=' + rows.length)); }
    catch (e) { $('status').textContent = 'No answer from the machine'; }
    finally { busy = false; }
  }

  async function act(body) {
    try { await call('POST', body); } catch (e) { $('status').textContent = 'Not done: ' + e.message; return; }
    refresh();
  }

  $('known').addEventListener('click', () => setKnown(true));
  $('unsure').addEventListener('click', () => setKnown(false));
  $('minus').addEventListener('click', () => setOpv(opv - STEP));
  $('plus').addEventListener('click', () => setOpv(opv + STEP));
  $('start').addEventListener('click', () => { rows = []; act({ action: 'start', opvBar: opv, known, aboveBar: 1 }); });
  $('stop').addEventListener('click', () => act({ action: 'stop' }));
  $('yes').addEventListener('click', () => act({ action: 'answer', water: true }));
  $('no').addEventListener('click', () => act({ action: 'answer', water: false }));
  $('next').addEventListener('click', () => { if (nextStep) nextStep.go(); });

  // Start from the last check's settings, if there was one.
  busy = true;
  call('GET', null, '?from=0').then((j) => { setOpv(j.opvBar || 12); setKnown(j.known !== false); show(j); })
    .catch(() => {}).finally(() => { busy = false; });
  setInterval(refresh, 400);
})();
