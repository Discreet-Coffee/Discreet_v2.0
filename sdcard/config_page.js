// ============================================================================
// config_page.js  -  the Wi-Fi page (config.html). It sends the machine your
// Wi-Fi's name and password (POST /api/wifi) and follows the try in /api/status.
// On its own network the machine stays reachable meanwhile, and 15 s after it has
// joined. On your Wi-Fi it leaves at once, so then this page loses it: that is
// normal, and the page says what to do next.
// ============================================================================
(() => {
  const $ = (id) => document.getElementById(id);
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const TRY_S = 26, GONE_S = 9;         // the machine gives up after 20 s; no answer for this long means it has left
  let busy = false;

  const show = (id, on) => $(id).classList.toggle('hidden', !on);
  function say(text, kind, open) {
    $('result').textContent = text;
    $('result').className = 'result' + (kind ? ' ' + kind : '') + (text ? '' : ' hidden');
    show('open', !!open);
  }

  function showNow(w) {
    if (w.tryState === 'joined' && w.homeName) $('now').textContent = 'On ' + w.homeName + '.';    // (its own network closes 15 s later)
    else if (w.mode === 'own') $('now').textContent = 'On its own Wi-Fi, ' + w.ownName + (w.homeName && w.tryState !== 'trying' ? '. It can\'t reach ' + w.homeName + '.' : '.');
    else if (w.homeName) $('now').textContent = 'On ' + w.homeName + '.';
  }

  // the machine's status, or null if it does not answer within 3 s
  async function wifiNow() {
    try { return (await Promise.race([api.status(), sleep(3000).then(() => { throw new Error('no answer'); })])).wifi || null; } catch (e) { return null; }
  }

  async function follow(id) {
    let quiet = 0;
    for (let s = 0; s < TRY_S; s++) {
      await sleep(1000);
      const w = await wifiNow();
      if (!w) { if (++quiet >= GONE_S / 3) return 'gone'; continue; }
      quiet = 0;
      if (w.tryId !== id) continue;
      if (w.tryState === 'joined' || w.tryState === 'failed') { showNow(w); return w.tryState; }
    }
    return 'gone';
  }

  async function join() {
    if (busy) return;
    const name = $('ssid').value.trim(), password = $('password').value;
    if (!name) { say('Type your Wi-Fi\'s name first.', 'bad'); return; }
    if (password && password.length < 8) { say('A Wi-Fi password has at least 8 characters. Check it, or leave it empty if there isn\'t one.', 'bad'); return; }
    busy = true;
    $('join').disabled = true;
    say('Joining ' + name + '... This takes up to 20 seconds.', 'wait');
    let how = 'gone';
    try {
      how = await follow((await api.wifi(name, password)).tryId);
      if (how === 'joined') say('Joined ' + name + '. Put this phone or computer on ' + name + ' too, then open discreet.local.', 'ok', true);
      else if (how === 'failed') say('It could not join ' + name + '. Check the name and the password, capitals included, and that it is a 2.4 GHz network. Then try again.', 'bad');
      else say('The machine has left this network to try ' + name + '. Put this phone or computer on ' + name + ', wait half a minute, then open discreet.local. Not there? ' +
        'Join Discreet Coffee (password discreetcoffee), open http://192.168.4.1 and try again.', 'wait', true);
    } catch (e) {
      say(e.status ? 'Not sent: ' + e.message : 'No answer from the machine. Is this phone or computer on the same Wi-Fi as it?', 'bad');
    }
    busy = false;
    $('join').disabled = false;
  }

  $('form').addEventListener('submit', (e) => { e.preventDefault(); join(); });
  $('show').addEventListener('click', () => {
    const hidden = $('password').type === 'password';
    $('password').type = hidden ? 'text' : 'password';
    $('show').textContent = hidden ? 'HIDE' : 'SHOW';
  });
  wifiNow().then((w) => { if (w) showNow(w); else $('now').textContent = 'No answer from the machine.'; });
})();
