// ============================================================================
//  web_api.h  -  the machine's web interface under /api/...
//
//  The standard interface for the web page and the touchscreen (the version 1
//  addresses were removed on 2026-12-02). Changes are POST requests with a JSON body.
//
//    GET  /api/status        everything the screen shows (also "firmware", the version from config.h, "built", and "memory", the free heap and spare stack)
//                            "steam" (V2.4.2): state off, heating, ready, steaming, finished or timedOut (steam_watch.h); pumpHeld: the
//                            brew switch is on, but the pump stays off while steam is on; boilerBar (V2.4.4: always, but not in PID only): the pressure in the boiler now
//                            "weightG" is smoothed for showing, and "loadCellNoiseG" is how much one reading differs from the next
//                            by itself: about 0.05 on a good load cell, so a way to check its wiring (V2.4.8, shown_weight.h)
//    POST /api/adjust        {"parameter":"preinfusionS","delta":1}
//    POST /api/command       {"command":"tare"}   (steamOn, steamOff, tare, continueShot, flushOn, flushOff,
//                                                 wifiUseHome, wifiStayOwn,
//                                                 weightOn, weightOff, valveRelayOn, valveRelayOff,
//                                                 valveRelayHigh, valveRelayLow (its jumper on H or L, V2.4.8),
//                                                 maintenanceContinue, maintenanceCancel)
//    POST /api/wifi          {"ssid":"MyNet","password":"..."}  new Wi-Fi details: saved, then tried at once (V2.2.1)
//    GET  /api/config        the saved settings
//    POST /api/config        save settings (any or all of them)
//    POST /api/predict       {"cupG":41.0} or {"skip":true}  after a learning shot: what was in the cup
//                            (/api/status predictAsk.pending; skip also closes a scale report). The numbers are refitted
//    POST /api/tank          {"action":"continue","shots":3} (not empty yet), {"action":"left","part":0} (it's empty),
//                            {"action":"refilled"} or {"action":"cancel"}: the water tank (tank.h). /api/status has "tank":
//                            {"on":true,"leftL":1.24,"low":false,"ask":false,"remindIn":0}
//    POST /api/calibrate     {"knownWeightG":100}  start load cell calibration
//    GET  /api/calibration   how that is going
//    GET  /api/limits        the default, minimum and maximum of every setting (from settings_table.h)
//    GET  /api/profiles      {"selected":"Turbo Shot","profiles":["Maintenance","Spring Lever",...],
//                             "builtIn":["Maintenance"]} ("" = Classic, which is not listed)
//    GET  /api/profile?name= one profile (layout in profile.h)
//    POST /api/profile       save a profile (the JSON; its "name" is its file name)
//    DELETE /api/profile?name=  delete one (Classic is selected if it was in use)
//    POST /api/profiles/select {"name":"Bloom 10 to 7"}  ("" = Classic). The last four
//                            answer 409 while a shot is running.
//    GET  /api/alerts        errors active now, and the last few events, for pop-ups:
//                            {"lastId":43,
//                             "active":[{"id":43,"kind":"error","number":3,"code":"E3","title":..,
//                                        "advice":..,"forS":120,"latched":false}],
//                             "events":[{"id":43,"kind":"headsUp","number":1,"code":"H1",
//                                        "title":..,"advice":..,"agoS":5}, ...]}
//                            kind is error, headsUp or goodNews. Events are oldest first.
//                            Ids count up from 1 at each power-on (see faults.h). An active
//                            error's id is the event that raised it, so a display can
//                            remember which ones it has already shown.
//
//  The file routes are in web_files.cpp.
//  Names in the JSON are the standard ones (camelCase), see settings_table.h.
// ============================================================================
#pragma once

#include <WebServer.h>

namespace web_api {

void registerRoutes(WebServer& server);

// Why the machine last restarted (2026-12-21, set once at start-up): shown as "lastRestart" in the status.
void setLastRestart(const char* why);

// The texts behind the routes, public so they can be tested.
String statusJson();
String calibrationJson();
String limitsJson();
String alertsJson();

}  // namespace web_api
