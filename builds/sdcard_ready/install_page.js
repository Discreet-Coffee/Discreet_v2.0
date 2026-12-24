// ============================================================================
// install_page.js  -  the new install test page (install.html; the machine side is
// install_test.h, which runs the test and decides everything). This page starts and
// stops it, and shows where it is: the checks, the graph, and what to do next.
// ============================================================================
(() => {
  const $ = (id) => document.getElementById(id);
  const PUMP = ['climb', 'hold', 'release', 'reopen'];
  let rows = [], graph = 'pressure', busy = false, last = null;
  let endShown = true;                  // the end's pop-up: only for a test seen running on this page
  let noteText = '', noteUntil = 0;     // a note of the page's own over the machine's message, for 5 s
  const note = (t) => { noteText = t; noteUntil = Date.now() + 5000; $('status').textContent = t; };
  const colour = (name, fallback) => getComputedStyle(document.documentElement).getPropertyValue(name).trim() || fallback;
  const show = (id, on) => $(id).classList.toggle('hidden', !on);

  // One for each pressure, the same way: it passes once it has held for 2 s with the pump off, and says what it held.
  function barCells(j) {
    const held = j.held || [], at = held.findIndex((h) => !(h > 0));      // the one it is on, or stopped at
    return !j.held ? [] : (j.bars || []).map((b, i) => {
      const name = b + ' bar';
      if (held[i] > 0) return [name, 'OK, held ' + held[i].toFixed(1), 'ok'];
      if (j.pressure === 'ok') return [name, 'OK', 'ok'];                  // (the machine restarted since)
      if (i !== at) return [name, '-', ''];
      if (j.pressure === 'failed') return [name, 'FAILED', 'bad'];
      if (j.pressure === 'warning') return [name, 'NOT REACHED', 'warn'];
      return j.phase === 'climb' ? [name, 'CLIMBING...', 'warn'] : j.phase === 'hold' ? [name, 'HOLDING...', 'warn'] : [name, '-', ''];
    });
  }

  // One line for each check: [name, what happened, class]
  function checkLines(j) {
    const done = { ok: ['OK', 'ok'], warning: ['CHECK IT', 'warn'], skipped: ['SKIPPED', 'warn'], failed: ['FAILED', 'bad'] };
    const line = (name, result, now) => [name].concat(done[result] || [now ? 'TESTING...' : '-', now ? 'warn' : '']);
    const lines = [line('Pressure, held for 2 s at each', j.pressure, j.phase === 'climb' || j.phase === 'hold'),
      line('3-way valve', j.valve, j.phase === 'release' || j.phase === 'reopen')];
    (j.temps || []).forEach((t, i) => {
      const name = 'Heater, ' + t.c + ' °C';
      if (t.skipped) lines.push([name, 'ALREADY HOTTER', 'warn']);
      else if (t.seconds > 0) lines.push([name, 'OK, ' + (t.seconds < 90 ? t.seconds + ' s' : Math.round(t.seconds / 60) + ' min'), 'ok']);
      else if (j.heater === 'failed' && i === j.step) lines.push([name, 'FAILED', 'bad']);
      else lines.push([name, j.phase === 'heat' && i === j.step ? 'TESTING...' : '-', j.phase === 'heat' && i === j.step ? 'warn' : '']);
    });
    return lines;
  }

  function draw(j) {
    const c = $('chart'), g = c.getContext('2d'), W = c.width, H = c.height, L = 34, B = 20;
    const heat = graph === 'temperature', lo = heat ? 20 : 0, hi = heat ? 100 : 12, every = heat ? 20 : 3;
    const end = rows.length ? rows[rows.length - 1][0] : 0, tMax = Math.max(heat ? 300 : 30, end * 1.05);
    const x = (t) => L + (t / tMax) * (W - L - 6), y = (v) => H - B - ((Math.min(hi, Math.max(lo, v)) - lo) / (hi - lo)) * (H - B - 8);
    g.clearRect(0, 0, W, H);
    g.font = '11px sans-serif'; g.lineWidth = 1; g.setLineDash([]);
    for (let v = lo; v <= hi; v += every) {
      g.strokeStyle = colour('--border', '#DADFE6'); g.beginPath(); g.moveTo(L, y(v)); g.lineTo(W, y(v)); g.stroke();
      g.fillStyle = colour('--dim', '#7B8794'); g.fillText(v + (heat ? '°' : ''), 6, y(v) + 4);
    }
    for (let i = 0; i <= 5; i++) { const t = tMax * i / 5; g.fillText(heat ? (t / 60).toFixed(t < 600 ? 1 : 0) + ' min' : Math.round(t) + ' s', Math.min(x(t), W - 38), H - 5); }
    const line = (at, col, width, dash) => {
      g.strokeStyle = col; g.lineWidth = width; g.setLineDash(dash); g.beginPath();
      rows.forEach((r, i) => { if (i) g.lineTo(x(r[0]), y(at(r))); else g.moveTo(x(r[0]), y(at(r))); });
      g.stroke(); g.setLineDash([]);
    };
    if (heat) line((r) => r[2], colour('--amber', '#F2A33A'), 1, [5, 4]);                  // the target
    else if (PUMP.includes(j.phase) && j.bars && j.step < j.bars.length) {
      g.strokeStyle = colour('--amber', '#F2A33A'); g.setLineDash([5, 4]); g.beginPath(); g.moveTo(L, y(j.bars[j.step])); g.lineTo(W, y(j.bars[j.step])); g.stroke(); g.setLineDash([]);
    }
    line((r) => r[1], heat ? colour('--red', '#E8462F') : colour('--blue', '#3AA7F5'), 2, []);
  }

  function update(j) {
    // The other graph, or a new run: these rows were asked for from the old place, so start again from 0.
    if (j.graph !== graph || j.rowCount < rows.length) { graph = j.graph; rows = []; }
    else rows = rows.concat(j.rows || []);
    last = j;
    if (j.running) endShown = false;
    $('status').textContent = Date.now() < noteUntil ? noteText : ['failed', 'idle'].includes(j.phase) ? '' : j.message;
    $('status').className = 'status' + (j.phase === 'armed' && Date.now() >= noteUntil ? ' go' : '');
    const bad = j.phase === 'failed';
    const n = $('note');
    n.className = 'note' + (bad ? ' bad' : ' warn') + (bad || j.warning ? '' : ' hidden');
    n.textContent = bad ? j.message : j.warning;
    if (bad && j.message.includes('Discord')) {
      const a = document.createElement('a'); a.href = 'https://discreetcoffee.co.uk/discord'; a.textContent = ' Open the Discord'; n.appendChild(a);
    }
    const box = $('checks');
    box.textContent = '';
    const row = (tag, [name, text, cls]) => {
      const r = document.createElement(tag), s = document.createElement('span'), b = document.createElement('b');
      s.textContent = name; b.textContent = text; b.className = cls; r.append(s, b);
      return r;
    };
    const cells = barCells(j);
    checkLines(j).forEach((line, i) => {
      box.append(row('li', line));
      if (i || !cells.length) return;
      const li = document.createElement('li');                             // under "Pressure": 3 to 10 bar, one by one
      li.className = 'bars';
      cells.forEach((c) => li.append(row('div', c)));
      box.append(li);
    });
    $('now').textContent = 'Brew switch ' + (j.brewSwitchOn ? 'on' : 'off') + '   ' + j.temperatureC.toFixed(1) + ' °C' +
      (PUMP.includes(j.phase) ? '   ' + j.pressureBar.toFixed(1) + ' bar   pump ' + j.pumpPower : '');
    $('start').classList.toggle('dimmed', j.running);
    show('steps', !j.running || j.phase === 'armed');
    show('switchOv', j.phase === 'switchOff');
    if (j.phase === 'passed' && !endShown) {
      endShown = true;
      $('passTitle').textContent = j.warning ? 'FINISHED, WITH ONE THING TO CHECK' : 'ALL TESTS PASSED';
      $('passWarn').textContent = j.warning;
      show('passWarn', !!j.warning);
      show('passOv', true);
    }
    draw(j);
  }

  async function refresh() {
    if (busy) return;
    busy = true;
    try { update(await api.installTest(rows.length)); }
    catch (e) { $('status').textContent = 'No answer from the machine'; }
    finally { busy = false; }
  }

  async function act(action) {
    try { await api.installTestDo(action); } catch (e) { note(e.message); return false; }
    refresh();
    return true;
  }
  async function begin() {
    show('relayOv', false);
    rows = [];
    note('Starting...');
    if (await act('start')) { noteUntil = 0; endShown = false; }
  }

  $('start').addEventListener('click', () => { if (last && last.running) return; if (last && !last.valveRelay) show('relayOv', true); else begin(); });
  $('stop').addEventListener('click', () => act('stop'));
  $('switchStop').addEventListener('click', () => act('stop'));
  $('relayOn').addEventListener('click', async () => {
    try { await api.command('valveRelayOn'); } catch (e) { show('relayOv', false); note(e.message); return; }
    begin();
  });
  $('relayNo').addEventListener('click', begin);
  $('relayCancel').addEventListener('click', () => show('relayOv', false));
  $('toClassic').addEventListener('click', async () => {
    try { await api.selectProfile(''); location.href = '/'; } catch (e) { show('passOv', false); note(e.message); }
  });
  $('stay').addEventListener('click', () => show('passOv', false));

  refresh();
  setInterval(refresh, 500);
})();
