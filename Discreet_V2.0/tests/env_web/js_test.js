// Runs the real page scripts against the real JSON the firmware produces, with a fake page and fake fetch.
const fs = require('fs'); const vm = require('vm');
const W = require('path').resolve(__dirname, '../../sdcard') + '/';
const status = JSON.parse(fs.readFileSync('status.json', 'utf8')); const limits = JSON.parse(fs.readFileSync('limits.json', 'utf8'));
let failures = 0; const check = (c, m) => { if (!c) { console.log('FAIL: ' + m); failures++; } };
function makePage(ids) { const nodes = {}; ids.forEach((id) => nodes[id] = { id, textContent: '', value: '', checked: false, className: '', classList: { toggle() {}, add() {}, contains() { return false; } }, addEventListener(t, f) { (this.l = this.l || {})[t] = f; }, min: '', max: '', placeholder: '', maxLength: 0, type: id.startsWith('pid') && id !== 'pidOnly' || /C$|G$/.test(id) ? 'number' : 'text', dataset: {}, getContext: () => ({}) });
  return nodes; }
const calls = [];
function makeFetch(overrides) { return async (path, opt = {}) => { const method = opt.method || 'GET'; calls.push({ method, path, body: opt.body && JSON.parse(opt.body) });
  const key = method + ' ' + path; if (overrides && overrides[key] !== undefined) { const r = overrides[key]; return { ok: r.ok !== false, status: r.status || 200, statusText: 'x', text: async () => (typeof r.body === 'string' ? r.body : JSON.stringify(r.body)) }; }
  const table = { 'GET /api/status': status, 'GET /api/limits': limits, 'GET /api/config': { wifiSsid: 'MyNet', wifiPassword: 'pw', pidKp: 75, pidKi: 3, pidKd: 40, brewTempC: 90, tempOffsetC: 8, steamTempC: 135, targetWeightG: 36, weightOffsetG: 1, pidOnly: false, loadCellFactor: -642.98 },
    'POST /api/adjust': { ok: true }, 'POST /api/command': { ok: true }, 'POST /api/config': { result: 'saved' }, 'POST /api/calibrate': { state: 'running', message: 'Calibrating', factor: 0 }, 'GET /api/calibration': { state: 'done', message: 'Calibrated and saved', factor: -321.49 } };
  return { ok: true, status: 200, statusText: 'OK', text: async () => JSON.stringify(table[key]) }; }; }
function run(files, ctx) { vm.createContext(ctx); files.forEach((f) => vm.runInContext(fs.readFileSync(W + f, 'utf8'), ctx, { filename: f })); return ctx; }
(async () => {
  // ---- dashboard ----
  { const ids = ['pressureBar', 'pumpPower', 'shotSeconds', 'weightText', 'brewTemp', 'extractionPressure', 'preinfusionTime', 'preinfusionPressure', 'targetWeight', 'bloomTime', 'pidValues', 'connectionDot', 'connectionText', 'gauge', 'tempChart'];
    const nodes = makePage(ids); const gaugeSet = []; const chartAdds = []; let clickHandler = null;
    const ctx = { console, setTimeout: () => 0, fetch: makeFetch(), document: { hidden: false, getElementById: (id) => nodes[id], body: { addEventListener: (t, f) => { clickHandler = f; } }, documentElement: {} }, window: { addEventListener: (t, f) => { if (t === 'load') ctx.__load = f; } },
      getComputedStyle: () => ({ getPropertyValue: () => '' }), Gauge: function () { return { setOptions() { return this; }, set: (v) => gaugeSet.push(v), setMinValue() {} }; }, Chart: function () { this.data = { labels: [], datasets: [{ data: [] }, { data: [] }, { data: [] }, { data: [] }, { data: [] }] }; this.update = () => chartAdds.push(this.data.datasets.map((d) => d.data[d.data.length - 1])); }, Date };
    run(['theme_vars.js', 'api.js', 'gauge_view.js', 'chart_view.js', 'dashboard.js'], ctx); ctx.__load(); await new Promise((r) => setTimeout(r, 20));
    check(nodes.brewTemp.textContent === '90\u00b0C' || nodes.brewTemp.textContent.endsWith('\u00b0C'), 'brew temp shown with a degree sign: ' + nodes.brewTemp.textContent);
    check(nodes.targetWeight.textContent === '36 g' && nodes.bloomTime.textContent === '0 S' && nodes.preinfusionTime.textContent === '8 S' && nodes.extractionPressure.textContent === '9 Bar' && nodes.preinfusionPressure.textContent === '3 Bar', 'labels from the real status JSON');
    check(nodes.weightText.textContent === '12.5 g' && nodes.pidValues.textContent === '75 Kp - 3 Ki - 40 Kd' && nodes.pumpPower.textContent == 160, 'weight, PID and pump power from the real status JSON');
    check(gaugeSet.length > 0 && chartAdds.length > 0, 'gauge and chart were fed');
    calls.length = 0; const btn = { dataset: { adjust: 'targetWeightG', delta: '1' } }; await clickHandler({ target: { closest: () => btn } }); await new Promise((r) => setTimeout(r, 20));
    check(calls[0].method === 'POST' && calls[0].path === '/api/adjust' && JSON.stringify(calls[0].body) === '{"parameter":"targetWeightG","delta":1}', 'a + button posts {"parameter","delta"}');
    calls.length = 0; await clickHandler({ target: { closest: () => ({ dataset: { command: 'tare' } }) } }); check(calls[0].path === '/api/command' && calls[0].body.command === 'tare', 'the Tare button posts the command'); }
  // ---- config page ----
  { const ids = ['wifiSsid', 'wifiPassword', 'pidKp', 'pidKi', 'pidKd', 'brewTempC', 'tempOffsetC', 'steamTempC', 'targetWeightG', 'weightOffsetG', 'pidOnly', 'saveMessage', 'saveButton', 'knownWeight', 'calibrationMessage', 'tareButton', 'calibrateButton']; const nodes = makePage(ids);
    ['pidKp', 'pidKi', 'pidKd', 'brewTempC', 'tempOffsetC', 'steamTempC', 'targetWeightG', 'weightOffsetG', 'knownWeight'].forEach((k) => nodes[k].type = 'number'); nodes.knownWeight.value = '100';
    const ctx = { console, setTimeout: (f) => { f(); return 0; }, fetch: makeFetch(), document: { getElementById: (id) => nodes[id], querySelectorAll: () => [] }, window: { addEventListener: (t, f) => { ctx.__load = f; } } };
    run(['api.js', 'config_page.js'], ctx); await ctx.__load(); await new Promise((r) => setTimeout(r, 20));
    check(nodes.pidKp.value === 75 && nodes.targetWeightG.value === 36 && nodes.wifiSsid.value === 'MyNet', 'config values loaded under the standard names');
    check(nodes.pidKp.min === 0 && nodes.pidKp.max === 500 && nodes.steamTempC.min === 120 && nodes.steamTempC.max === 150 && nodes.wifiSsid.maxLength === 32 && nodes.wifiPassword.maxLength === 63, 'allowed ranges come from /api/limits');
    nodes.targetWeightG.value = '40'; calls.length = 0; await nodes.saveButton.l.click(); await new Promise((r) => setTimeout(r, 20)); const post = calls.find((c) => c.method === 'POST');
    check(post && post.path === '/api/config' && post.body.targetWeightG === 40 && post.body.pidKp === 75 && post.body.wifiSsid === 'MyNet' && post.body.pidOnly === false, 'save posts every field, targetWeightG included (the old page used the wrong name)');
    check(nodes.saveMessage.textContent === 'Configuration saved.', 'saved message');
    calls.length = 0; await nodes.calibrateButton.l.click(); await new Promise((r) => setTimeout(r, 20));
    check(calls[0].path === '/api/calibrate' && calls[0].body.knownWeightG === 100 && /Calibrated and saved/.test(nodes.calibrationMessage.textContent), 'calibration starts and reports the result'); }
  // ---- error handling ----
  { const ctx = { fetch: makeFetch({ 'POST /api/adjust': { ok: false, status: 400, body: { error: 'Unknown parameter' } } }) }; run(['api.js'], ctx);
    let message = ''; try { await vm.runInContext('api.adjust("x", 1)', ctx); } catch (e) { message = e.message + ':' + e.status; } check(message === 'Unknown parameter:400', 'errors from the machine become exceptions with the message and status'); }
  console.log(failures ? failures + ' CHECK(S) FAILED' : 'All page script checks passed'); process.exit(failures ? 1 : 0);
})();
