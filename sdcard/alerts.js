// ============================================================================
// alerts.js  -  shows the machine's errors, heads-ups and good news on this page.
//
// Reads GET /api/alerts once a second (not while the page is hidden):
//   - an error pops up in the middle with an OK button. After OK, a red strip
//     stays at the top of the page while the error is still active
//   - a heads-up or good news shows at the top for 3 seconds, then goes
//   - error E10 (problem with the scale) also has CONTINUE WITH SHOT, which starts
//     the pump without the weight stop, and closes by itself once E10 is over
//
// OK only dismisses it on this browser (remembered across reloads). Events are
// numbered by the machine from 1 at every power-on; if the newest number goes
// down, the machine has restarted and everything starts afresh.
// When the page is first opened, heads-ups and good news older than 10 seconds
// are not shown (they are old news), but every active error is.
//
// Needs api.js. Builds its own elements, so a page only has to include it (a page
// with an element id="alertStrip" gets the red strip there instead of at the top).
// ============================================================================
const alertsView = (() => {
  const POLL_MS = 1000;
  const MESSAGE_MS = 3000;
  const FRESH_S = 10;
  const MAX_REMEMBERED = 30;
  const STORE_KEY = 'discreetAlerts';

  let memory = { seen: 0, dismissed: [] };   // last event id handled, error ids dismissed with OK
  let firstPoll = true;
  const popups = [];                          // errors waiting for OK, first one is showing
  const messages = [];                        // heads-ups and good news, first one is showing
  let messageTimer = null;
  let strip, popup, message;

  // ---- memory (per browser; the page works without it) ----
  function load() {
    try {
      const saved = JSON.parse(localStorage.getItem(STORE_KEY));
      if (saved && typeof saved.seen === 'number' && Array.isArray(saved.dismissed)) memory = saved;
    } catch (e) { /* private window or storage blocked: start fresh */ }
  }
  function save() {
    memory.dismissed = memory.dismissed.slice(-MAX_REMEMBERED);
    try { localStorage.setItem(STORE_KEY, JSON.stringify(memory)); } catch (e) { /* not kept */ }
  }

  // ---- building the elements ----
  function make(tag, className, parent) {
    const node = document.createElement(tag);
    node.className = className;
    parent.appendChild(node);
    return node;
  }

  function build() {
    strip = document.getElementById('alertStrip');
    if (!strip) {
      strip = make('div', 'alert-strip hidden', document.body);
      document.body.prepend(strip);              // first on the page, so it sticks to the top
    }
    popup = make('div', 'alert-popup-backdrop hidden', document.body);
    const box = make('div', 'alert-popup', popup);
    box.setAttribute('role', 'alertdialog');
    make('div', 'alert-popup-code', box);
    make('div', 'alert-popup-title', box);
    make('div', 'alert-popup-advice', box);
    make('div', 'alert-popup-note', box);
    const ok = make('button', 'alert-popup-ok', box);
    ok.type = 'button';
    ok.textContent = 'OK';
    ok.addEventListener('click', dismissPopup);
    const go = make('button', 'alert-popup-continue hidden', box);
    go.type = 'button';
    go.textContent = 'CONTINUE WITH SHOT';
    go.addEventListener('click', continueShot);
    message = make('div', 'alert-message hidden', document.body);
    message.setAttribute('role', 'status');
  }

  // ---- errors: pop-up with OK ----
  function showNextPopup() {
    if (!popups.length) { popup.classList.add('hidden'); return; }
    const a = popups[0];
    popup.querySelector('.alert-popup-code').textContent = 'Error ' + a.code;
    popup.querySelector('.alert-popup-title').textContent = a.title;
    popup.querySelector('.alert-popup-advice').textContent = a.advice;
    popup.querySelector('.alert-popup-note').textContent = a.latched ? 'Locked until the machine is switched off and on.' : '';
    popup.classList.remove('hidden');
    popup.querySelector('.alert-popup-continue').classList.toggle('hidden', a.code !== 'E10');
    popup.querySelector('.alert-popup-ok').focus();
  }

  function queuePopup(a) {
    if (memory.dismissed.includes(a.id) || popups.some((p) => p.id === a.id)) return;
    popups.push(a);
    if (popups.length === 1) showNextPopup();
  }

  function dismissPopup() {
    const a = popups.shift();
    if (a) { memory.dismissed.push(a.id); save(); }
    showNextPopup();
  }

  // E10: start the pump without the scale (no weight stop for this shot)
  function continueShot() {
    api.command('continueShot').catch(() => { /* the machine says so if it did not happen */ });
    dismissPopup();
  }

  // ---- heads-ups and good news: 3 seconds at the top ----
  function showNextMessage() {
    messageTimer = null;
    if (!messages.length) { message.classList.add('hidden'); return; }
    const e = messages.shift();
    message.className = 'alert-message ' + (e.kind === 'headsUp' ? 'heads-up' : 'good-news');
    message.textContent = e.kind === 'headsUp' ? e.code + '  ' + e.title + '. ' + e.advice : e.title;
    messageTimer = setTimeout(showNextMessage, MESSAGE_MS);
  }

  function queueMessage(e) {
    messages.push(e);
    if (!messageTimer) showNextMessage();
  }

  // ---- red strip while errors are active ----
  function showStrip(active) {
    strip.classList.toggle('hidden', active.length === 0);
    strip.textContent = active.map((a) => a.code + ' ' + a.title).join('   •   ');
  }

  // ---- reading the machine ----
  function handle(d) {
    if (d.lastId < memory.seen) memory = { seen: 0, dismissed: [] };   // the machine restarted
    for (const a of d.active) queuePopup(a);                         // first: these also say if it is locked
    for (const e of d.events) {
      if (e.id <= memory.seen) continue;
      if (e.kind === 'error') {
        // an error that has already cleared (for example E1 ended by the brew switch) still pops up once
        if (!firstPoll || e.agoS <= FRESH_S) queuePopup({ id: e.id, code: e.code, title: e.title, advice: e.advice, latched: false });
      } else if (!firstPoll || e.agoS <= FRESH_S) {
        queueMessage(e);
      }
    }
    // E10 closes by itself once it is over (brew switch off, or continued on the screen)
    for (let i = popups.length - 1; i >= 0; i--) {
      if (popups[i].code === 'E10' && !d.active.some((a) => a.id === popups[i].id)) {
        popups.splice(i, 1);
        if (i === 0) showNextPopup();
      }
    }
    showStrip(d.active);
    memory.seen = d.lastId;
    save();
    firstPoll = false;
  }

  async function poll() {
    if (!document.hidden) {
      try { handle(await api.alerts()); } catch (error) { /* machine not reachable: the page says so */ }
    }
    setTimeout(poll, POLL_MS);
  }

  function start() {
    load();
    build();
    poll();
  }

  return { start, handle };
})();

window.addEventListener('load', () => alertsView.start());
