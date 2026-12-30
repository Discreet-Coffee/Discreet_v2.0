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
  // ---- main page (app.js): what it shows, from the real status JSON ----
  { const ctx = { console, setTimeout: () => 0, fetch: makeFetch(), Date }; run(['api.js', 'app.js'], ctx);
    const L = vm.runInContext('discreet.logic', ctx);
    const d = L.readStatus(status);
    check(d.setpoint === 90 && d.targetWeight === 36 && d.pressureSetpoint === 9 && d.preinfS === 8 && d.preinfBar === 3 && d.pumpPower === 160 && d.weight === 12.5, 'values from the real status JSON');
    check(L.weightLabel(d).text === 'BLE SCALE' && L.weightLabel(d).colour === 'green', 'weight card label: the Bluetooth scale');
    check(JSON.stringify(L.infoLines(d)) === JSON.stringify(['Pre-inf  8s @ 3 bar', 'Bloom  0 s', 'Pressure  9 bar', 'Profile  Classic']), 'Classic: the settings under the timer, as on the screen: ' + L.infoLines(d));
    const st = (extra) => L.readStatus(Object.assign({}, status, extra));
    check(L.weightLabel(st({ scaleOn: false, scaleSource: '' })).text === 'DISABLED', 'no scale: DISABLED');
    check(L.weightLabel(st({ brewSwitchOn: true, shotState: 'hold' })).text === 'ZEROING SCALE...', 'checking the scale before the pump: ZEROING SCALE...');
    check(L.weightLabel(st({ brewSwitchOn: true, shotState: 'hold', scaleWaiting: true })).text === 'SCALE PROBLEM', 'E10 waiting: SCALE PROBLEM first');
    check(L.weightLabel(st({ brewSwitchOn: true, shotState: 'extraction', scaleTrust: 'ignored' })).text === 'NO WEIGHT STOP', 'shot running without the scale: NO WEIGHT STOP');
    check(L.weightLabel(st({ brewSwitchOn: true, shotState: 'extraction', scaleTrust: 'trusted' })).text === 'BLE SCALE', 'a trusted scale mid-shot: its name');
    check(L.weightLabel(st({ scaleSource: 'predict', scaleOn: true })).text === 'PREDICT', 'no scale, predicted weight: PREDICT');
    check(L.weightLabel(st({ weighWith: 'none' })).text === 'WEIGHT OFF' && L.weightLabel(st({ weighWith: 'none', brewSwitchOn: true, shotState: 'hold' })).text === 'WEIGHT OFF', 'weighing switched off: WEIGHT OFF, whatever else');
    check(st({}).weighWith === 'bluetooth' && st({}).weightOn === true && st({ weighWith: 'predict' }).predictOn === true, 'what the user chose, as the machine says it');
    const p = st({ profile: { name: 'Lever', step: 2, steps: 3, targetBar: 9, stopAtWeightG: 40 } });
    check(p.targetWeight === 40 && JSON.stringify(L.infoLines(p)) === JSON.stringify(['Pressure profile', 'Step 2 of 3', 'Target 9 bar', 'Profile  Lever']), 'a profile shot: its own stop weight and the step running');
    const p0 = st({ profile: { name: 'Lever', step: 0, steps: 3, targetBar: 0, stopAtWeightG: 0 } });
    check(L.infoLines(p0)[1] === 'Ready' && L.infoLines(p0)[2] === 'No weight stop', 'a profile between shots');
    check(L.timerText(0) === '0:00' && L.timerText(75) === '1:15', 'shot timer m:ss');
    check(L.tempColour(93, 93) === 'green' && L.tempColour(80, 93) === 'blue' && L.tempColour(97, 93) === 'red', 'temperature ring colours');
    L.applyLimits(limits);
    check(L.limits.live.extractionPressureBar[0] === 3 && L.limits.live.extractionPressureBar[1] === 12 && L.limits.brewTempAdjust[1] === 96 && L.limits.settings.steamTempC[0] === 120 && L.limits.profile.maxWeightG === 100, 'limits read from /api/limits');
    // profiles: the machine's JSON in and out unchanged
    const machineProfile = { name: 'Blooming Espresso', temperatureC: 93, stopAtWeightG: 45, atWeight: 'rampDown', steps: [
      { pressureBar: 4, transition: 'jump', seconds: 12, untilPressureBar: 3.5 }, { pump: 'off', seconds: 30, untilWeightG: 2 },
      { pressureBar: 9, transition: 'ramp', seconds: 4 }, { pressureBar: 6, transition: 'ramp', seconds: 25 }] };
    const back = L.profileToJson(L.profileFromJson(machineProfile));
    check(JSON.stringify(back) === JSON.stringify(machineProfile), 'a profile read and written back is unchanged: ' + JSON.stringify(back));
    const pf = L.profileFromJson(machineProfile);
    check(L.stepText(pf.steps[0]) === '4 bar, 12 s, until 3.5 bar' && L.stepText(pf.steps[1]) === 'pump off, 30 s, until 2 g' && L.stepText(pf.steps[2]) === 'ramp to 9 bar, 4 s', 'step lines as on the screen');
    check(L.profileSummary(pf) === '93°C  |  stop at 45 g  |  then ramp down', 'profile summary line');
    for (let i = 0; i < 4; i++) { const t = L.profileToJson(L.template(i));
      check(t.steps.length > 0 && t.steps.every((s) => (s.pump === 'off') !== (typeof s.pressureBar === 'number') && s.seconds >= 1 && s.seconds <= 90), 'template ' + i + ' is well formed'); }
    const s = { pumpOff: false, pressureBar: 9, ramp: false, seconds: 89, untilPressureBar: 0, untilWeightG: 0 };
    L.stepChange(s, 'spUBar', 1); check(s.untilPressureBar === 9, 'end early on pressure starts at the step pressure');
    L.stepChange(s, 'spSec', 1); L.stepChange(s, 'spSec', 1); check(s.seconds === 90, 'step time stops at 90 s');
    L.stepChange(s, 'spBar', 1); L.stepChange(s, 'spBar', 1); L.stepChange(s, 'spBar', 1); L.stepChange(s, 'spBar', 1); L.stepChange(s, 'spBar', 1); L.stepChange(s, 'spBar', 1); L.stepChange(s, 'spBar', 1);
    check(s.pressureBar === 12, 'pressure stops at the machine maximum (12 bar)');
    s.untilWeightG = 1; L.stepChange(s, 'spUG', -1); check(s.untilWeightG === 0, 'end early on weight goes off below 1 g');
    check(L.nameTaken(['Lever', 'Turbo'], 'lever') && !L.nameTaken(['Lever'], 'Lever 2'), 'names are compared without capitals (the SD card ignores them)');
    check(L.cleanName('My/shot*1') === 'Myshot1' && L.cleanName('x'.repeat(60)).length === 40, 'names keep only the allowed characters and length');
    // the version line: the firmware version from the status (status.json comes from the real firmware build)
    check(/^Machine V2\.\d+\.\d+  ·  Wi-Fi strong\nMemory 146 KB free, lowest 117 KB  ·  Spare stack: loop 1\.5 KB, scale 2\.9 KB, load cell 2\.0 KB$/.test(L.versionLine(d)), 'footer: version and memory: ' + L.versionLine(d));
    check(L.versionLine(st({ memory: Object.assign({}, status.memory, { scaleStackSpareBytes: -1 }) })).includes('scale off'), 'a task that is not running shows off');
    check([-45, -58, -66, -75, -88].map((dbm) => L.versionLine(st({ wifi: { signalDbm: dbm } })).match(/Wi-Fi (\w+)/)[1]).join() === 'excellent,strong,good,weak,poor', 'the Wi-Fi signal in words');
    check(L.versionLine(st({ firmware: undefined, memory: undefined, wifi: undefined })) === 'Machine', 'an older machine without the readings: just Machine');
    check(/^Machine V2\.\d+\.\d+  ·  Wi-Fi strong  ·  Last restart: switched on\nMemory /.test(L.versionLine(st({ lastRestart: 'switched on' }))), 'the footer shows why the machine last restarted, on the first of its two lines');
    // the layout: the screen's on a computer or a tablet held sideways, the phone's otherwise
    const lay = (w, h) => L.layoutFor(w, h);
    check(lay(390, 844).wide === false && lay(390, 844).scale === 1, 'a phone held upright gets the phone layout');
    check(lay(844, 390).wide === false, 'a phone held sideways gets the phone layout (the screen layout would be too small)');
    check(lay(820, 1180).wide === false, 'a tablet held upright gets the phone layout');
    check(lay(1180, 820).wide === true && Math.abs(lay(1180, 820).scale - 1.129) < 0.01, 'a tablet held sideways gets the screen layout, scaled to its width');
    check(lay(1366, 768).wide === true && Math.abs(lay(1366, 768).scale - 1.24) < 0.01, 'a laptop gets the screen layout, scaled to its height');
    check(lay(3840, 2000).scale === 2, 'a very big window never scales the screen layout above 2x');
    check(lay(1048, 624).wide === true && lay(1048, 624).scale === 1, 'a window just the screen size (plus margins) shows it at 1x');
    // the live graph: the set temperature in the middle, the target weight at the top
    check(L.tempToChart(93, 93) === 60 && L.tempToChart(30, 30) === 60 && L.tempToChart(135, 135) === 60, 'the set temperature is always in the middle of the graph (93, 30 or 135 C)');
    check(L.tempToChart(88, 93) === 30 && L.tempToChart(103, 93) === 120 && L.tempToChart(20, 93) === 0, 'temperature: 10 degrees either side fills the graph, and beyond that it sits at the edge');
    check(L.weightTop(36) === 36 && L.weightTop(18) === 18 && L.weightTop(0) === 60, 'weight: the target weight is the top of the graph (60 g with no weight stop)');
    calls.length = 0;
    await vm.runInContext('api.selectProfile("Lever")', ctx); await vm.runInContext('api.deleteProfile("My one")', ctx).catch(() => {}); await vm.runInContext('api.saveProfile({name:"x"})', ctx).catch(() => {});
    check(calls[0].method === 'POST' && calls[0].path === '/api/profiles/select' && calls[0].body.name === 'Lever', 'Use this posts {"name"} to /api/profiles/select');
    check(calls[1].method === 'DELETE' && calls[1].path === '/api/profile?name=My%20one', 'Delete asks for the profile by name');
    check(calls[2].method === 'POST' && calls[2].path === '/api/profile' && calls[2].body.name === 'x', 'Save posts the profile'); }
  // ---- main page: every element the code looks up is on the page (or made by the code) ----
  { const html = fs.readFileSync(W + 'index.html', 'utf8'), js = fs.readFileSync(W + 'app.js', 'utf8');
    const made = ['modeWord', 'btnBrew2', 'btnSteam2', 'ctlProfName', 'btnProfiles2', 'pageToast'];
    const ids = [...js.matchAll(/\$\('([A-Za-z0-9_-]+)'\)/g)].map((m) => m[1]);
    const missing = [...new Set(ids)].filter((id) => !made.includes(id) && !html.includes('id="' + id + '"'));
    check(ids.length > 50 && missing.length === 0, 'every id the page code uses is in index.html: missing ' + missing.join(', '));
    ['brew', 'controls', 'tuning', 'pid', 'advanced', 'profiles', 'editor'].forEach((p) => check(html.includes('id="page-' + p + '"'), 'page ' + p + ' is there'));
    check(html.includes('id="alertStrip"') && /<script src="alerts\.js"/.test(html) && /<script src="api\.js"/.test(html), 'the page loads api.js and alerts.js'); }
  // ---- alerts (alerts.js): E10 has CONTINUE WITH SHOT, and closes by itself ----
  { const all = [];
    const node = (tag) => { const n = { tag, children: [], className: '', textContent: '', l: {}, attrs: {}, style: {}, append(...cs) { cs.forEach((c) => this.children.push(c)); },
        classList: { add: (c) => { if (!n.className.split(' ').includes(c)) n.className = (n.className + ' ' + c).trim(); }, remove: (c) => { n.className = n.className.split(' ').filter((x) => x !== c).join(' '); },
          toggle: (c, on) => (on ? n.classList.add(c) : n.classList.remove(c)), contains: (c) => n.className.split(' ').includes(c) },
        appendChild(c) { this.children.push(c); return c; }, prepend(c) { this.children.unshift(c); }, setAttribute(k, v) { this.attrs[k] = v; },
        addEventListener(t, f) { this.l[t] = f; }, focus() {},
        querySelector(sel) { const c = sel.slice(1); const find = (x) => { for (const k of x.children) { if (k.classList.contains(c)) return k; const r = find(k); if (r) return r; } return null; }; return find(this); } };
      all.push(n); return n; };
    const body = node('body');
    const ctx = { console, setTimeout: () => 0, fetch: makeFetch(), localStorage: { getItem: () => null, setItem() {} },
      document: { hidden: true, body, createElement: node, getElementById: () => null }, window: { addEventListener() {} } };
    run(['api.js', 'alerts.js'], ctx); vm.runInContext('alertsView.start()', ctx);
    const pop = all.find((n) => n.className.startsWith('alert-popup-backdrop')), go = all.find((n) => n.className.startsWith('alert-popup-continue'));
    const e10 = { id: 5, kind: 'error', code: 'E10', title: 'Problem with the scale', advice: 'x', latched: false, agoS: 0 };
    ctx.__d = { lastId: 5, active: [e10], events: [e10] }; vm.runInContext('alertsView.handle(__d)', ctx);
    check(!pop.classList.contains('hidden') && !go.classList.contains('hidden') && go.textContent === 'CONTINUE WITH SHOT', 'E10 pops up with CONTINUE WITH SHOT');
    calls.length = 0; go.l.click(); await new Promise((r) => setTimeout(r, 20));
    check(calls.length === 1 && calls[0].path === '/api/command' && calls[0].body.command === 'continueShot' && pop.classList.contains('hidden'), 'Continue sends continueShot and closes the pop-up');
    const e10b = Object.assign({}, e10, { id: 6 }); ctx.__d = { lastId: 6, active: [e10b], events: [e10b] }; vm.runInContext('alertsView.handle(__d)', ctx);
    check(!pop.classList.contains('hidden'), 'a new E10 pops up again');
    ctx.__d = { lastId: 6, active: [], events: [] }; vm.runInContext('alertsView.handle(__d)', ctx);
    check(pop.classList.contains('hidden'), 'E10 closes by itself once it is over (brew switch off)');
    const e1 = { id: 7, kind: 'error', code: 'E1', title: 'No pressure', advice: 'x', latched: false, agoS: 0 };
    ctx.__d = { lastId: 7, active: [e1], events: [e1] }; vm.runInContext('alertsView.handle(__d)', ctx);
    check(!pop.classList.contains('hidden') && go.classList.contains('hidden'), 'other errors have no Continue button');
    // ---- the machine's own Wi-Fi (alerts.js wifiView, V2.2.0) ----
    vm.runInContext('wifiView.start()', ctx);
    const wbox = all.filter((n) => n.className.startsWith('alert-popup-backdrop')).pop();
    const wbtn = (t) => all.find((n) => n.tag === 'button' && n.textContent === t && wbox.children[0].children.includes(n));
    ctx.__s = { wifi: { mode: 'home', ownReason: '', homeBack: false } }; vm.runInContext('wifiView.handle(__s)', ctx);
    check(wbox.classList.contains('hidden'), 'on your Wi-Fi: no Wi-Fi box');
    ctx.__s = { wifi: { mode: 'own', ownReason: 'cantJoin', homeBack: false } }; vm.runInContext('wifiView.handle(__s)', ctx);
    check(!wbox.classList.contains('hidden') && wbtn('OK').style.display === '' && wbtn('SWITCH BACK').style.display === 'none', "couldn't join: amber box with OK");
    ctx.__s = { wifi: { mode: 'own', ownReason: 'cantJoin', homeBack: true } }; vm.runInContext('wifiView.handle(__s)', ctx);
    check(!wbox.classList.contains('hidden') && wbtn('OK').style.display === 'none' && wbtn('SWITCH BACK').style.display === '' && wbtn('STAY').style.display === '', 'your Wi-Fi back: asks, with SWITCH BACK and STAY');
    calls.length = 0; wbtn('SWITCH BACK').l.click(); await new Promise((r) => setTimeout(r, 20));
    check(calls.length === 1 && calls[0].path === '/api/command' && calls[0].body.command === 'wifiUseHome' && wbox.classList.contains('hidden'), 'SWITCH BACK sends wifiUseHome');
    ctx.__s = { wifi: { mode: 'own', ownReason: 'dropped', homeBack: true } }; vm.runInContext('wifiView.handle(__s)', ctx);
    calls.length = 0; wbtn('STAY').l.click(); await new Promise((r) => setTimeout(r, 20));
    check(calls.length === 1 && calls[0].body.command === 'wifiStayOwn', 'STAY sends wifiStayOwn'); }
  // ---- the Wi-Fi page (config.html, V2.4.0): the name and password are tried at once, with no restart ----
  { const html = fs.readFileSync(W + 'config.html', 'utf8'), src = fs.readFileSync(W + 'config_page.js', 'utf8');
    const ids = [...new Set([...src.matchAll(/(?:\$|show)\('(\w+)'/g)].map((m) => m[1]))];
    ids.forEach((id) => check(html.includes('id="' + id + '"'), 'config.html has #' + id)); check(html.includes('app.css') && !html.includes('base.css'), 'the Wi-Fi page has the look of the others');
    const nodes = {}; ids.forEach((id) => { const n = nodes[id] = { textContent: '', className: '', value: '', type: id === 'password' ? 'password' : 'text', disabled: false, l: {}, hid: id === 'open',
      classList: { toggle(c, on) { if (c === 'hidden') n.hid = on; } }, addEventListener(e, f) { this.l[e] = f; } }; });
    let wifi = { mode: 'own', ownName: 'Discreet Coffee', homeName: '', tryId: 0, tryState: '' }, deaf = false, refuse = '', after = null; const sent = [];
    const ctx = { console, Date, Promise, setTimeout: (f, ms) => setTimeout(f, ms / 100), document: { getElementById: (id) => nodes[id] },
      fetch: async (p, o = {}) => { if (deaf) throw new Error('gone');
        if (o.method === 'POST') { sent.push([p, JSON.parse(o.body)]); if (refuse) return { ok: false, status: 400, statusText: '', text: async () => JSON.stringify({ error: refuse }) };
          wifi = Object.assign({}, wifi, { tryId: wifi.tryId + 1, tryState: 'trying', homeName: sent[0][1].ssid }); setTimeout(() => after(), 25); return { ok: true, status: 200, text: async () => JSON.stringify({ tryId: wifi.tryId }) }; }
        return { ok: true, status: 200, text: async () => JSON.stringify({ wifi }) }; } };
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), send = async (name, password, ms) => { sent.length = 0; nodes.ssid.value = name; nodes.password.value = password; nodes.form.l.submit({ preventDefault() {} }); await wait(ms); };
    run(['api.js', 'config_page.js'], ctx); await wait(20); check(nodes.now.textContent === 'On its own Wi-Fi, Discreet Coffee.', 'Wi-Fi: it says where the machine is now');
    await send('  ', 'longenough', 10); check(sent.length === 0 && nodes.result.textContent.includes('name first'), 'Wi-Fi: no name, nothing sent');
    await send('MyNet', 'short', 10); check(sent.length === 0 && nodes.result.textContent.includes('at least 8'), 'Wi-Fi: a password that is too short is not sent');
    after = () => { wifi = Object.assign({}, wifi, { tryState: 'joined' }); }; await send(' MyNet ', 'longenough', 15); check(nodes.join.disabled && nodes.result.textContent.startsWith('Joining MyNet'), 'Wi-Fi: JOIN says what it is doing, and cannot be pressed twice'); await wait(120);
    check(sent.length === 1 && sent[0][0] === '/api/wifi' && sent[0][1].ssid === 'MyNet' && sent[0][1].password === 'longenough', 'Wi-Fi: the name and password go to /api/wifi, with no spaces around the name');
    check(nodes.result.textContent.startsWith('Joined MyNet') && nodes.open.hid === false && !nodes.join.disabled && nodes.now.textContent === 'On MyNet.', 'Wi-Fi: joined, and what to do next');
    after = () => { wifi = Object.assign({}, wifi, { tryState: 'failed' }); }; await send('MyNet', 'wrongpass', 140); check(nodes.result.textContent.includes('could not join MyNet') && nodes.open.hid === true && !nodes.join.disabled && nodes.now.textContent.includes('can\'t reach MyNet'), 'Wi-Fi: a wrong password is said, and it can be tried again');
    after = () => { deaf = true; }; await send('Other', '', 400); check(sent[0][1].password === '' && nodes.result.textContent.includes('has left this network') && nodes.result.textContent.includes('192.168.4.1'), 'Wi-Fi: the machine leaves this network: what to do, both ways'); deaf = false;
    refuse = 'could not save'; await send('MyNet', 'longenough', 20); check(nodes.result.textContent === 'Not sent: could not save', 'Wi-Fi: the machine\'s own reason'); refuse = '';
    nodes.show.l.click(); check(nodes.password.type === 'text' && nodes.show.textContent === 'HIDE', 'Wi-Fi: SHOW shows the password'); nodes.show.l.click(); check(nodes.password.type === 'password', 'Wi-Fi: and HIDE hides it'); }
  // ---- no page left behind (Skorch, 2026-12-24): every page on the card is reached from the main page, and every link leads somewhere ----
  { const pages = fs.readdirSync(W).filter((f) => f.endsWith('.html') && f !== 'index.html'), main = fs.readFileSync(W + 'index.html', 'utf8') + fs.readFileSync(W + 'app.js', 'utf8');
    const lost = pages.filter((f) => !main.includes("'/" + f + "'") && !main.includes('"/' + f + '"')); check(lost.length === 0, 'every page is reached from the main page: ' + lost);
    const dead = pages.concat('index.html').flatMap((f) => [...fs.readFileSync(W + f, 'utf8').matchAll(/(?:href|src)="\/?([\w.-]+\.(?:html|js|css|png))"/g)].map((m) => m[1])).filter((f) => !fs.existsSync(W + f)); check(dead.length === 0, 'every link and file leads somewhere: ' + dead);
    const back = pages.filter((f) => !/href="\/#(advanced|tuning)"[^>]*>BACK</.test(fs.readFileSync(W + f, 'utf8'))); check(back.length === 0, 'BACK goes to the page it was opened from: ' + back); }
  // ---- Maintenance, the profile order and the starter profiles (V2.4.0) ----
  { const ctx = { console, setTimeout: () => 0 }; vm.createContext(ctx); vm.runInContext(fs.readFileSync(W + 'app.js', 'utf8') + ';this.L = discreet.logic;', ctx); const L = ctx.L;
    check(L.profileOrder(['Maintenance', 'Blooming Espresso', 'Turbo Shot'], ['Maintenance']).join('|') === 'Maintenance||Blooming Espresso|Turbo Shot', 'the list: Maintenance, Classic, then the card\'s own');
    check(L.profileOrder(['Lever'], []).join('|') === '|Lever', 'an older machine: Classic first');
    const st = L.readStatus(Object.assign({}, status, { brewSwitchOn: true, shotState: 'hold', maintenanceAsk: true }));
    check(st.maintAsk && !st.scaleHold && L.weightLabel(st).text === 'PUMP WAITING', 'a shot in Maintenance: waiting, not zeroing the scale');
    // the water tank (V2.4.0): in the real status JSON, a shot waiting for an answer, and an older machine without one
    check(status.tank && status.tank.on === true && L.readStatus(status).tank.sizeL === 2.1 && L.readStatus(status).tank.leftL > 0, 'the tank, from the real status JSON');
    const tk = L.readStatus(Object.assign({}, status, { brewSwitchOn: true, shotState: 'hold', tank: { on: true, leftL: 0.21, low: true, ask: true } }));
    check(tk.tank.ask && tk.tank.leftL === 0.21 && !tk.scaleHold && L.weightLabel(tk).text === 'PUMP WAITING', 'the tank may be low: waiting, not zeroing the scale');
    const tl = L.readStatus(Object.assign({}, status, { brewSwitchOn: false, shotState: 'idle', tank: { on: true, leftL: 0.21, low: true, ask: true } })); check(tl.tank.ask && L.weightLabel(tl).text !== 'PUMP WAITING', 'the question stays when the switch is off, but no pump is waiting');
    check(L.readStatus({ settings: {} }).tank.on === false && L.readStatus({ settings: {} }).tank.ask === false, 'an older machine: no tank to watch');
    // the weight line on the graph (Skorch, 2026-12-24): real readings from his machine, where the cup weighs 257.6 g until the scale is zeroed
    const play = (rows, extra = {}) => { let line = null; return rows.map(([state, s, g, trust]) => { const r = L.weightPoint(L.readStatus(Object.assign({}, status, { brewSwitchOn: true, scaleOn: true, scaleSource: 'loadCell',
      shotState: state, shotSeconds: Math.max(0, Math.floor(s)), weightG: g, scaleTrust: trust || 'trusted' }, extra)), line, 9e5 + s * 1000); line = r.line; return r.g; }); };
    const wl = play([['idle', -2.5, 257.6, 'ignored'], ['hold', -2, 257.59, 'checking'], ['hold', -1.5, 257.53, 'checking'], ['hold', -0.5, 0.02, 'checking'], ['extraction', 0.2, 0.05], ['extraction', 3.6, 1.52], ['extraction', 8.4, 18.52], ['extraction', 12.4, 35.59], ['weightReached', 13.2, 42.46]]);
    check(wl.slice(0, 4).every((v) => v === null) && wl[4] === 0.05, 'the weight line starts at 0 with the pump, never at the weight of the cup'); check(wl[5] === 1.52 && wl[7] === 35.59 && wl[8] === 42.46, 'and then follows the coffee, drips included');
    check(play([['extraction', 0, 0], ['extraction', 15, 12], ['extraction', 16, -15.6, 'ignored'], ['extraction', 18, 18.1, 'ignored']]).join() === '0,12,,18.1', 'a cup that slides off leaves a gap, not a line to the bottom');
    check(play([['extraction', 0, 0], ['extraction', 20, 20], ['extraction', 20.5, 75], ['extraction', 21, 71], ['extraction', 21.5, 22]]).join() === '0,20,,,22', 'a knock in mid-shot leaves a gap, not a spike');
    check(play([['extraction', 0, 0], ['extraction', 20, 20], ['extraction', 20.5, 60], ['extraction', 23, 62], ['extraction', 26, 64]]).join() === '0,20,,,64', 'a weight that stays: the line goes on from there, after a gap');
    check(play([['extraction', 0, 257.6, 'ignored'], ['extraction', 40, 257.6, 'ignored']], { flushMode: true }).every((v) => v === null) && play([['extraction', 40, 257.6, 'ignored']]).every((v) => v === null), 'a flush, or a scale that was not zeroed: no weight line at all');
    check(play([['extraction', 10, 24.1]])[0] === 24.1 && play([['preinfusion', 0, 0], ['extraction', 12, 9.5]], { scaleSource: 'predict' }).join() === '0,9.5', 'the page opened in mid-shot, and predicted weight: drawn');
    { const page = fs.readFileSync(W + 'index.html', 'utf8'), app = fs.readFileSync(W + 'app.js', 'utf8');
      const ids = [...new Set([...app.matchAll(/\$\('(\w+)'\)/g)].map((m) => m[1]))].filter((id) => !['pageToast', 'btnProfiles2'].includes(id));
      const missing = ids.filter((id) => !page.includes('id="' + id + '"') && !app.includes(".id = '" + id + "'")); check(missing.length === 0, 'index.html has every part app.js asks for: ' + missing);
      const card = (id) => { const i = page.indexOf('id="' + id + '"'); return page.slice(i, page.indexOf('<!--', i)); };
      const remind = [...card('tankOv').matchAll(/data-remind="(\d+)"[^>]*>([^<]+)</g)].map((m) => m[1] + ' ' + m[2]).join();
      check(remind === '1 NEXT SHOT,3 IN 3 SHOTS,5 IN 5 SHOTS' && !/data-left/.test(page), 'the question before a shot: not empty yet, and when to ask again; no thirds or halves any more');
      check(["IT'S EMPTY<", "I'VE REFILLED IT<", 'CANCEL SHOT<'].every((t) => card('tankOv').includes(t)) && card('sizeOv').includes("IT'S EMPTY NOW<"), 'and empty, refilled or cancel; the size card can also be told that it ran dry'); }
    check(L.readStatus({ settings: {} }).valveRelay === true && L.readStatus({ settings: { valveRelay: false } }).valveRelay === false, 'the relay setting; an older machine counts as fitted');
    check(L.readStatus({ settings: {} }).relayHigh === null && L.readStatus({ settings: { valveRelayHigh: true } }).relayHigh === true && L.readStatus({ settings: { valveRelayHigh: false } }).relayHigh === false, 'which way the relay\'s jumper is; an older machine has no such setting, so the page does not show it (V2.4.8)');
    [0, 1, 2, 3].forEach((i) => check(L.template(i).temperatureC === 90, 'template ' + i + ' is at 90 C'));
    const files = fs.readdirSync(W + 'profiles').sort();
    check(files.join('|') === 'Blooming Espresso.json|Spring Lever.json|Turbo Shot.json', 'the three starter profiles: ' + files.join(', '));
    files.forEach((f) => { const p = JSON.parse(fs.readFileSync(W + 'profiles/' + f, 'utf8')); check(p.name + '.json' === f && p.temperatureC === 90 && L.profileFromJson(p).steps.length === p.steps.length, f + ': 90 C, named after its file'); });
    const tpl = JSON.parse(fs.readFileSync(W + 'config.json', 'utf8')); check(tpl.profile === 'Maintenance' && tpl.valveRelay === false && tpl.brewTempC === 90 && tpl.wifiSsid === '', 'the card\'s settings template starts in Maintenance'); }
  // ---- the new install test page (install_page.js, V2.4.0) ----
  { const html = fs.readFileSync(W + 'install.html', 'utf8');
    const ids = [...new Set([...fs.readFileSync(W + 'install_page.js', 'utf8').matchAll(/(?:\$|show)\('(\w+)'/g)].map((m) => m[1]))];
    ids.forEach((id) => check(html.includes('id="' + id + '"'), 'install.html has #' + id));
    const nodes = {}, g2d = new Proxy({}, { get: (t, k) => (k in t ? t[k] : () => {}), set: (t, k, v) => { t[k] = v; return true; } });
    const make = () => { const n = { textContent: '', className: '', width: 560, height: 260, kids: [], style: {}, hid: false, append(...c) { this.kids.push(...c); }, appendChild(c) { this.kids.push(c); }, getContext: () => g2d,
      classList: { toggle(c, on) { if (c === 'hidden') n.hid = on; } }, addEventListener(t, f) { (this.l = this.l || {})[t] = f; } }; return n; };
    ids.forEach((id) => { nodes[id] = make(); });
    const base = { phase: 'idle', running: false, message: '', warning: '', valveRelay: false, brewSwitchOn: false, pressureBar: 0, temperatureC: 25, pumpPower: 0, step: 0, pressure: '', valve: '', heater: '', topBar: 0,
      bars: [3, 4, 5, 6, 7, 8, 9, 10], temps: [40, 60, 80, 90].map((c) => ({ c, seconds: 0, overC: 0, skipped: false })), graph: 'pressure', rowCount: 0, rows: [] };
    let now = base, tick = null; const sent = [], froms = [];
    const answer = (o) => ({ ok: true, status: 200, text: async () => JSON.stringify(o), json: async () => o });
    const ctx = { console, Date, setInterval: (f) => { tick = f; return 0; }, setTimeout, encodeURIComponent, location: { href: '' }, getComputedStyle: () => ({ getPropertyValue: () => '' }),
      fetch: async (p, o = {}) => { if (o.method === 'POST') { sent.push([p, JSON.parse(o.body)]); return answer({ ok: true }); } froms.push(p); return answer(now); },
      document: { getElementById: (id) => nodes[id], createElement: make, documentElement: {} } };
    const wait = () => new Promise((r) => setTimeout(r, 15)), poll = async (o) => { now = Object.assign({}, base, o); tick(); await wait(); };
    run(['api.js', 'install_page.js'], ctx); await wait();
    check(nodes.checks.kids.length === 6, 'install: pressure, valve and four temperatures listed');
    // each pressure on its own (Skorch, 2026-12-24): what the cells under "Pressure" say
    const bars = async (o) => { nodes.checks.kids.length = 0; await poll(o); const g = nodes.checks.kids[1]; return g && g.className === 'bars' ? g.kids.map((c) => c.kids.map((k) => k.textContent).join(': ')) : []; };
    const some = (n) => [3.1, 4.05, 5.2, 6, 7.1, 8, 9.1, 10.2].map((h, i) => (i < n ? h : 0));
    let b = await bars({ phase: 'climb', running: true, step: 0, held: some(0) }); check(b.length === 8 && b[0] === '3 bar: CLIMBING...' && b[1] === '4 bar: -' && b[7] === '10 bar: -', 'install: 3 to 10 bar listed one by one');
    b = await bars({ phase: 'hold', running: true, step: 2, held: some(2) }); check(b[0] === '3 bar: OK, held 3.1' && b[1] === '4 bar: OK, held ' + (4.05).toFixed(1) && b[2] === '5 bar: HOLDING...' && b[3] === '6 bar: -', 'install: a pressure passes only once it has held, with what it held');
    b = await bars({ phase: 'failed', pressure: 'failed', step: 3, held: some(3) }); check(b[2].startsWith('5 bar: OK') && b[3] === '6 bar: FAILED' && b[4] === '7 bar: -', 'install: the pressure that failed is marked');
    b = await bars({ phase: 'heat', running: true, pressure: 'warning', step: 0, held: some(6), graph: 'temperature' }); check(b[5].startsWith('8 bar: OK') && b[6] === '9 bar: NOT REACHED' && b[7] === '10 bar: -', 'install: a 9 bar OPV: the first one it could not reach, also while it heats');
    b = await bars({ phase: 'failed', pressure: 'ok', valve: 'failed', held: some(0) }); check(b.every((t) => t.endsWith(': OK')), 'install: passed before a restart: OK, with no numbers');
    b = await bars({ phase: 'idle', held: some(0) }); check(b.length === 8 && b.every((t) => t.endsWith(': -')), 'install: nothing before it starts'); nodes.checks.kids.length = 0; await poll({});
    nodes.start.l.click(); await wait(); check(nodes.relayOv.hid === false && sent.length === 0, 'install: relay off: START asks first'); nodes.relayOn.l.click(); await wait();
    check(sent.length === 2 && sent[0][1].command === 'valveRelayOn' && sent[1][0] === '/api/installtest' && sent[1][1].action === 'start', 'install: TURN ON switches the relay on, then starts');
    await poll({ phase: 'climb', running: true, step: 2, message: 'Climbing to 5 bar', rowCount: 2, rows: [[0, 0, 150], [0.25, 0.4, 150]] }); check(nodes.status.textContent === 'Climbing to 5 bar', 'install: the machine\'s message');
    await poll({ phase: 'climb', running: true, step: 2, message: 'x', rowCount: 3, rows: [[0.5, 0.8, 150]] }); check(froms[froms.length - 1].endsWith('from=2'), 'install: only new rows are asked for');
    sent.length = 0; await poll({ phase: 'switchOff', running: true, message: 'x', rowCount: 3, rows: [] }); check(nodes.switchOv.hid === false, 'install: pressure done: TURN THE BREW SWITCH OFF, full screen');
    nodes.switchStop.l.click(); await wait(); check(sent.length === 1 && sent[0][1].action === 'stop', 'install: that card can stop the test too');
    await poll({ phase: 'heat', running: true, graph: 'temperature', rowCount: 1, rows: [] }); check(nodes.switchOv.hid === true, 'install: the card goes away by itself'); await poll({ phase: 'heat', running: true, graph: 'temperature', rowCount: 1, rows: [[0, 25, 40]] }); check(froms[froms.length - 1].endsWith('from=0'), 'install: the temperature graph starts from its first row');
    await poll({ phase: 'passed', pressure: 'warning', valve: 'ok', heater: 'ok', warning: '9 bar OPV', graph: 'temperature' }); check(nodes.passOv.hid === false && nodes.passTitle.textContent.includes('ONE THING') && nodes.passWarn.textContent === '9 bar OPV', 'install: finished with a warning says so');
    sent.length = 0; nodes.toClassic.l.click(); await wait(); check(sent[0][0] === '/api/profiles/select' && sent[0][1].name === '' && ctx.location.href === '/', 'install: SWITCH TO CLASSIC');
    await poll({ phase: 'failed', heater: 'failed', step: 1, message: 'Check your PID values. Ask on the Discord.', graph: 'temperature' }); check(nodes.note.textContent.includes('PID') && nodes.note.kids.length === 1, 'install: a failure shows why, with a link to the Discord'); }
  // ---- predicted weight calibration page (calibrate_page.js, 2026-12-20) ----
  { const html = fs.readFileSync(W + 'calibrate.html', 'utf8');
    const ids = [...fs.readFileSync(W + 'calibrate_page.js', 'utf8').matchAll(/\$\('(\w+)'\)/g)].map((m) => m[1]);
    ids.forEach((id) => check(html.includes('id="' + id + '"'), 'calibrate.html has #' + id));
    const ft = { firmware: 'V2.3.9',
      flow: { armed: false, phase: 'done', message: 'All done.', seconds: 10, next: 12, power: 255, liveG: 0, scale: true, powers: [],
              results: [] },
      log: { on: true, logging: false, shots: [{ file: 1, seconds: 30, pumpedG: 90, predictedG: 36, scaleG: -1, cupG: 35, avgBar: 8, used: true }, { file: 2, seconds: 12, pumpedG: 11, predictedG: 0, scaleG: 0.1, cupG: -1, avgBar: 8, used: false }] },
      live: { brewSwitchOn: false, pumpPower: 0, pressureBar: 0, scaleG: 0, pumpedG: 0, predictedG: 0 },
      model: { ready: false, builtIn: true, powerPerBar: 4, stallBar: 18, retainG: 40.9, learning: true, table: [{ power: 100, gPerS: 0 }, { power: 255, gPerS: 8.35 }] },
      flowFit: { ok: true, table: [{ power: 150, gPerS: 5.5 }, { power: 255, gPerS: 8.4 }] },
      shotFit: { ok: false, shots: 1, needShots: 4, retainG: 0, rmsNowG: 2.4, rmsFitG: 0 },
      learn: { shots: 1, need: 5, done: false } };
    const nodes = {};
    [...new Set(ids)].forEach((id) => { nodes[id] = { id, textContent: '', innerHTML: '', checked: false, disabled: false,
      classList: { toggle(c, on) { this[c] = on; }, add() {}, remove() {} }, addEventListener(t, f) { (this.l = this.l || {})[t] = f; }, tBodies: [{ innerHTML: '' }] }; });
    const posts = [], asked = [];
    const fetchCal = async (path, opt = {}) => { if (opt.method === 'POST') posts.push(JSON.parse(opt.body));
      return { ok: true, status: 200, json: async () => (opt.method === 'POST' ? { ok: true } : ft) }; };
    const ctx = { console, setInterval: () => 0, fetch: fetchCal, Date, confirm: (t) => { asked.push(t); return true; }, getComputedStyle: () => ({ getPropertyValue: () => '' }),
                  document: { getElementById: (id) => nodes[id], documentElement: {} } };
    run(['calibrate_page.js'], ctx); await new Promise((r) => setTimeout(r, 20));
    check(nodes.inUse.innerHTML.includes('Switched off') && nodes.inUse.innerHTML.includes('built in') && nodes.inUse.innerHTML.includes('Learning: <b>on'), 'calibrate: what is in use');
    check(nodes.flowTable.tBodies[0].innerHTML.includes('<td>150</td><td>5.50</td><td></td>') && nodes.flowTable.tBodies[0].innerHTML.includes('<td>255</td><td>8.40</td><td>8.35</td>'), 'calibrate: measured beside in use, per power');
    check(nodes.flowSave.disabled === false, 'calibrate: SAVE PUMP TEST ready');
    check(nodes.fit.innerHTML.includes('2.4 g') && nodes.logSwitch.disabled === false, 'calibrate: how far off the numbers in use are; predicted weight off, so learning can be switched');
    check(nodes.shotTable.tBodies[0].innerHTML.includes('value="35.0"'), 'calibrate: the shot\'s cup weight in its box');
    { const rowsOut = nodes.shotTable.tBodies[0].innerHTML.split('<tr').slice(1);
      check(rowsOut.length === 2 && !rowsOut[0].includes('unused') && rowsOut[1].includes('class="unused"') && nodes.unusedNote.classList.hidden === false, 'calibrate: a shot that is not learnt from is crossed out, and says why'); }
    nodes.flowStart.l.click(); nodes.builtIn.l.click(); nodes.flowSave.l.click();
    await new Promise((r) => setTimeout(r, 20));
    check(posts.some((p) => p.action === 'arm' && !p.powers) && posts.some((p) => p.action === 'builtIn'), 'calibrate: START (the built-in list), BUILT-IN');
    check(posts.some((p) => p.action === 'saveFlow') && asked.some((t) => /pump test/.test(t) && /learning starts again/.test(t)) && asked.some((t) => /built-in/.test(t) && /learning starts again/.test(t)), 'calibrate: SAVE PUMP TEST and BUILT-IN say that the learning starts again');
    nodes.shotTable.l.focusout({ target: { dataset: { shot: '0' }, value: '36.4' } }); await new Promise((r) => setTimeout(r, 20));
    check(posts.some((p) => p.action === 'cup' && p.shot === 0 && p.grams === 36.4), 'calibrate: a typed cup weight is sent');
    const sent = () => posts.filter((p) => p.action === 'cup').length; const before = sent();
    nodes.shotTable.l.focusout({ target: { dataset: { shot: '1' }, value: '0.1', defaultValue: '0.1' } }); await new Promise((r) => setTimeout(r, 20));
    check(sent() === before, 'calibrate: a box left as it was sends nothing');
    nodes.shotTable.l.focusout({ target: { dataset: { shot: '0' }, value: '0', defaultValue: '35.0' } }); await new Promise((r) => setTimeout(r, 20));
    check(posts.some((p) => p.action === 'cup' && p.shot === 0 && p.grams === 0), 'calibrate: 0 leaves a shot out'); }

  // ---- error handling ----
  { const ctx = { fetch: makeFetch({ 'POST /api/adjust': { ok: false, status: 400, body: { error: 'Unknown parameter' } } }) }; run(['api.js'], ctx);
    let message = ''; try { await vm.runInContext('api.adjust("x", 1)', ctx); } catch (e) { message = e.message + ':' + e.status; } check(message === 'Unknown parameter:400', 'errors from the machine become exceptions with the message and status'); }
  console.log(failures ? failures + ' CHECK(S) FAILED' : 'All page script checks passed'); process.exit(failures ? 1 : 0);
})();
