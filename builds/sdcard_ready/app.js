// ============================================================================
// app.js  -  the main web page: the touchscreen's pages.
//
// Two layouts, chosen by the window's shape (fitLayout): a phone layout for
// narrow or upright windows, and the touchscreen's own 1024 x 600 layout,
// scaled to fit, for wide landscape windows (computers, tablets held sideways).
// Light or dark colours, chosen on the Settings page and kept by this browser.
//
//   Brew      pressure gauge, weight, temperature, shot timer, live graph, and
//             PROFILES / BREW / STEAM / TARE / FLUSH
//   Controls  + and - tiles for the Classic shot settings (greyed out, except
//             brew temperature, while a pressure profile is in use)
//   Settings  saved brew and steam temperature and brew weight, SAVE; the ways into
//             PID (Kp, Ki, Kd, PID only) and ADVANCED (offsets, graph time, scale
//             calibration, the OPV check, predicted weight); Wi-Fi and files; dark mode.
//             The same pages as the touchscreen (2026-12-20), each with BACK
//   Profiles  the pressure profiles on the machine, and the profile editor
//
// It reads /api/status 4 times a second (as the screen does), and only while
// the page is showing. Same rules as the touchscreen: the machine checks every
// change and the page shows its reason if it refuses one.
//
// The first part ("logic") has no page in it, so the tests can run it on its
// own. Needs api.js; alerts.js handles the machine's errors and messages.
// ============================================================================
'use strict';

const discreet = (() => {
  // ---------------------------------------------------------------- logic ----
  const STATUS_MS = 250;
  const OFFLINE_AFTER_FAILS = 3;
  const SAMPLE_MS = 500;                       // the graph takes a reading every 0.5 s
  const GRAPH = { min: 15, max: 120, step: 5, start: 45, key: 'discreetGraphSecs' };
  const TEMP_CHART_HALF_C = 10;                // the graph: the set temperature in the middle, this many degrees above and below
  const NAME_CHARS = /[^A-Za-z0-9 _.\-]/g;

  // built-in limits: replaced by /api/limits once it is read
  const limits = {
    settings: { pidKp: [0, 500], pidKi: [0, 200], pidKd: [0, 200], tempOffsetC: [0, 15], weightOffsetG: [0, 10],
                brewTempC: [0, 100], steamTempC: [120, 150], targetWeightG: [0, 100] },
    live: { extractionPressureBar: [3, 12], preinfusionS: [0, 20], preinfusionPressureBar: [1, 9], bloomS: [0, 20] },
    brewTempAdjust: [10, 96],
    profile: { maxSteps: 20, minBar: 1, maxBar: 12, maxStepS: 90, minUntilBar: 0.5, maxWeightG: 100, nameMaxLength: 40 },
  };

  function applyLimits(j) {
    if (!j) return;
    const take = (arr, into) => (arr || []).forEach((o) => {
      if (o && into[o.key] && typeof o.min === 'number' && typeof o.max === 'number' && o.min < o.max) into[o.key] = [o.min, o.max];
    });
    take(j.settings, limits.settings);
    take(j.live, limits.live);
    const a = j.brewTempAdjust;
    if (a && typeof a.min === 'number' && typeof a.max === 'number' && a.min < a.max) limits.brewTempAdjust = [a.min, a.max];
    if (j.profile) Object.keys(limits.profile).forEach((k) => { if (typeof j.profile[k] === 'number') limits.profile[k] = j.profile[k]; });
  }

  const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
  const trim = (v) => (Math.abs(v - Math.round(v)) < 0.05 ? String(Math.round(v)) : v.toFixed(1));

  // /api/status -> what the pages show (the same fields the touchscreen reads)
  function readStatus(j) {
    const set = j.settings || {}, live = j.live || {}, prof = j.profile || {}, pa = j.predictAsk || {};
    const brewOn = !!j.brewSwitchOn;
    const d = {
      temp: j.temperatureC || 0, pressure: j.pressureBar || 0, weight: j.weightG || 0,
      setpoint: Math.trunc(j.targetTempC || 0),
      pressureSetpoint: live.extractionPressureBar || 0, preinfS: live.preinfusionS || 0,
      bloomS: live.bloomS || 0, preinfBar: live.preinfusionPressureBar || 0,
      seconds: j.shotSeconds || 0, pumpPower: j.pumpPower || 0,
      targetWeight: set.targetWeightG || 0, weightOffset: set.weightOffsetG || 0,
      scaleOn: !!j.scaleOn, steaming: !!j.steaming,
      source: j.scaleSource === 'bluetooth' ? 1 : j.scaleSource === 'loadCell' ? 2 : j.scaleSource === 'predict' ? 3 : 0,
      weighWith: j.weighWith || 'none', weightOn: (j.weighWith || 'none') !== 'none',
      tuneAsk: !!pa.pending, tuneTargetG: pa.predictedG || pa.targetG || 0,
      // learning (machine V2.3.12): on, shots with a cup weight, and the scale's report after a shot
      learning: !!pa.learning, learnShots: pa.shots || 0, learnNeed: pa.need || 5, learnDone: pa.done !== false,
      predictOn: j.weighWith === 'predict', pidOnly: !!set.pidOnly,
      valveRelay: set.valveRelay !== false,   // the 3-way valve relay is fitted (V2.4.0; older machines do not say)
      relayHigh: typeof set.valveRelayHigh === 'boolean' ? set.valveRelayHigh : null,   // its jumper is on H, not L (V2.4.8; null: this machine has no such setting)
      maintAsk: !!j.maintenanceAsk,           // a shot in Maintenance waits for an answer
      // the water tank (V2.4.0): watched, litres left by the count, and a shot waiting for an answer
      tank: { on: !!(j.tank && j.tank.on), leftL: (j.tank && j.tank.leftL) || 0, sizeL: set.tankLitres || 0, ask: !!(j.tank && j.tank.ask) },
      report: { pending: !!(pa.report && pa.report.pending), cupG: (pa.report && pa.report.cupG) || 0,
                predictedG: (pa.report && pa.report.predictedG) || 0, by: (pa.report && pa.report.by) || 'scale' },
      brewOn, scaleWaiting: !!j.scaleWaiting, flushMode: !!j.flushMode,
      profileName: prof.name || '', profileStep: prof.step || 0, profileSteps: prof.steps || 0,
      profileTargetBar: prof.targetBar || 0, firmware: j.firmware || '', memory: j.memory || null, wifiDbm: (j.wifi && j.wifi.signalDbm) || 0,
      lastRestart: j.lastRestart || '',   // why the machine last restarted (V2.3.12)
    };
    d.scaleHold = brewOn && j.shotState === 'hold' && !d.maintAsk && !d.tank.ask;
    d.pouring = brewOn && !d.maintAsk && !d.tank.ask && ['preinfusion', 'bloom', 'extraction'].includes(j.shotState);
    d.weightStopOff = brewOn && !d.scaleHold && d.source > 0 && j.scaleTrust === 'ignored';
    if (d.profileName) d.targetWeight = prof.stopAtWeightG || 0;   // a profile's own stop weight
    return d;
  }

  // the label at the top right of the weight card
  function weightLabel(d) {
    if (d.maintAsk || (d.tank.ask && d.brewOn)) return { text: 'PUMP WAITING', colour: 'amber' };   // (the tank question stays when the switch goes off)
    if (!d.weightOn) return { text: 'WEIGHT OFF', colour: 'dim' };
    if (d.scaleWaiting) return { text: 'SCALE PROBLEM', colour: 'red' };
    if (d.scaleHold) return { text: 'ZEROING SCALE...', colour: 'amber' };
    if (d.weightStopOff) return { text: 'NO WEIGHT STOP', colour: 'amber' };
    if (!d.scaleOn) return { text: 'DISABLED', colour: 'dim' };      // no scale fitted, or it stopped answering
    return { text: d.source === 1 ? 'BLE SCALE' : d.source === 2 ? 'LOAD CELL' : d.source === 3 ? 'PREDICT' : 'SCALE', colour: 'green' };
  }

  // the two lines at the bottom of Settings, PID and Advanced (a third does not fit on a computer):
  // the machine's version and why it last restarted, then its memory readings (lowest and spare are
  // the worst since the machine started)
  const signalWord = (dbm) => dbm >= -50 ? 'excellent' : dbm >= -60 ? 'strong' : dbm >= -70 ? 'good' : dbm >= -80 ? 'weak' : 'poor';
  function versionLine(d) {
    let t = 'Machine' + (d && d.firmware ? ' ' + d.firmware : '');
    if (d && d.wifiDbm) t += '  ·  Wi-Fi ' + signalWord(d.wifiDbm);
    if (d && d.lastRestart) t += '  ·  Last restart: ' + d.lastRestart;
    const m = d && d.memory;
    if (m) {
      const kb = (b) => (b / 1024).toFixed(1);
      const spare = (b) => (b >= 0 ? kb(b) + ' KB' : 'off');
      t += '\nMemory ' + Math.round(m.freeBytes / 1024) + ' KB free, lowest ' + Math.round(m.lowestFreeBytes / 1024) + ' KB' +
           '  ·  Spare stack: loop ' + spare(m.loopStackSpareBytes) + ', scale ' + spare(m.scaleStackSpareBytes) +
           ', load cell ' + spare(m.loadCellStackSpareBytes);
    }
    return t;
  }

  // the four lines under the shot timer (the last one opens Profiles)
  function infoLines(d) {
    if (!d.profileName) {
      return ['Pre-inf  ' + d.preinfS + 's @ ' + Math.round(d.preinfBar) + ' bar', 'Bloom  ' + d.bloomS + ' s',
              'Pressure  ' + d.pressureSetpoint + ' bar', 'Profile  Classic'];
    }
    const lines = ['Pressure profile'];
    if (d.profileStep > 0) {
      lines.push('Step ' + d.profileStep + ' of ' + d.profileSteps);
      lines.push(d.profileTargetBar > 0 ? 'Target ' + trim(d.profileTargetBar) + ' bar' : 'Pump off');
    } else {
      lines.push('Ready');
      lines.push(d.targetWeight > 0 ? 'Stop at ' + Math.round(d.targetWeight) + ' g' : 'No weight stop');
    }
    lines.push('Profile  ' + d.profileName);
    return lines;
  }

  const timerText = (s) => Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0');

  // the temperature ring: green within 2 degrees, blue below, red above
  function tempColour(temp, target) {
    const diff = temp - target;
    return Math.abs(diff) <= 2 ? 'green' : diff < 0 ? 'blue' : 'red';
  }

  // ---- pressure profiles (the machine's JSON, as the touchscreen reads and writes it) ----
  function profileFromJson(j) {
    return {
      name: j.name || '', temperatureC: typeof j.temperatureC === 'number' ? j.temperatureC : 93,
      stopAtWeightG: j.stopAtWeightG || 0, rampDown: j.atWeight === 'rampDown',
      steps: (j.steps || []).map((o) => ({
        name: o.name || '', pumpOff: o.pump === 'off',
        pressureBar: typeof o.pressureBar === 'number' ? o.pressureBar : 9, ramp: o.transition === 'ramp',
        seconds: typeof o.seconds === 'number' ? o.seconds : 10,
        untilPressureBar: o.untilPressureBar || 0, untilWeightG: o.untilWeightG || 0,
      })),
    };
  }

  function profileToJson(p) {
    return {
      name: p.name, temperatureC: p.temperatureC, stopAtWeightG: p.stopAtWeightG,
      atWeight: p.rampDown ? 'rampDown' : 'dump',
      steps: p.steps.map((s) => {
        const o = {};
        if (s.name) o.name = s.name;
        if (s.pumpOff) o.pump = 'off';
        else { o.pressureBar = s.pressureBar; o.transition = s.ramp ? 'ramp' : 'jump'; }
        o.seconds = s.seconds;
        if (s.untilPressureBar > 0) o.untilPressureBar = s.untilPressureBar;
        if (s.untilWeightG > 0) o.untilWeightG = s.untilWeightG;
        return o;
      }),
    };
  }

  // "ramp to 9 bar, 4 s, until 3 bar"
  function stepText(s) {
    let until = '';
    if (s.untilPressureBar > 0) until = 'until ' + trim(s.untilPressureBar) + ' bar';
    else if (s.untilWeightG > 0) until = 'until ' + Math.round(s.untilWeightG) + ' g';
    const head = s.pumpOff ? 'pump off, ' + s.seconds + ' s' : (s.ramp ? 'ramp to ' : '') + trim(s.pressureBar) + ' bar, ' + s.seconds + ' s';
    return head + (until ? ', ' + until : '');
  }

  function profileSummary(p) {
    return p.stopAtWeightG > 0
      ? Math.round(p.temperatureC) + '°C  |  stop at ' + Math.round(p.stopAtWeightG) + ' g  |  then ' + (p.rampDown ? 'ramp down' : 'dump the pressure')
      : Math.round(p.temperatureC) + '°C  |  no weight stop';
  }

  const step = (name, bar, s, ramp, untilBar, untilG, off) =>
    ({ name, pressureBar: bar, seconds: s, ramp, untilPressureBar: untilBar, untilWeightG: untilG, pumpOff: off });

  // All at 90 C, a good middle ground (Skorch, V2.4.0): about 93 for light roasts, 88 for dark.
  function template(which) {
    switch (which) {
      case 0: return { name: 'Blooming', temperatureC: 90, stopAtWeightG: 36, rampDown: true,
        steps: [step('Pre-infusion', 3, 8, false, 3, 0, false), step('Bloom', 0, 5, false, 0, 0, true), step('', 10, 5, true, 0, 0, false), step('', 7, 5, true, 0, 0, false)] };
      case 1: return { name: 'Lever', temperatureC: 90, stopAtWeightG: 36, rampDown: false,
        steps: [step('Pre-infusion', 3, 8, false, 3, 0, false), step('Peak', 9, 6, true, 0, 0, false), step('Decline', 6, 25, true, 0, 0, false)] };
      case 2: return { name: 'Turbo', temperatureC: 90, stopAtWeightG: 45, rampDown: false, steps: [step('', 6, 30, false, 0, 0, false)] };
      default: return { name: 'Simple', temperatureC: 90, stopAtWeightG: 36, rampDown: false,
        steps: [step('Pre-infusion', 3, 8, false, 0, 0, false), step('', 9, 30, false, 0, 0, false)] };
    }
  }

  // The step panel's buttons, as on the touchscreen. Changes s in place.
  function stepChange(s, what, dir) {
    const L = limits.profile;
    switch (what) {
      case 'spBar': s.pressureBar = clamp(s.pressureBar + 0.5 * dir, L.minBar, L.maxBar); break;
      case 'spSec': s.seconds = clamp(s.seconds + dir, 1, L.maxStepS); break;
      case 'spUBar':
        if (dir < 0) s.untilPressureBar = s.untilPressureBar <= L.minUntilBar ? 0 : s.untilPressureBar - 0.5;
        else s.untilPressureBar = s.untilPressureBar <= 0 ? (s.pumpOff ? 3 : s.pressureBar) : clamp(s.untilPressureBar + 0.5, L.minUntilBar, L.maxBar);
        break;
      case 'spUG':
        if (dir < 0) s.untilWeightG = s.untilWeightG <= 1 ? 0 : s.untilWeightG - 1;
        else s.untilWeightG = s.untilWeightG <= 0 ? 10 : clamp(s.untilWeightG + 1, 1, L.maxWeightG);
        break;
    }
  }

  // The Profiles page's order (Skorch, V2.4.0): Maintenance, Classic (""), then the card's own, as the
  // machine lists them (alphabetical). An older machine has no built-in list: Classic first.
  const profileOrder = (names, builtIn) => names.filter((n) => builtIn.includes(n)).concat([''], names.filter((n) => !builtIn.includes(n)));

  // a name already on the card? (the SD card ignores capitals: "Test" and "test" are one file)
  const nameTaken = (names, name) => names.some((n) => n.toLowerCase() === name.toLowerCase());
  const cleanName = (t) => t.replace(NAME_CHARS, '').slice(0, limits.profile.nameMaxLength);

  // The live graph (0 to 120 high). Temperature: the set temperature in the middle,
  // TEMP_CHART_HALF_C degrees above and below. Weight: 0 at the bottom and the target
  // weight at the top (60 g with no weight stop).
  const tempToChart = (t, setC) => clamp(60 + (t - setC) / TEMP_CHART_HALF_C * 60, 0, 120);
  const weightTop = (targetG) => (targetG > 0 ? targetG : 60);

  // Which layout for a window this size: the screen's (scaled to fit, never above
  // 2x) when the window is wider than tall and the screen's page would show at
  // 80% or more; otherwise the phone layout.
  const LAYOUT = { w: 1024, h: 600, minScale: 0.8, maxScale: 2, margin: 12 };
  function layoutFor(vw, vh) {
    const fit = Math.min((vw - 2 * LAYOUT.margin) / LAYOUT.w, (vh - 2 * LAYOUT.margin) / LAYOUT.h);
    const wide = vw > vh && fit >= LAYOUT.minScale;
    return { wide, scale: wide ? Math.min(fit, LAYOUT.maxScale) : 1 };
  }

  // The weight to draw on the graph, or null. The scale reads the cup until it has been zeroed for the shot, and that drew a line
  // from top to bottom (Skorch, 2026-12-24). So the line starts at 0 with the pump, once the scale has been zeroed, and only goes
  // where coffee can take it: 8 g a second (the machine's own limit) and 4 g for the scale itself. Anything else (a knock, a cup that
  // slides off or is lifted) leaves a gap: a jump is never drawn. A flush, or a scale that was not zeroed, draws no weight at all.
  // The same as the touchscreen. line: this shot's, null until the pump runs, then { draw, g, at }: the last weight drawn, and when.
  function weightPoint(d, line, now) {
    if (!line && d.pouring) line = { draw: !d.flushMode && !d.weightStopOff, g: 0, at: now - d.seconds * 1000 };
    if (!line || !line.draw || !d.scaleOn || d.weight < -3 || Math.abs(d.weight - line.g) > 4 + 8 * (now - line.at) / 1000) return { line, g: null };
    return { line: { draw: true, g: d.weight, at: now }, g: Math.max(0, d.weight) };
  }

  const logic = { limits, applyLimits, readStatus, weightLabel, weightPoint, infoLines, versionLine, timerText, tempColour, profileFromJson,
                  profileToJson, stepText, profileSummary, template, stepChange, nameTaken, profileOrder, cleanName, trim, clamp, layoutFor,
                  tempToChart, weightTop };

  // ----------------------------------------------------------------- page ----
  const $ = (id) => document.getElementById(id);
  const css = (name) => 'var(--' + name + ')';
  const SVGNS = 'http://www.w3.org/2000/svg';
  // the colours come from app.css, so they follow light or dark mode
  const COLOURS = {};
  ['blue', 'red', 'green', 'teal', 'amber', 'ltgreen', 'text', 'dim', 'track', 'grey', 'temptarget'].forEach((k) => { COLOURS[k] = css(k); });
  const paint = (name) => getComputedStyle(document.documentElement).getPropertyValue('--' + name).trim();   // for the canvas
  const DARK_KEY = 'discreetDark';

  let d = null;                     // the latest status
  let online = false, fails = 0, everOnline = false;
  let page = 'brew';

  function svg(tag, attrs, parent) {
    const n = document.createElementNS(SVGNS, tag);
    // colours go in the style, where var(--name) works
    Object.keys(attrs).forEach((k) => { if (k === 'stroke' || k === 'fill') n.style[k] = attrs[k]; else n.setAttribute(k, attrs[k]); });
    if (parent) parent.appendChild(n);
    return n;
  }
  function el(tag, className, parent, text) {
    const n = document.createElement(tag);
    if (className) n.className = className;
    if (text !== undefined) n.textContent = text;
    if (parent) parent.appendChild(n);
    return n;
  }
  function setText(node, t) { if (node && node.textContent !== t) node.textContent = t; }

  // ---- rings (a 270 degree arc, open at the bottom, like the screen's dials) ----
  const pt = (cx, cy, r, a) => [cx + r * Math.cos(a * Math.PI / 180), cy + r * Math.sin(a * Math.PI / 180)];
  function arcPath(cx, cy, r, a0, a1) {
    if (a1 - a0 < 0.05) return '';
    const p0 = pt(cx, cy, r, a0), p1 = pt(cx, cy, r, a1);
    return 'M' + p0[0].toFixed(2) + ' ' + p0[1].toFixed(2) + ' A' + r + ' ' + r + ' 0 ' + (a1 - a0 > 180 ? 1 : 0) + ' 1 ' + p1[0].toFixed(2) + ' ' + p1[1].toFixed(2);
  }
  function makeRing(container, width, marker) {
    const s = svg('svg', { viewBox: '0 0 100 100' });
    container.prepend(s);
    const r = 50 - width / 2 - (marker ? 3 : 0);
    svg('path', { d: arcPath(50, 50, r, 135, 405), stroke: COLOURS.track, 'stroke-width': width, fill: 'none', 'stroke-linecap': 'round' }, s);
    const ind = svg('path', { d: '', stroke: COLOURS.blue, 'stroke-width': width, fill: 'none', 'stroke-linecap': 'round' }, s);
    const mark = marker ? svg('path', { d: '', stroke: COLOURS.text, 'stroke-width': width + 6, fill: 'none' }, s) : null;
    return { r, ind, mark, frac: -1, colour: '' };
  }
  function setRing(ring, frac, colour) {
    frac = clamp(frac, 0, 1);
    if (Math.abs(frac - ring.frac) > 0.001) { ring.frac = frac; ring.ind.setAttribute('d', arcPath(50, 50, ring.r, 135, 135 + 270 * frac)); }
    if (colour !== ring.colour) { ring.colour = colour; ring.ind.style.stroke = COLOURS[colour]; }
  }
  function setMarker(ring, frac) {
    const a = 135 + 270 * clamp(frac, 0.01, 0.99);
    ring.mark.setAttribute('d', arcPath(50, 50, ring.r, a - 1.5, a + 1.5));
  }

  // ---- the pressure gauge (0 to 12 bar over 240 degrees, coloured bands) ----
  let needle = null;
  function buildGauge() {
    const s = svg('svg', { viewBox: '0 0 200 200' });
    $('gauge').prepend(s);
    const a = (bar) => 150 + bar / 12 * 240;
    [[0, 3, 'grey'], [3, 7, 'blue'], [7, 10, 'green'], [10, 12, 'red']].forEach(([lo, hi, c]) =>
      svg('path', { d: arcPath(100, 100, 92, a(lo), a(hi)), stroke: COLOURS[c], 'stroke-width': 5, fill: 'none' }, s));
    for (let i = 0; i <= 60; i++) {                                   // a tick every 0.2 bar, a big one every bar
      const major = i % 5 === 0, ang = a(i / 5);
      const p0 = pt(100, 100, major ? 72 : 80, ang), p1 = pt(100, 100, 88, ang);
      svg('line', { x1: p0[0], y1: p0[1], x2: p1[0], y2: p1[1], stroke: major ? COLOURS.dim : COLOURS.grey, 'stroke-width': major ? 3 : 1.5 }, s);
      if (major && (i / 5) % 2 === 0) {
        const q = pt(100, 100, 58, ang);
        const t = svg('text', { x: q[0], y: q[1] + 5, 'text-anchor': 'middle', 'font-size': 15, fill: COLOURS.dim }, s);
        t.textContent = String(i / 5);
      }
    }
    needle = svg('line', { x1: 100, y1: 100, x2: 100, y2: 30, stroke: COLOURS.text, 'stroke-width': 5, 'stroke-linecap': 'round' }, s);
    svg('circle', { cx: 100, cy: 100, r: 8, fill: COLOURS.text }, s);
  }
  function setNeedle(bar) {
    const p = pt(100, 100, 66, 150 + clamp(bar, 0, 12) / 12 * 240);
    needle.setAttribute('x2', p[0].toFixed(1));
    needle.setAttribute('y2', p[1].toFixed(1));
  }

  // ---- hold to repeat (+ and - buttons) ----
  function holdRepeat(button, fn, everyMs) {
    let timer = null;
    const stop = () => { clearTimeout(timer); timer = null; };
    const run = (first) => { fn(); timer = setTimeout(() => run(false), first ? 450 : everyMs); };
    button.addEventListener('pointerdown', (e) => { if (e.button === 0) { e.preventDefault(); stop(); run(true); } });
    ['pointerup', 'pointerleave', 'pointercancel'].forEach((t) => button.addEventListener(t, stop));
    button.addEventListener('click', (e) => { if (e.detail === 0) fn(); });     // the keyboard
    button.addEventListener('contextmenu', (e) => e.preventDefault());
  }

  // ======================================================== pages and tabs ====
  const TAB_OF = { brew: 'brew', controls: 'controls', tuning: 'tuning', pid: 'tuning', advanced: 'tuning', profiles: 'profiles', editor: 'profiles' };
  const CFG_PAGES = ['tuning', 'pid', 'advanced'];
  function showPage(p, fromHistory) {
    if (!$('page-' + p)) p = 'brew';
    page = p;
    document.querySelectorAll('.page').forEach((s) => s.classList.toggle('hidden', s.id !== 'page-' + p));
    document.querySelectorAll('[data-tab]').forEach((b) => b.classList.toggle('on', b.dataset.tab === TAB_OF[p]));
    if (!fromHistory && location.hash !== '#' + p) history.pushState(null, '', '#' + p);
    window.scrollTo(0, 0);
    if (CFG_PAGES.includes(p) && !cfg.dirty) loadConfig();
    if (p === 'profiles') profilesOnShow();
    if (p === 'brew') drawChart();
  }

  // ---- the layout: the screen's (scaled to fit) in a wide landscape window, else the phone's ----
  let stageScale = 1, wideLayout = null;
  function fitLayout() {
    const { wide, scale } = layoutFor(window.innerWidth, window.innerHeight);
    stageScale = scale;
    document.body.classList.toggle('wide', wide);
    $('stage').style.setProperty('--s', String(stageScale));
    if (wide !== wideLayout) {
      wideLayout = wide;
      $('eGraph').setAttribute('viewBox', wide ? '0 0 974 214' : '0 0 560 230');   // the editor's graph fills its card
      if (page === 'editor' && edit) refreshEditor();
    }
    drawChart();
  }

  // ---- dark mode: kept by this browser (the head of index.html applies it before the page shows) ----
  function setDark(on) {
    document.documentElement.classList.toggle('dark', on);
    try { localStorage.setItem(DARK_KEY, on ? '1' : '0'); } catch (e) { /* not kept */ }
    const meta = document.querySelector('meta[name="theme-color"]');
    if (meta) meta.setAttribute('content', paint('card'));
    drawChart();
  }

  // ============================================================= Brew page ====
  let weightRing, tempRing, dispP = 0, dispW = 0, dispT = 0;
  let wasShot = false;

  function updateBrew(shotActive) {
    dispP += (d.pressure - dispP) * 0.35;
    dispT += (d.temp - dispT) * 0.25;
    dispW += (d.weight - dispW) * 0.35;
    setNeedle(dispP);
    setText($('pressVal'), d.pressure.toFixed(1));

    if (d.scaleOn && d.weightOn) {
      setText($('weightVal'), (Math.abs(d.weight) < 0.05 ? 0 : d.weight).toFixed(1) + ' g');      // (never "-0.0 g")
      const done = d.targetWeight > 0 && d.weight >= d.targetWeight - d.weightOffset;
      setRing(weightRing, dispW / Math.max(1, d.targetWeight), done ? 'green' : 'blue');
    } else {
      setText($('weightVal'), '--');
      setRing(weightRing, 0, 'blue');
    }
    setText($('weightSub'), d.weightOn ? 'target ' + Math.round(d.targetWeight) + ' g' : 'no weight stop');
    $('weighBtn').classList.toggle('off', d.brewOn);   // not while the brew switch is on (the machine ignores it)
    if (d.brewOn) $('weighOv').classList.add('hidden');
    document.querySelectorAll('[data-weigh]').forEach((b) => b.classList.toggle('green', b.dataset.weigh === d.weighWith));
    const wl = weightLabel(d);
    setText($('weightSrc'), wl.text);
    $('weightSrc').style.color = css(wl.colour);

    setText($('tempVal'), d.temp.toFixed(1) + '°C');
    setText($('tempSub'), 'target ' + d.setpoint + '°C');
    setRing(tempRing, dispT / 150, tempColour(d.temp, d.setpoint));
    setMarker(tempRing, d.setpoint / 150);

    setText($('timerVal'), timerText(d.seconds));
    $('timerVal').style.color = shotActive ? css('blue') : '';
    setText($('pumpVal'), d.pidOnly ? 'PID only' : 'Pump power ' + d.pumpPower);
    infoLines(d).forEach((t, i) => setText($('info' + i), t));

    setModeButtons($('btnBrew'), $('btnSteam'));
    setProfilesButton($('btnProfiles'));
  }

  function setModeButtons(brew, steam) {
    brew.className = 'btn' + (d.steaming ? '' : ' green');
    steam.className = 'btn' + (d.steaming ? ' red' : '');
  }
  // greyed out while steaming (choosing a profile saves the settings, and the machine
  // drops back to brew mode on every save)
  function setProfilesButton(b) { b.classList.toggle('off', d.steaming); }

  // ---- the live graph ----
  let graphSecs = GRAPH.start, series = null, lastSample = 0;
  function loadGraphSecs() {
    try { const v = parseInt(localStorage.getItem(GRAPH.key), 10); if (v) graphSecs = clamp(v, GRAPH.min, GRAPH.max); } catch (e) { /* not kept */ }
  }
  function resetSeries() {
    const n = graphSecs * 1000 / SAMPLE_MS;
    const empty = () => new Array(n).fill(null);
    series = { p: empty(), w: empty(), wt: empty(), t: empty(), tt: empty(), wmax: 60, centre: 93 };   // t and tt hold degrees
  }
  function push(arr, v) { arr.shift(); arr.push(v); }

  let weightLine = null;                       // this shot's (weightPoint)
  function sample(shotActive) {
    if (shotActive) {
      series.wmax = weightTop(d.targetWeight);
      push(series.p, d.pressure * 10);
      const wp = weightPoint(d, weightLine, Date.now());
      weightLine = wp.line;
      push(series.w, wp.g);
      push(series.wt, d.scaleOn ? d.targetWeight : null);
    }
    series.centre = d.setpoint;                                 // the lines are drawn around the set temperature
    push(series.t, d.temp);                                     // temperature always scrolls
    push(series.tt, d.setpoint);
    drawChart();
  }
  function clearShotLines() { ['p', 'w', 'wt'].forEach((k) => series[k].fill(null)); weightLine = null; }

  function drawChart() {
    const c = $('chart');
    if (!c || page !== 'brew' || !series) return;
    const dpr = (window.devicePixelRatio || 1) * stageScale, W = c.clientWidth, H = c.clientHeight;
    if (!W) return;
    if (c.width !== Math.round(W * dpr)) { c.width = Math.round(W * dpr); c.height = Math.round(H * dpr); }
    const g = c.getContext('2d');
    g.setTransform(dpr, 0, 0, dpr, 0, 0);
    g.clearRect(0, 0, W, H);
    g.strokeStyle = paint('track');
    g.lineWidth = 1;
    for (let i = 1; i <= 4; i++) { const y = Math.round(H * i / 5) + 0.5; g.beginPath(); g.moveTo(0, y); g.lineTo(W, y); g.stroke(); }
    for (let i = 1; i <= 6; i++) { const x = Math.round(W * i / 7) + 0.5; g.beginPath(); g.moveTo(x, 0); g.lineTo(x, H); g.stroke(); }
    const line = (arr, max, colour) => {
      const n = arr.length;
      g.strokeStyle = colour; g.lineWidth = 3; g.lineJoin = 'round'; g.beginPath();
      let pen = false;
      arr.forEach((v, i) => {
        if (v === null) { pen = false; return; }
        const x = i / (n - 1) * W, y = 3 + (H - 6) * (1 - clamp(v / max, 0, 1));
        if (pen) g.lineTo(x, y); else g.moveTo(x, y);
        pen = true;
      });
      g.stroke();
    };
    const temps = (arr) => arr.map((v) => (v === null ? null : tempToChart(v, series.centre)));
    line(temps(series.tt), 120, paint('temptarget'));
    line(temps(series.t), 120, paint('red'));
    line(series.wt, series.wmax, paint('ltgreen'));
    line(series.w, series.wmax, paint('green'));
    line(series.p, 120, paint('blue'));
  }

  // ---- flush mode: a full-screen card; the brew switch just runs the pump ----
  // After a tap it waits for the machine to say so before asking for the brew switch (Skorch, V2.3.15).
  let flushWanted = false, flushWaiting = false, flushTapAt = 0;
  function flushSet(on) {
    flushWanted = flushWaiting = on;
    flushTapAt = Date.now();
    command(on ? 'flushOn' : 'flushOff');
    flushShow();
  }
  function flushShow() {
    $('flushOv').classList.toggle('hidden', !flushWanted);
    if (!flushWanted) return;
    setText($('flushTitle'), flushWaiting ? 'GETTING READY...' : 'FLUSH MODE ON');
    $('flushWait').classList.toggle('hidden', !flushWaiting);
    $('flushGo').classList.toggle('hidden', flushWaiting);
    setText($('flushState'), flushWaiting ? '' : online && d && d.brewOn ? 'Flushing  ' + d.seconds + ' s' : 'Brew switch off');
  }
  function flushTick() {           // follows the machine (a restart ends flush mode and closes the card)
    if (flushWaiting) {
      if (online && d.flushMode) flushWaiting = false;
      else if (Date.now() - flushTapAt > 8000) { flushWanted = flushWaiting = false; showToast('Flush mode did not start. Try again.'); }
    } else if (online && Date.now() - flushTapAt > 2000) flushWanted = d.flushMode;
    flushShow();
  }

  function command(name) {
    return api.command(name).catch((e) => showToast('Not done: ' + e.message));
  }

  // ---- a shot in Maintenance (Skorch, V2.4.0): the water is about 30 C, so the pump waits for an answer ----
  let maintSentAt = 0;
  function maintTick() { $('maintOv').classList.toggle('hidden', !(online && d.maintAsk && Date.now() - maintSentAt > 1500)); }
  function maintAnswer(name, note) {
    maintSentAt = Date.now();
    maintTick();
    command(name);
    if (note) showToast(note);
  }

  // ---- the water tank (Skorch, V2.4.0, 2026-12-23) ----
  // No sensor: the machine counts the water since the last TANK REFILLED. With little left a shot waits for an
  // answer (V2.4.6): not empty yet, and when to ask again; it's empty, which teaches the count; or refilled already.
  let tankSentAt = 0, tankWasAsking = false;
  function tankText() {
    return d.tank.on ? 'About ' + d.tank.leftL.toFixed(1) + ' of ' + d.tank.sizeL.toFixed(1) + ' litres left, by the machine\'s count.'
      : d.tank.sizeL > 0 ? 'Not watched in PID only.' : 'Not watched: the size is 0.';
  }
  function tankTick() {
    if (d.tank.ask && !tankWasAsking) ['sizeOv', 'refillOv'].forEach((id) => $(id).classList.add('hidden'));   // a new question is never behind another card
    tankWasAsking = d.tank.ask;
    $('tankOv').classList.toggle('hidden', !(online && d.tank.ask && $('refillOv').classList.contains('hidden') && Date.now() - tankSentAt > 1500));
    setText($('tankWhy'), "By the machine's count the water is low" + (d.brewOn ? ', so the pump is waiting.' : '.') + ' Please look in the tank.');
    setText($('tankCancel'), d.brewOn ? 'CANCEL SHOT' : 'CLOSE');
    $('btnTank').classList.toggle('hidden', !d.tank.on);
    $('profRow').classList.toggle('one', !d.tank.on);
    setText($('refillNow'), tankText());
    setText($('sizeNow'), tankText());
    $('sizeTune').classList.toggle('hidden', !d.tank.on);
  }
  async function tankSend(action, more, done) {
    tankSentAt = Date.now();
    tankTick();
    try { await api.tank(action, more); if (done) showToast(done); }
    catch (e) { showToast('Not done: ' + e.message); }
  }
  // the full-screen question: after TANK REFILLED or I'VE REFILLED IT, or what to do next after IT'S EMPTY
  function refillOpen(empty) {
    setText($('refillTitle'), empty ? 'FILL THE TANK' : 'TANK REFILLED?');
    setText($('refillText'), empty ? 'Turn the brew switch off, and fill the tank to its MAX line. Then tell the machine, so that it counts from there.'
      : 'Only confirm if you have just filled the tank to its MAX line. The machine counts the water from there' + (d.tank.ask && d.brewOn ? ', and the shot starts.' : '.'));
    setText($('refillYes'), empty ? 'THE TANK IS FULL NOW' : 'YES, THE TANK IS FULL');
    setText($('refillNo'), empty ? 'LATER' : 'CANCEL');
    $('refillOv').classList.remove('hidden');
    tankTick();
  }
  function tankEmpty() {
    $('sizeOv').classList.add('hidden');
    refillOpen(true);
    tankSend('left', { part: 0 });
  }
  function sizeStep(dir) { $('sizeL').value = clamp(Math.round(((parseFloat($('sizeL').value) || 0) + dir * 0.1) * 10) / 10, 0, 20).toFixed(1); }
  function sizeOpen() {
    if (!online || !d) { showToast('No answer from the machine'); return; }
    $('sizeL').value = d.tank.sizeL.toFixed(1);
    $('sizeOv').classList.remove('hidden');
  }
  async function sizeSave() {
    const v = parseFloat($('sizeL').value);
    if (!(v >= 0 && v <= 20)) { showToast('The size must be from 0 to 20 litres'); return; }
    try {
      await api.saveConfig({ tankLitres: Math.round(v * 10) / 10 });
      showToast(v > 0 ? 'Saved: a tank of ' + v.toFixed(1) + ' litres' : 'Saved: the water is not watched');
      $('sizeOv').classList.add('hidden');
    } catch (e) { showToast('Not saved: ' + e.message); }
  }

  // a short note from the page itself (uses the alerts' message style)
  let toastTimer = null;
  function showToast(text) {
    let t = $('pageToast');
    if (!t) { t = el('div', 'alert-message hidden', document.body); t.id = 'pageToast'; }
    t.textContent = text;
    t.classList.remove('hidden');
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => t.classList.add('hidden'), 3000);
  }

  // ========================================================= Controls page ====
  const CTL = [
    { title: 'CURRENT BREW TEMP °C', key: 'brewTempC', colour: 'red', value: () => d.setpoint, range: () => limits.brewTempAdjust },
    { title: 'PRESSURE bar', key: 'extractionPressureBar', colour: 'blue', value: () => d.pressureSetpoint, range: () => limits.live.extractionPressureBar },
    { title: 'PRE-INFUSION sec', key: 'preinfusionS', colour: 'green', value: () => d.preinfS, range: () => limits.live.preinfusionS },
    { title: 'PRE-INF PRESSURE bar', key: 'preinfusionPressureBar', colour: 'teal', value: () => d.preinfBar, range: () => limits.live.preinfusionPressureBar },
    { title: 'BLOOM sec', key: 'bloomS', colour: 'green', value: () => d.bloomS, range: () => limits.live.bloomS },
    { title: 'CURRENT BREW WEIGHT g', key: 'targetWeightG', colour: 'blue', value: () => d.targetWeight, range: () => limits.settings.targetWeightG },
  ];
  let ctlTiles = [], profCard = null;

  function dialTile(parent, title, colour, onStep, everyMs) {
    const c = el('div', 'card tile', parent);
    el('div', 'ctitle', c, title);
    const ring = el('div', 'ring small-ring', c);
    const mid = el('div', 'ring-mid', ring);
    const val = el('div', 'big', mid, '--');
    const r = makeRing(ring, 10, false);
    r.colourName = colour;
    const b = el('div', 'btns2', c);
    const minus = el('button', 'btn pm', b, '−'); minus.type = 'button';
    const plus = el('button', 'btn pm blue', b, '+'); plus.type = 'button';
    holdRepeat(minus, () => onStep(-1), everyMs);
    holdRepeat(plus, () => onStep(1), everyMs);
    return { card: c, ring: r, val };
  }

  function buildControls() {
    const grid = $('ctlGrid');
    ctlTiles = CTL.map((t) => dialTile(grid, t.title, t.colour, (dir) => {
      api.adjust(t.key, dir).catch((e) => showToast('Not done: ' + e.message));
    }, 220));
    const m = el('div', 'card tile', grid);
    el('div', 'ctitle', m, 'MODE');
    el('div', 'mode-word', m, 'BREW').id = 'modeWord';
    el('div', 'sub center', m, 'machine mode');
    const mb = el('div', 'btns2', m);
    const b = el('button', 'btn green', mb, 'BREW'); b.type = 'button'; b.dataset.command = 'steamOff'; b.id = 'btnBrew2';
    const s = el('button', 'btn', mb, 'STEAM'); s.type = 'button'; s.dataset.command = 'steamOn'; s.id = 'btnSteam2';
    profCard = el('div', 'card tile hidden', grid);
    el('div', 'ctitle', profCard, 'PROFILE IN USE');
    el('div', 'dname', profCard, '').id = 'ctlProfName';
    el('div', 'sub small', profCard, 'It sets the greyed-out tiles. Brew temp still nudges it.').style.marginBottom = '10px';
    const pb = el('button', 'btn blue', profCard, 'PROFILES'); pb.type = 'button'; pb.dataset.go = 'profiles'; pb.id = 'btnProfiles2';
  }

  function updateControls() {
    const prof = !!d.profileName;
    CTL.forEach((t, i) => {
      const v = t.value(), r = t.range();
      setText(ctlTiles[i].val, trim(v));
      setRing(ctlTiles[i].ring, (v - r[0]) / (r[1] - r[0]), t.colour);
      if (i > 0) ctlTiles[i].card.classList.toggle('greyed', prof);   // a profile sets these
    });
    profCard.classList.toggle('hidden', !prof);
    setText($('ctlProfName'), d.profileName);
    setText($('modeWord'), d.steaming ? 'STEAM' : 'BREW');
    $('modeWord').style.color = css(d.steaming ? 'red' : 'green');
    setModeButtons($('btnBrew2'), $('btnSteam2'));
    setProfilesButton($('btnProfiles2'));
  }

  // =========================================== Settings, PID and Advanced ====
  // The saved settings these three pages edit (nine, plus the PID ONLY and TUNE PREDICT switches). Save writes them all at once.
  const FIELDS = {
    brewTempC:     { title: 'DEFAULT BREW TEMP °C', step: 1, dec: 0, colour: 'red' },
    steamTempC:    { title: 'DEFAULT STEAM TEMP °C', step: 1, dec: 0, colour: 'red' },
    targetWeightG: { title: 'DEFAULT BREW WEIGHT g', step: 1, dec: 0, colour: 'blue' },
    pidKp:         { title: 'PID Kp proportional', step: 1, dec: 0, colour: 'red' },
    pidKi:         { title: 'PID Ki integral', step: 0.1, dec: 1, colour: 'blue' },
    pidKd:         { title: 'PID Kd derivative', step: 1, dec: 0, colour: 'green' },
    tempOffsetC:   { title: 'TEMP OFFSET °C', step: 1, dec: 0, colour: 'teal' },
    weightOffsetG: { title: 'WEIGHT OFFSET g', step: 1, dec: 0, colour: 'amber' },
  };
  const cfg = { loaded: false, dirty: false, v: {}, saveStage: 0, saveStageAt: 0, saving: false };
  const fieldTiles = {};
  const saveCards = [];
  let graphTile = null, pidSwitch = null, learnSwitch = null, learnLine = null, calStatusEl = null, calInfoEl = null, relaySwitch = null, jumperSwitch = null;

  function fieldStep(key, dir) {
    if (!cfg.loaded) return;
    const f = FIELDS[key], r = limits.settings[key];
    cfg.v[key] = Math.round(clamp(cfg.v[key] + dir * f.step, r[0], r[1]) * 10) / 10;
    markDirty();
    refreshFields();
  }
  function markDirty() { cfg.dirty = true; cfg.saveStage = 0; setSave('SAVE', 'green'); refreshInfo(); }

  function refreshFields() {
    Object.keys(fieldTiles).forEach((k) => {
      const t = fieldTiles[k], r = limits.settings[k];
      if (!cfg.loaded) { setText(t.val, '--'); setRing(t.ring, 0, FIELDS[k].colour); return; }
      setText(t.val, cfg.v[k].toFixed(FIELDS[k].dec));
      setRing(t.ring, (cfg.v[k] - r[0]) / (r[1] - r[0]), FIELDS[k].colour);
    });
    if (pidSwitch) pidSwitch.checked = !!cfg.v.pidOnly;
    refreshLearn();
  }
  // learning (LOG SHOTS, machine V2.3.12): from the status, so it follows the machine
  function refreshLearn() {
    if (!learnSwitch || !d) return;
    learnSwitch.checked = !!d.learning;
    const locked = d.predictOn && !d.learnDone;
    setText(learnLine, !online ? '' : locked ? 'Learning: ' + d.learnShots + ' of ' + d.learnNeed + ' shots (stays on until ' + d.learnNeed + ')' :
      d.learning ? 'Learning: the prediction is updated after every shot' : '');
  }

  function saveCard(grid) {
    const c = el('div', 'card wide stack save-card', grid);
    el('div', 'ctitle', c, 'MACHINE CONFIG');
    const save = el('button', 'btn green big-btn', c, 'SAVE'); save.type = 'button';
    const revert = el('button', 'btn', c, 'REVERT'); revert.type = 'button';
    const state = el('div', 'sub small center', c, '');
    save.addEventListener('click', saveConfig);
    revert.addEventListener('click', () => { cfg.dirty = false; cfg.loaded = false; cfg.saveStage = 0; setSave('SAVE', 'green'); setSaveState(''); refreshFields(); loadConfig(); });
    saveCards.push({ save, state });
  }
  function setSave(text, colour) { saveCards.forEach((s) => { s.save.textContent = text; s.save.className = 'btn big-btn ' + colour; }); }
  function setSaveState(text) { saveCards.forEach((s) => setText(s.state, text)); }

  // A tile that opens another page (or a link): a title, a line saying what is there, one button.
  function navTile(grid, title, what, label, go, href) {
    const c = el('div', 'card tile nav-tile', grid);
    el('div', 'ctitle', c, title);
    el('div', 'sub center nav-what', c, what);
    const b = el(href ? 'a' : 'button', 'btn blue big-btn' + (href ? ' link-btn' : ''), c, label);
    if (href) b.href = href; else { b.type = 'button'; b.dataset.go = go; }
    return c;
  }
  function backTile(grid, install) {
    const c = el('div', 'card tile nav-tile' + (install ? ' two-btn' : ''), grid);
    el('div', 'ctitle', c, install ? 'NEW MACHINE / BACK' : 'BACK');
    if (install) { const a = el('a', 'btn blue big-btn link-btn', c, 'NEW INSTALL'); a.href = '/install.html'; }
    const b = el('button', 'btn big-btn', c, '‹  SETTINGS'); b.type = 'button'; b.dataset.go = 'tuning';
  }
  function spacer(grid) { el('div', 'tile spacer', grid); }     // an empty slot in the screen's layout
  function switchTile(grid, title, what, key) {
    const c = el('div', 'card tile', grid);
    el('div', 'ctitle', c, title);
    el('div', 'sub center', c, what).style.margin = '28px 0 10px';
    const lab = el('label', 'switch', c);
    const sw = el('input', '', lab); sw.type = 'checkbox';
    el('span', '', lab);
    sw.addEventListener('change', () => { if (!cfg.loaded) { sw.checked = !!cfg.v[key]; return; } cfg.v[key] = sw.checked; markDirty(); });
    return sw;
  }

  // a line of text with a small switch at its right
  function switchRow(card, text) {
    const r = el('label', 'pw-row', card);
    el('span', '', r, text);
    const lab = el('span', 'switch sm', r);
    const sw = el('input', '', lab); sw.type = 'checkbox';
    el('span', '', lab);
    return sw;
  }

  // The 3-way valve relay is fitted, or not: sent at once, not with SAVE. Without it the machine keeps
  // predicted weight off and refuses the OPV test.
  const NEEDS_RELAY = 'This needs the 3-way valve relay. If yours is fitted, switch it on in the 3-WAY VALVE tile';
  let relaySentAt = 0;
  async function setRelay() {
    const want = relaySwitch.checked;
    if (!d || d.brewOn) { relaySwitch.checked = !want; showToast('Not while the brew switch is on'); return; }
    relaySentAt = Date.now();
    if (!want && d.predictOn) showToast('Predicted weight is off too: it needs the relay');
    await command(want ? 'valveRelayOn' : 'valveRelayOff');
  }
  // Which way the relay's own jumper is, L or H (V2.4.8): sent at once too.
  async function setJumper() {
    const high = jumperSwitch.checked;
    if (!d || d.brewOn) { jumperSwitch.checked = !high; showToast('Not while the brew switch is on'); return; }
    relaySentAt = Date.now();
    await command(high ? 'valveRelayHigh' : 'valveRelayLow');
  }
  function refreshRelay() {
    if (!relaySwitch || !d) return;
    jumperSwitch.closest('.pw-row').classList.toggle('hidden', !d.valveRelay || d.relayHigh === null);
    if (Date.now() - relaySentAt <= 1500) return;
    relaySwitch.checked = d.valveRelay;
    jumperSwitch.checked = !!d.relayHigh;
  }

  // SETTINGS:  Brew temp - Steam temp - Brew weight    - Save
  //            PID >     - ADVANCED > - Wi-Fi + files  - Dark mode
  // PID:       Kp        - Ki         - Kd             - Save
  //            PID only  -            -                - BACK
  // ADVANCED:  Temp offset - Weight offset - Graph time - Save
  //            Valve, scale - OPV          - Predicted weight - NEW INSTALL, BACK
  function buildDefaults() {
    const tg = $('tunGrid'), pg = $('pidGrid'), ag = $('advGrid');
    ['brewTempC', 'steamTempC', 'targetWeightG'].forEach((k) => { fieldTiles[k] = dialTile(tg, FIELDS[k].title, FIELDS[k].colour, (dir) => fieldStep(k, dir), 120); });
    saveCard(tg);
    navTile(tg, 'PID', 'Kp, Ki, Kd and PID only mode', 'PID', 'pid');
    navTile(tg, 'ADVANCED', 'Offsets, valve, load cell, OPV, predicted weight and new install', 'ADVANCED', 'advanced');
    const wf = el('div', 'card tile nav-tile wifi-tile', tg);
    el('div', 'ctitle', wf, 'WI-FI AND FILES');
    el('div', 'sub center nav-what', wf, 'The machine\'s Wi-Fi, and the files on its SD card');
    const wb = el('div', 'btns2', wf);
    const w1 = el('a', 'btn blue link-btn', wb, 'WI-FI'); w1.href = '/config.html';
    const w2 = el('a', 'btn link-btn', wb, 'FILES'); w2.href = '/upload.html';
    // dark mode: this browser only (the machine and the touchscreen are not changed)
    const dk = el('div', 'card tile dark-tile', tg);
    el('div', 'ctitle', dk, 'DARK MODE');
    el('div', 'sub center dark-sub', dk, 'this browser only');
    const dl = el('label', 'switch', dk);
    const dsw = el('input', '', dl); dsw.type = 'checkbox'; dsw.id = 'darkSwitch';
    el('span', '', dl);
    dsw.checked = document.documentElement.classList.contains('dark');
    dsw.addEventListener('change', () => setDark(dsw.checked));

    ['pidKp', 'pidKi', 'pidKd'].forEach((k) => { fieldTiles[k] = dialTile(pg, FIELDS[k].title, FIELDS[k].colour, (dir) => fieldStep(k, dir), 120); });
    saveCard(pg);
    pidSwitch = switchTile(pg, 'PID ONLY', 'Heats the water only. The brew switch works the pump, as on a standard machine.', 'pidOnly');
    spacer(pg); spacer(pg);
    backTile(pg);

    ['tempOffsetC', 'weightOffsetG'].forEach((k) => { fieldTiles[k] = dialTile(ag, FIELDS[k].title, FIELDS[k].colour, (dir) => fieldStep(k, dir), 120); });
    graphTile = dialTile(ag, 'GRAPH TIME sec', 'teal', (dir) => {
      graphSecs = clamp(graphSecs + dir * GRAPH.step, GRAPH.min, GRAPH.max);
      try { localStorage.setItem(GRAPH.key, String(graphSecs)); } catch (e) { /* not kept */ }
      resetSeries();
      refreshGraphTile();
    }, 150);
    saveCard(ag);
    // the 3-way valve relay (Skorch, V2.4.0): fitted or not, sent at once. Then the load cell's calibration:
    // what is happening takes the place of the instructions for a few seconds.
    const cal = el('div', 'card tile stack cal-tile', ag);
    el('div', 'ctitle', cal, '3-WAY VALVE / LOAD CELL');
    relaySwitch = switchRow(cal, '3-way valve relay fitted');
    relaySwitch.addEventListener('change', setRelay);
    jumperSwitch = switchRow(cal, 'Its jumper is on H');
    jumperSwitch.addEventListener('change', setJumper);
    jumperSwitch.closest('.pw-row').classList.add('hidden');      // until the machine says a relay is fitted
    calInfoEl = el('div', 'info-line', cal, 'To calibrate: tap TARE with nothing on it. Put exactly 400 g on, wait 3 seconds, tap CALIBRATE.');
    calStatusEl = el('div', 'info-line hidden', cal, '');
    const cb = el('div', 'btns2', cal);
    const ct = el('button', 'btn blue', cb, 'TARE'); ct.type = 'button';
    ct.addEventListener('click', () => { command('tare'); calSay('Tared. Now put exactly 400 g on the scale.'); });
    const cg = el('button', 'btn green', cb, 'CALIBRATE'); cg.type = 'button';
    cg.addEventListener('click', calibrate);
    // the OPV test, and the water tank's size under it (Skorch, 2026-12-23)
    const ot = navTile(ag, 'OPV', 'Checks the pressure sensor against your OPV', 'TEST OPV', null, '/opv.html');
    ot.classList.add('opv-tile');
    const oa = ot.querySelector('a');
    oa.classList.remove('big-btn');
    oa.addEventListener('click', (e) => { if (d && !d.valveRelay) { e.preventDefault(); showToast(NEEDS_RELAY); } });
    const tb = el('button', 'btn', ot, 'CONFIGURE TANK SIZE'); tb.type = 'button';
    tb.addEventListener('click', sizeOpen);
    // predicted weight: learning (every shot logged; the first 5 keep it on), and its calibration. It is chosen on the Brew page.
    const bw = el('div', 'card tile pw-tile', ag);
    el('div', 'ctitle', bw, 'PREDICTED WEIGHT');
    el('div', 'sub small', bw, 'To use it, choose PREDICTED on the Brew page, under the weight.');
    learnSwitch = switchRow(bw, 'Learning (log every shot)');
    // learning is switched at once (not with SAVE); the first 5 shots keep it on
    learnSwitch.addEventListener('change', async () => {
      const want = learnSwitch.checked;
      if (!want && d.predictOn && !d.learnDone) { learnSwitch.checked = true; showToast('Learning stays on for the first ' + d.learnNeed + ' shots'); return; }
      try { await api.learn(want); showToast(want ? 'Learning on: every shot is logged' : 'Learning off'); }
      catch (e) { learnSwitch.checked = !want; showToast('Not changed: ' + e.message); }
    });
    learnLine = el('div', 'sub small center', bw, '');
    const bc = el('a', 'btn link-btn pw-cal', bw, 'CALIBRATE'); bc.href = '/calibrate.html';
    backTile(ag, true);
    refreshGraphTile();
    refreshFields();
  }
  function refreshGraphTile() {
    setText(graphTile.val, String(graphSecs));
    setRing(graphTile.ring, (graphSecs - GRAPH.min) / (GRAPH.max - GRAPH.min), 'teal');
  }

  async function loadConfig() {
    try {
      const c = await api.getConfig();
      if (cfg.dirty) return;                              // they started changing it meanwhile
      cfg.v = {};
      Object.keys(FIELDS).forEach((k) => { cfg.v[k] = typeof c[k] === 'number' ? c[k] : 0; });
      // a missing brew temperature or weight takes the machine's live value (never 0)
      if (typeof c.brewTempC !== 'number' && d) cfg.v.brewTempC = d.setpoint;
      if (typeof c.targetWeightG !== 'number' && d) cfg.v.targetWeightG = d.targetWeight;
      cfg.v.pidOnly = !!c.pidOnly;
      cfg.loaded = true;
      refreshFields();
    } catch (e) { /* the info line says so */ }
    refreshInfo();
  }

  async function saveConfig() {
    if (!cfg.loaded || cfg.saving) return;
    if (cfg.saveStage === 0) {                            // first tap: ask to confirm
      cfg.saveStage = 1;
      cfg.saveStageAt = Date.now();
      setSave('TAP AGAIN TO CONFIRM', 'red');
      setTimeout(() => { if (cfg.saveStage === 1 && Date.now() - cfg.saveStageAt >= 3000) { cfg.saveStage = 0; setSave('SAVE', 'green'); } }, 3050);
      return;
    }
    cfg.saveStage = 0;
    cfg.saving = true;
    setSave('SAVING...', 'amber');
    // only the settings these pages edit: the machine keeps everything else (the Wi-Fi details too)
    const body = { pidKp: cfg.v.pidKp, pidKi: cfg.v.pidKi, pidKd: cfg.v.pidKd, tempOffsetC: cfg.v.tempOffsetC,
                   steamTempC: cfg.v.steamTempC, weightOffsetG: cfg.v.weightOffsetG, pidOnly: !!cfg.v.pidOnly,
                   brewTempC: Math.round(cfg.v.brewTempC), targetWeightG: Math.round(cfg.v.targetWeightG) };
    try {
      await api.saveConfig(body);
      cfg.dirty = false;
      setSave('SAVED', 'green');
      setSaveState('Saved to machine');
      loadConfig();
    } catch (e) {
      setSave('FAILED', 'red');
      setSaveState('Could not save - try again (' + e.message + ')');
    }
    cfg.saving = false;
    refreshInfo();
    setTimeout(() => { if (!cfg.saving && cfg.saveStage === 0) { setSave('SAVE', 'green'); setSaveState(''); } }, 2500);
  }

  function refreshInfo() {
    let t;
    if (!cfg.loaded) t = 'Loading configuration from the machine...';
    else if (cfg.dirty) t = 'Unsaved changes - press SAVE to write them to the machine.';
    else t = versionLine(d);
    ['tunInfo', 'pidInfo', 'advInfo'].forEach((id) => setText($(id), t));
  }

  // ---- scale calibration (load cell): tare, put 400 g on, calibrate ----
  const CAL_WEIGHT_G = 400;
  let calTimer = null;
  function calSay(text, colour) {
    setText(calStatusEl, text);
    calStatusEl.style.color = colour ? css(colour) : '';
    calStatusEl.classList.remove('hidden');
    calInfoEl.classList.add('hidden');
    clearTimeout(calTimer);                                // the instructions come back after a while
    calTimer = setTimeout(() => { calStatusEl.classList.add('hidden'); calInfoEl.classList.remove('hidden'); }, 16000);
  }
  async function calibrate() {
    calSay('Calibrating... keep the scale still');
    try { await api.calibrate(CAL_WEIGHT_G); } catch (e) { calSay('Not calibrated: ' + e.message, 'red'); return; }
    const started = Date.now();
    const check = async () => {
      if (Date.now() - started > 15000) { calSay('Not calibrated: no answer from the machine. Try again.', 'red'); return; }
      try {
        const r = await api.calibration();
        if (r.state === 'done') { calSay('Done. The scale is calibrated and the result is saved.', 'green'); return; }
        if (r.state === 'failed') { calSay('Not calibrated: ' + r.message, 'red'); return; }
      } catch (e) { /* try again */ }
      setTimeout(check, 300);
    };
    setTimeout(check, 300);
  }

  // ========================================================== Profiles page ====
  const prof = { builtIn: [], order: [''], names: [], selected: '', sel: '', selSet: false, detail: null, busy: false, deleteArmed: false, deleteTimer: null };
  let edit = null, editIsNew = false, editOrigName = '', stepSel = -1;

  async function profilesOnShow() {
    prof.busy = false;
    disarmDelete();
    setText($('pMsg'), '');
    try {
      const l = await api.profiles();
      prof.names = l.profiles || [];
      prof.builtIn = l.builtIn || [];
      prof.order = profileOrder(prof.names, prof.builtIn);
      prof.selected = l.selected || '';
      if (!prof.selSet) { prof.selSet = true; prof.sel = prof.selected; }
      if (prof.sel && !prof.names.includes(prof.sel)) prof.sel = '';
    } catch (e) { setText($('pMsg'), 'Could not read the profiles: ' + e.message); }
    rebuildList();
    choose(prof.sel, false);
  }

  function rebuildList() {
    const box = $('plist');
    box.textContent = '';
    const row = (title, sub, name) => {
      const r = el('div', 'prow' + (name === prof.sel ? ' chosen' : ''), box);
      el('div', 'pname', r, title);
      if (sub) el('div', 'psub', r, sub);
      if (name === prof.selected) el('div', 'tag', r, 'IN USE');
      r.addEventListener('click', () => choose(name, true));
    };
    prof.order.forEach((n) => row(n || 'Classic', !n ? 'Controls page settings' : prof.builtIn.includes(n) ? '30 °C, for working on the machine' : '', n));
  }

  async function choose(name, scroll) {
    prof.sel = name;
    prof.detail = null;
    disarmDelete();
    document.querySelectorAll('#plist .prow').forEach((r, i) => r.classList.toggle('chosen', prof.order[i] === name));
    showDetail();
    if (scroll) $('pDetail').scrollIntoView({ behavior: 'smooth', block: 'start' });
    if (!name) return;
    try {
      const p = profileFromJson(await api.profile(name));
      if (prof.sel === name) { prof.detail = p; showDetail(); }
    } catch (e) { if (prof.sel === name) setText($('pInfo'), 'Could not read it: ' + e.message); }
  }

  function showDetail() {
    const classic = !prof.sel;
    const inUse = prof.sel === prof.selected;
    const use = $('pUse');
    use.textContent = inUse ? 'IN USE' : 'USE THIS';
    use.className = 'btn ' + (inUse ? 'off' : 'green');
    const fixed = classic || prof.builtIn.includes(prof.sel);              // built in: it can be copied, not changed
    $('pCopy').classList.toggle('hidden', classic);
    ['pEdit', 'pDelete'].forEach((id) => $(id).classList.toggle('hidden', fixed));
    $('pDelete').textContent = 'DELETE';
    const list = $('pSteps');
    list.textContent = '';
    if (classic) {
      setText($('pName'), 'Classic');
      setText($('pInfo'), 'The Controls page settings');
      el('li', '', list, 'Pre-infusion, bloom, pressure and brew weight from the Controls page, as before profiles.');
      $('pGraph').classList.add('hidden');
      return;
    }
    setText($('pName'), prof.sel);
    const ok = !!prof.detail;
    $('pEdit').classList.toggle('dimmed', !ok);
    $('pCopy').classList.toggle('dimmed', !ok);
    if (!ok) { setText($('pInfo'), 'Loading...'); $('pGraph').classList.add('hidden'); return; }
    setText($('pInfo'), profileSummary(prof.detail));
    prof.detail.steps.forEach((s, i) => el('li', '', list, 'Step ' + (i + 1) + '   ' + stepText(s)));   // numbered, never named
    $('pGraph').classList.remove('hidden');
    drawProfile($('pGraph'), prof.detail, -1);
  }

  function disarmDelete() {
    prof.deleteArmed = false;
    clearTimeout(prof.deleteTimer);
    if ($('pDelete')) $('pDelete').textContent = 'DELETE';
  }

  async function profileOp(fn, msgNode) {
    if (prof.busy) return false;
    prof.busy = true;
    setText(msgNode, '');
    try { await fn(); return true; } catch (e) { setText(msgNode, 'Not done: ' + e.message); return false; } finally { prof.busy = false; }
  }

  async function useThis() {
    if (await profileOp(() => api.selectProfile(prof.sel), $('pMsg'))) {
      prof.selected = prof.sel;
      showPage('brew');                                    // in use: straight back to Brew
    }
  }
  async function deleteProfile() {
    if (!prof.deleteArmed) {                               // tap twice
      prof.deleteArmed = true;
      $('pDelete').textContent = 'SURE?';
      prof.deleteTimer = setTimeout(disarmDelete, 3000);
      return;
    }
    disarmDelete();
    const name = prof.sel;
    if (await profileOp(() => api.deleteProfile(name), $('pMsg'))) {
      prof.sel = '';
      profilesOnShow();
    }
  }

  // ---- the profile graph: target pressure over time, the steps shaded ----
  function drawProfile(s, p, sel) {
    s.textContent = '';
    const vb = s.viewBox.baseVal, VW = vb.width || 560, VH = vb.height || 230, X = 30, Y = 10, W = VW - X - 10, H = VH - Y - 30;
    const shades = ['teal', 'blue', 'green', 'amber'];
    const total = p.steps.reduce((a, st) => a + st.seconds, 0);
    const hold = Math.max(4, Math.floor(total / 5));
    const span = Math.max(1, total + hold);
    const px = (t) => X + t * W / span, py = (b) => Y + H - b * H / 12;
    for (let b = 0; b <= 12; b += 3) {
      svg('line', { x1: X, y1: py(b), x2: X + W, y2: py(b), stroke: COLOURS.track, 'stroke-width': 1 }, s);
      svg('text', { x: X - 8, y: py(b) + 4, 'text-anchor': 'end', 'font-size': 12, fill: COLOURS.dim }, s).textContent = String(b);
    }
    let t = 0, prev = 0, d1 = '';
    p.steps.forEach((st, i) => {
      const x0 = px(t), x1 = px(t + st.seconds);
      svg('rect', { x: x0, y: Y, width: Math.max(1, x1 - x0), height: H, fill: COLOURS[st.pumpOff ? 'grey' : shades[i % 4]], opacity: i === sel ? 0.3 : 0.1 }, s);
      svg('text', { x: (x0 + x1) / 2, y: Y + H + 18, 'text-anchor': 'middle', 'font-size': 13, fill: i === sel ? COLOURS.blue : COLOURS.dim }, s).textContent = String(i + 1);
      const to = st.pumpOff ? 0 : st.pressureBar;
      d1 += (i ? ' L' : 'M') + x0.toFixed(1) + ' ' + py(prev).toFixed(1);
      if (!st.ramp) d1 += ' L' + (x0 + 1).toFixed(1) + ' ' + py(to).toFixed(1);
      d1 += ' L' + x1.toFixed(1) + ' ' + py(to).toFixed(1);
      prev = to;
      t += st.seconds;
    });
    if (d1) {
      svg('path', { d: d1, stroke: COLOURS.text, 'stroke-width': 3, fill: 'none', 'stroke-linejoin': 'round', 'stroke-linecap': 'round' }, s);
      svg('line', { x1: px(t), y1: py(prev), x2: px(span), y2: py(prev), stroke: COLOURS.text, 'stroke-width': 3, 'stroke-dasharray': '6 6' }, s);
      const ty = py(prev) - 18 < Y ? py(prev) + 16 : py(prev) - 8;
      svg('text', { x: px(t) + 4, y: ty, 'font-size': 12, fill: COLOURS.dim }, s).textContent =
        p.stopAtWeightG > 0 ? 'holds until ' + Math.round(p.stopAtWeightG) + ' g' : 'holds';
    }
    svg('text', { x: VW - 6, y: VH - 4, 'text-anchor': 'end', 'font-size': 13, fill: COLOURS.dim }, s).textContent = total + ' s';
  }

  // ================================================================ Editor ====
  function editorOpen(p, isNew) {
    edit = JSON.parse(JSON.stringify(p));
    editIsNew = isNew;
    editOrigName = isNew ? '' : p.name;
    stepSel = -1;
    $('eName').value = edit.name;
    setText($('eMsg'), '');
    showPage('editor');
    refreshEditor();
  }

  function refreshEditor() {
    setText($('eTemp'), String(Math.round(edit.temperatureC)));
    setText($('eStop'), edit.stopAtWeightG > 0 ? String(Math.round(edit.stopAtWeightG)) : 'off');
    $('eDump').className = 'btn' + (edit.rampDown ? '' : ' blue');
    $('eRamp').className = 'btn' + (edit.rampDown ? ' blue' : '');
    drawProfile($('eGraph'), edit, stepSel);
    const box = $('eCards');
    const keep = box.scrollLeft;
    box.textContent = '';
    edit.steps.forEach((s, i) => {
      const c = el('div', 'scard' + (i === stepSel ? ' sel' : ''), box);
      el('div', 'st', c, 'STEP ' + (i + 1));                 // steps are numbered, never named
      el('div', 'sb', c, s.pumpOff ? 'off' : trim(s.pressureBar) + ' bar');
      let until = '';
      if (s.untilPressureBar > 0) until = '\nuntil ' + trim(s.untilPressureBar) + ' bar';
      else if (s.untilWeightG > 0) until = '\nuntil ' + Math.round(s.untilWeightG) + ' g';
      el('div', 'ss', c, (s.pumpOff ? s.seconds + ' s' : s.seconds + ' s, ' + (s.ramp ? 'ramp' : 'jump')) + until);
      c.addEventListener('click', () => openStep(i));
    });
    if (edit.steps.length < limits.profile.maxSteps) {
      const a = el('div', 'scard add', box);
      el('div', 'plus', a, '+');
      el('div', 'small', a, 'Add step');
      a.addEventListener('click', addStep);
    }
    box.scrollLeft = keep;
  }

  function addStep() {                                     // a copy of the last one, then open it
    if (edit.steps.length >= limits.profile.maxSteps) return;
    const last = edit.steps[edit.steps.length - 1];
    const s = last ? Object.assign({}, last, { name: '', untilPressureBar: 0, untilWeightG: 0 }) : step('', 9, 10, false, 0, 0, false);
    s.seconds = 10;                                        // a new step always starts at 10 s
    edit.steps.push(s);
    openStep(edit.steps.length - 1);
    $('eCards').scrollLeft = $('eCards').scrollWidth;
  }

  function editValue(what, dir) {
    if (what === 'eTemp') { const r = limits.settings.brewTempC; edit.temperatureC = clamp(edit.temperatureC + dir, r[0], r[1]); }
    else if (what === 'eStop') { let v = edit.stopAtWeightG + dir; if (v < 1) v = 0; edit.stopAtWeightG = clamp(v, 0, limits.profile.maxWeightG); }   // below 1 g: no weight stop
    else if (stepSel >= 0) { stepChange(edit.steps[stepSel], what, dir); refreshStep(); }
    refreshEditor();
  }

  async function saveEdit() {
    edit.name = $('eName').value.trim();
    if (!edit.name) { setText($('eMsg'), 'Give the profile a name first'); return; }
    // a new profile, or a renamed one, must not take another profile's name (it would replace it)
    const renamed = editIsNew || edit.name.toLowerCase() !== editOrigName.toLowerCase();
    if (renamed && nameTaken(prof.names, edit.name)) { setText($('eMsg'), 'There is already a profile with that name. Change the name.'); return; }
    setText($('eMsg'), 'Saving...');
    $('eMsg').style.color = css('dim');
    const ok = await profileOp(() => api.saveProfile(profileToJson(edit)), $('eMsg'));
    $('eMsg').style.color = '';
    if (!ok) return;
    prof.sel = edit.name;                                  // saved: back to the list, on it
    showPage('profiles');
  }

  // ---- the step panel ----
  function openStep(i) {
    stepSel = i;
    refreshEditor();
    refreshStep();
    $('spOv').classList.remove('hidden');
  }
  function closeStep() {
    stepSel = -1;
    $('spOv').classList.add('hidden');
    refreshEditor();
  }
  function refreshStep() {
    const s = edit.steps[stepSel];
    if (!s) return;
    setText($('spTitle'), 'Step ' + (stepSel + 1) + ' of ' + edit.steps.length);
    $('spPressure').className = 'btn' + (s.pumpOff ? '' : ' blue');
    $('spPumpOff').className = 'btn' + (s.pumpOff ? ' blue' : '');
    $('spJump').className = 'btn' + (!s.pumpOff && !s.ramp ? ' blue' : '') + (s.pumpOff ? ' dimmed' : '');
    $('spRamp').className = 'btn' + (!s.pumpOff && s.ramp ? ' blue' : '') + (s.pumpOff ? ' dimmed' : '');
    setText($('spBar'), s.pumpOff ? '-' : trim(s.pressureBar));
    setText($('spSec'), String(s.seconds));
    setText($('spUBar'), s.untilPressureBar > 0 ? trim(s.untilPressureBar) + ' bar' : 'off');
    setText($('spUG'), s.untilWeightG > 0 ? Math.round(s.untilWeightG) + ' g' : 'off');
  }
  function stepSet(fn) {
    const s = edit.steps[stepSel];
    if (!s) return;
    fn(s);
    refreshStep();
    refreshEditor();
  }
  function moveStep(dir) {
    const j = stepSel + dir;
    if (j < 0 || j >= edit.steps.length) return;
    const t = edit.steps[j]; edit.steps[j] = edit.steps[stepSel]; edit.steps[stepSel] = t;
    stepSel = j;
    refreshStep();
    refreshEditor();
  }
  function deleteStep() {
    if (edit.steps.length <= 1) return;                    // a profile keeps at least one step
    edit.steps.splice(stepSel, 1);
    closeStep();
  }

  // ============================================ predicted weight tuning ====
  // After a learning shot (Skorch, 2026-12-21): no scale, so what was in the cup? Or, weighed by a
  // Bluetooth scale or the load cell, a report of what it weighed against the prediction.
  const tune = { key: '', busy: false, report: false, predictedG: 0 };
  function tuneCupG() { const v = parseFloat($('tuneCup').value); return isFinite(v) ? v : tune.predictedG; }
  function tuneShowDiff() {
    const diff = Math.round((tuneCupG() - tune.predictedG) * 10) / 10;
    setText($('tuneDiff'), Math.abs(diff) < 0.05 ? 'Spot on' : Math.abs(diff).toFixed(1) + ' g ' + (diff > 0 ? 'more' : 'less') + ' than predicted');
    $('tuneDiff').style.color = css(Math.abs(diff) < 0.05 ? 'green' : 'amber');
  }
  function learnNote() {
    if (!d.learning) return '';
    const first = d.predictOn && !d.learnDone ? 'Learning: ' + d.learnShots + ' of ' + d.learnNeed + ' shots. ' : 'Learning is on. ';
    return first + 'Pull at least ' + d.learnNeed + ' shots before relying on predicted weight. Up to about 5 g either way is normal. ' +
      'Check it with scales every few weeks: if it is way off, keep weighing your shots until it is back in line.';
  }
  function updateTune() {
    const ov = $('tuneOv');
    const asking = d.tuneAsk, reporting = d.report.pending && !asking;
    if ((!asking && !reporting) || d.brewOn) { ov.classList.add('hidden'); tune.key = ''; return; }
    const key = (asking ? 'a' : 'r') + (asking ? d.tuneTargetG : d.report.cupG);
    if (tune.key === key && !ov.classList.contains('hidden')) { setText($('tuneNote'), learnNote()); return; }
    tune.key = key;
    tune.report = reporting;
    tune.predictedG = asking ? d.tuneTargetG : d.report.predictedG;
    $('tuneRow').classList.toggle('hidden', reporting);
    $('tuneDiff').classList.toggle('hidden', reporting);
    $('tuneSkip').classList.toggle('hidden', reporting);
    setText($('tuneSave'), reporting ? 'OK' : 'SAVE');
    if (reporting) {
      const off = Math.round((d.report.cupG - d.report.predictedG) * 10) / 10;
      setText($('tuneTitle'), 'SHOT WEIGHED');
      setText($('tuneAim'), 'The ' + d.report.by + ' weighed ' + d.report.cupG.toFixed(1) + ' g in the cup. I predicted ' + d.report.predictedG.toFixed(1) +
        ' g (' + (Math.abs(off) < 0.05 ? 'spot on' : Math.abs(off).toFixed(1) + ' g ' + (off > 0 ? 'under' : 'over')) + ').');
    } else {
      setText($('tuneTitle'), 'PREDICTED WEIGHT');
      setText($('tuneAim'), 'I predicted ' + d.tuneTargetG.toFixed(1) + ' g. What was in the cup? Weigh what is in it (not the cup itself) and enter it.');
      $('tuneCup').value = d.tuneTargetG.toFixed(1);
      tuneShowDiff();
    }
    setText($('tuneNote'), learnNote());
    $('tuneDone').classList.toggle('hidden', !(d.learning && d.learnDone));
    ov.classList.remove('hidden');
  }
  function tuneStep(dir) { $('tuneCup').value = Math.max(0, tuneCupG() + dir * 0.5).toFixed(1); tuneShowDiff(); }
  async function tuneSend(skip) {
    if (tune.busy) return false;
    tune.busy = true;
    let ok = true;
    try {
      if (skip || tune.report) { await api.predictSkip(); if (skip) showToast('Skipped: nothing changed'); }
      else {
        const r = await api.predictCup(Math.round(tuneCupG() * 10) / 10);
        showToast(!r.done && r.shots < r.need ? 'Saved: ' + r.shots + ' of ' + r.need + ' shots' : 'Saved: the prediction is updated');
      }
      $('tuneOv').classList.add('hidden');
    } catch (e) { ok = false; showToast('Not saved: ' + e.message); }
    tune.busy = false;
    return ok;
  }
  // I'M HAPPY: the answer (if any) first, then learning off
  async function tuneStopLearning() {
    if (!(await tuneSend(false))) return;
    try { await api.learn(false); showToast('Learning off: predicted weight now stops your shots'); }
    catch (e) { showToast('Learning is still on: ' + e.message); }
  }

  // ============================================================== reading ====
  async function poll() {
    if (!document.hidden) {
      try {
        d = readStatus(await api.status());
        fails = 0;
        online = true;
        everOnline = true;
      } catch (e) {
        if (++fails >= OFFLINE_AFTER_FAILS) online = false;
      }
      tick();
    }
    setTimeout(poll, STATUS_MS);
  }

  function tick() {
    $('dot').style.background = css(online ? 'green' : everOnline ? 'red' : 'amber');
    setText($('connText'), online ? 'Online' : everOnline ? 'Offline' : 'Connecting...');
    const banner = $('connBanner');
    banner.className = 'banner amber' + (online || !everOnline ? ' hidden' : '');
    setText(banner, "Can't reach the coffee machine. Is it switched on?");
    if (!online || !d) return;

    // A shot runs while the machine says the brew switch is on; a new one starts only when
    // the switch goes from off to on. (It used to be guessed from the timer, so a second or
    // two without replies mid-shot wiped the graph.) Offline: nothing changes (returned above).
    const shotActive = d.brewOn;
    updateBrew(shotActive);
    updateTune();
    refreshLearn();
    refreshRelay();
    maintTick();
    tankTick();
    updateControls();
    if (shotActive && !wasShot) clearShotLines();          // brew switch on: empty pressure and weight lines
    wasShot = shotActive;
    if (Date.now() - lastSample >= SAMPLE_MS) { lastSample = Date.now(); sample(shotActive); }
    flushTick();
    if (CFG_PAGES.includes(page)) refreshInfo();
  }

  // ================================================================ start ====
  function start() {
    loadGraphSecs();
    resetSeries();
    buildGauge();
    weightRing = makeRing($('weightRing'), 9, false);
    tempRing = makeRing($('tempRing'), 9, true);
    buildControls();
    buildDefaults();

    // every [data-go] opens a page, every [data-command] sends a command, every [data-tab] is a tab
    document.body.addEventListener('click', (e) => {
      const go = e.target.closest('[data-go]');
      if (go && !go.classList.contains('off')) { showPage(go.dataset.go); return; }
      const cmd = e.target.closest('[data-command]');
      if (cmd) { command(cmd.dataset.command); return; }
      const tab = e.target.closest('[data-tab]');
      if (tab) showPage(tab.dataset.tab);
    });
    $('btnTare').addEventListener('click', () => {
      const brewing = !!(d && d.brewOn);                   // the machine ignores it then: it would look like a knocked cup
      if (brewing) showToast('Not during a shot. The scale zeroes itself before each one'); else command('tare');
      $('btnTare').textContent = brewing ? 'NOT NOW' : 'TARED';
      setTimeout(() => { $('btnTare').textContent = 'TARE'; }, 900);
    });
    $('btnFlush').addEventListener('click', () => flushSet(true));
    $('weighBtn').addEventListener('click', () => { if (d && !d.brewOn) $('weighOv').classList.remove('hidden'); });
    $('weighClose').addEventListener('click', () => $('weighOv').classList.add('hidden'));
    const WEIGH = { none: 'weighOff', loadCell: 'weighLoadCell', bluetooth: 'weighBluetooth', predict: 'weighPredict' };
    document.querySelectorAll('[data-weigh]').forEach((b) => b.addEventListener('click', () => {
      const what = b.dataset.weigh;
      if (what === 'predict' && !d.valveRelay) { showToast(NEEDS_RELAY); return; }
      $('weighOv').classList.add('hidden');
      if (what === d.weighWith) return;
      command(WEIGH[what]);
      if (what === 'predict' && !d.learnDone) $('predictOv').classList.remove('hidden');
    }));
    $('maintCancel').addEventListener('click', () => maintAnswer('maintenanceCancel', 'Shot cancelled. Turn the brew switch off'));
    $('maintGo').addEventListener('click', () => maintAnswer('maintenanceContinue'));
    // the water tank
    document.querySelectorAll('[data-remind]').forEach((b) => b.addEventListener('click', () => tankSend('continue', { shots: Number(b.dataset.remind) })));
    $('tankCancel').addEventListener('click', () => tankSend('cancel', undefined, d.brewOn ? 'Shot cancelled. Turn the brew switch off' : ''));
    $('tankEmpty').addEventListener('click', tankEmpty);
    $('sizeEmpty').addEventListener('click', tankEmpty);
    $('tankFull').addEventListener('click', () => refillOpen(false));
    $('btnTank').addEventListener('click', () => refillOpen(false));
    $('refillNo').addEventListener('click', () => $('refillOv').classList.add('hidden'));
    $('refillYes').addEventListener('click', () => { $('refillOv').classList.add('hidden'); tankSend('refilled', undefined, 'The tank is full: counting from here'); });
    $('sizeMinus').addEventListener('click', () => sizeStep(-1));
    $('sizePlus').addEventListener('click', () => sizeStep(1));
    $('sizeSave').addEventListener('click', sizeSave);
    $('sizeClose').addEventListener('click', () => $('sizeOv').classList.add('hidden'));
    $('flushStop').addEventListener('click', () => flushSet(false));
    $('tuneMinus').addEventListener('click', () => tuneStep(-1));
    $('tunePlus').addEventListener('click', () => tuneStep(1));
    $('tuneCup').addEventListener('input', tuneShowDiff);
    $('tuneSave').addEventListener('click', () => tuneSend(false));
    $('tuneSkip').addEventListener('click', () => tuneSend(true));
    $('tuneDone').addEventListener('click', tuneStopLearning);
    $('predictOk').addEventListener('click', () => $('predictOv').classList.add('hidden'));

    $('pNew').addEventListener('click', () => { const p = template(3); p.name = 'New profile'; editorOpen(p, true); });
    $('pTpl').addEventListener('click', () => $('tplOv').classList.remove('hidden'));
    document.querySelectorAll('[data-tpl]').forEach((b) => b.addEventListener('click', () => {
      $('tplOv').classList.add('hidden');
      const which = parseInt(b.dataset.tpl, 10);
      if (which >= 0) editorOpen(template(which), true);
    }));
    $('pUse').addEventListener('click', useThis);
    $('pEdit').addEventListener('click', () => { if (prof.detail) editorOpen(prof.detail, false); });
    $('pCopy').addEventListener('click', () => {
      if (!prof.detail) return;
      const p = JSON.parse(JSON.stringify(prof.detail));
      p.name = cleanName(prof.detail.name.slice(0, 35) + ' copy');
      editorOpen(p, true);
    });
    $('pDelete').addEventListener('click', deleteProfile);

    $('eName').maxLength = limits.profile.nameMaxLength;
    $('eName').addEventListener('input', () => { const c = cleanName($('eName').value); if (c !== $('eName').value) $('eName').value = c; });
    $('eDump').addEventListener('click', () => { edit.rampDown = false; refreshEditor(); });
    $('eRamp').addEventListener('click', () => { edit.rampDown = true; refreshEditor(); });
    $('eSave').addEventListener('click', saveEdit);
    document.querySelectorAll('[data-rep]').forEach((b) => holdRepeat(b, () => editValue(b.dataset.rep, parseInt(b.dataset.d, 10)), 120));
    $('spPressure').addEventListener('click', () => stepSet((s) => { s.pumpOff = false; }));
    $('spPumpOff').addEventListener('click', () => stepSet((s) => { s.pumpOff = true; }));
    $('spJump').addEventListener('click', () => stepSet((s) => { s.ramp = false; }));
    $('spRamp').addEventListener('click', () => stepSet((s) => { s.ramp = true; }));
    $('spLeft').addEventListener('click', () => moveStep(-1));
    $('spRight').addEventListener('click', () => moveStep(1));
    $('spDelete').addEventListener('click', deleteStep);
    $('spDone').addEventListener('click', closeStep);
    $('spOv').addEventListener('click', (e) => { if (e.target === $('spOv')) closeStep(); });
    $('tplOv').addEventListener('click', (e) => { if (e.target === $('tplOv')) $('tplOv').classList.add('hidden'); });

    window.addEventListener('popstate', () => showPage(location.hash.slice(1) || 'brew', true));
    window.addEventListener('resize', fitLayout);
    fitLayout();
    api.limits().then((j) => { applyLimits(j); $('eName').maxLength = limits.profile.nameMaxLength; }).catch(() => { /* built-in values */ });
    const first = location.hash.slice(1);
    history.replaceState(null, '', '#' + (first && first !== 'editor' ? first : 'brew'));
    showPage(first && first !== 'editor' ? first : 'brew', true);
    poll();
  }

  return { logic, start };
})();

if (typeof document !== 'undefined' && document.getElementById && document.getElementById('page-brew')) {
  window.addEventListener('load', () => discreet.start());
}
