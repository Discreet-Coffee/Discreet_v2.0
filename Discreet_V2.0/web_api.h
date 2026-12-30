// The web interface for the web page and the touchscreen. Changes are POSTs with a JSON body.
//
// GET  /api/status          everything the screens show. "steam": off, heating, ready, steaming, finished, timedOut. "loadCellNoiseG": about 0.05
//                           on a good load cell
// POST /api/adjust          {"parameter":"preinfusionS","delta":1}
// POST /api/command         {"command":"tare"} (all of them: control.cpp)
// POST /api/wifi            {"ssid":"MyNet","password":"..."}  saved, then tried at once
// GET, POST /api/config     the saved settings; any or all of them can be saved
// POST /api/predict         {"cupG":41.0} or {"skip":true}  what was in the cup
// POST /api/tank            {"action":"continue","shots":3} | {"action":"left","part":0} | {"action":"refilled"} | {"action":"cancel"}
// POST /api/calibrate       {"knownWeightG":100}; GET /api/calibration says how it is going
// GET  /api/limits          the default, lowest and highest of every setting
// GET  /api/profiles        {"selected":..,"profiles":[..],"builtIn":[..]} ("" = Classic, not listed)
// GET, POST, DELETE /api/profile?name=   one profile (profile.h)
// POST /api/profiles/select {"name":".."}  Saving, deleting and choosing answer 409 during a shot
// GET  /api/alerts          {"lastId":43,"active":[errors now],"events":[the last few, oldest first]}, kind error, headsUp or goodNews
#pragma once

#include <WebServer.h>

namespace web_api {

void registerRoutes(WebServer& server);

// Why the machine last restarted (set once at start-up): shown as "lastRestart" in the status.
void setLastRestart(const char* why);

// The texts behind the routes, public so they can be tested.
String statusJson();
String calibrationJson();
String limitsJson();
String alertsJson();

}  // namespace web_api
