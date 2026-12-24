// ============================================================================
// api.js  -  talks to the machine. Every call returns the answer as data, or
// throws an Error (with .status) if the machine says no.
// ============================================================================
const api = (() => {
  async function request(method, path, body) {
    const options = { method, headers: {} };
    if (body !== undefined) {
      options.headers['Content-Type'] = 'application/json';
      options.body = JSON.stringify(body);
    }
    const response = await fetch(path, options);
    const text = await response.text();
    let data = null;
    try { data = text ? JSON.parse(text) : null; } catch (e) { data = { raw: text }; }
    if (!response.ok) {
      const message = (data && (data.error || data.result || data.raw)) || response.statusText || 'Request failed';
      const error = new Error(message);
      error.status = response.status;
      error.data = data;
      throw error;
    }
    return data;
  }

  return {
    status: () => request('GET', '/api/status'),
    adjust: (parameter, delta) => request('POST', '/api/adjust', { parameter, delta }),
    command: (command) => request('POST', '/api/command', { command }),
    getConfig: () => request('GET', '/api/config'),
    saveConfig: (config) => request('POST', '/api/config', config),
    limits: () => request('GET', '/api/limits'),
    tank: (action, part) => request('POST', '/api/tank', part === undefined ? { action } : { action, part }),   // the water tank (V2.4.0)
    predictCup: (cupG) => request('POST', '/api/predict', { cupG }),
    predictSkip: () => request('POST', '/api/predict', { skip: true }),
    wifi: (ssid, password) => request('POST', '/api/wifi', { ssid, password }),            // your Wi-Fi, tried at once (follow it in /api/status "wifi")
    learn: (on) => request('POST', '/api/flowtest', { action: 'log', on: !!on }),   // learning on or off (V2.3.12)
    calibrate: (knownWeightG) => request('POST', '/api/calibrate', { knownWeightG }),
    calibration: () => request('GET', '/api/calibration'),
    installTest: (from) => request('GET', '/api/installtest?from=' + from),              // the new install test (V2.4.0)
    installTestDo: (action) => request('POST', '/api/installtest', { action }),
    alerts: () => request('GET', '/api/alerts'),
    files: () => request('GET', '/api/files'),
    deleteFile: (name) => request('DELETE', '/api/files?name=' + encodeURIComponent(name)),
    profiles: () => request('GET', '/api/profiles'),
    profile: (name) => request('GET', '/api/profile?name=' + encodeURIComponent(name)),
    saveProfile: (profile) => request('POST', '/api/profile', profile),
    deleteProfile: (name) => request('DELETE', '/api/profile?name=' + encodeURIComponent(name)),
    selectProfile: (name) => request('POST', '/api/profiles/select', { name }),
  };
})();
