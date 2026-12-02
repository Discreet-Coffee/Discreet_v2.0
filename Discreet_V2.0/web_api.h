// ============================================================================
//  web_api.h  -  the machine's web interface under /api/...
//
//  The standard interface for the web page (and, once it is updated, the
//  touchscreen). Changes are made with POST requests whose body is JSON.
//
//    GET  /api/status        everything the screen shows
//    POST /api/adjust        {"parameter":"preinfusionS","delta":1}
//    POST /api/command       {"command":"tare"}   (steamOn, steamOff, pumpPause, pumpResume, tare)
//    GET  /api/config        the saved settings
//    POST /api/config        save settings (any or all of them)
//    POST /api/calibrate     {"knownWeightG":100}  start load cell calibration
//    GET  /api/calibration   how that is going
//    GET  /api/limits        the default, minimum and maximum of every setting (from settings_table.h)
//
//  The file and theme routes are in web_files.cpp.
//  Names in the JSON are the standard ones (camelCase), see settings_table.h.
// ============================================================================
#pragma once

#include <WebServer.h>

namespace web_api {

void registerRoutes(WebServer& server);

// The texts behind the routes, public so they can be tested.
String statusJson();
String calibrationJson();
String limitsJson();

}  // namespace web_api
