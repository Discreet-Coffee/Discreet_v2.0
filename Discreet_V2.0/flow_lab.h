// Calibrating predicted weight (predict.h), and the shot log. Used by calibrate.html and the touchscreen.
//
// 1. PUMP TEST: grams per second at each pump power. No portafilter, a 1 litre jug on the scale. One brew-switch-on runs the whole list:
//    zero the scale, then for each power pump, wait for the drips, weigh. The pump is cut above 10 bar, and the test stops if the scale
//    stops answering or the jug passes 900 g. Switching off part way drops the power running; on again carries on from it.
// 2. LEARNING (LOG SHOTS): every shot is written to /shotlog_N.csv, and the water that never reached the cup is averaged over the newest
//    shots. Only real shots teach: not under 5 s, not ended by an error, not under 5 g on a scale. On until 5 shots have a cup weight.
// 3. The numbers are kept in /predict.json, so an update keeps them. BUILT-IN deletes it.
//
// GET  /api/flowtest   everything the page shows
// POST /api/flowtest   {"action":"arm"} or {"action":"arm","powers":[100,120],"seconds":10} | {"action":"stop"} | {"action":"clear"}
//                      | {"action":"log","on":true} | {"action":"cup","shot":2,"grams":36.2} (0 = leave it out)
//                      | {"action":"saveFlow"} | {"action":"builtIn"}
#pragma once

#include <WebServer.h>
#include <stdint.h>

namespace flow_lab {

void begin(WebServer& server);    // loads /predict.json, adds the routes, offers the pump test to the shot module
void update(uint32_t nowMs);      // every pass of the main loop, after shot::update() (the shot log)
void noteCupG(float grams);       // the answer to the cup-weight question: kept with the last logged shot

// Learning: the logged shots that teach so far, and the report after a
// logged shot weighed by a Bluetooth scale or the load cell ("cup X g, predicted Y g").
uint8_t     learnShots();
bool        reportPending();
float       reportCupG();
float       reportPredictedG();
const char* reportBy();          // "Bluetooth scale" or "load cell"
void        clearReport();

}  // namespace flow_lab
