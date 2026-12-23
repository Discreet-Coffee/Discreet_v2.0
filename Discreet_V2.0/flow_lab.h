// ============================================================================
//  flow_lab.h  -  calibrating predicted weight (2026-12-11; kept for good 2026-12-20)
//
//  The page calibrate.html (and the touchscreen's calibration card) use it. Three parts:
//
//  1. PUMP TEST: how many grams per second the pump moves at each power. Needs a
//     scale (the load cell or a Bluetooth scale). No portafilter, a 1 litre jug on
//     the scale. START arms the list (config.h kFlowTestPowers, 10 s each); one
//     brew-switch-on runs it all by itself:
//       wait 1.5 s, zero the scale, wait 1.5 s, then for each power: pump at it
//       for the time, pump off, wait 10 s for the drips, weigh what it added.
//     Each result is also added to /flowtest.csv on the card at once. The pump is
//     cut above 10 bar (a portafilter left in); E2 still applies; the 90 s shot
//     limit is replaced by the test's own planned length plus 20 s; it stops if the
//     scale stops answering or the jug passes 900 g. Turning the brew switch off part
//     way drops the power running; switching on again carries on from it.
//     SAVE PUMP TEST makes the averages per power the flow table.
//
//  2. LEARNING (2026-12-21): normal shots, logged. With learning on, every shot writes
//     /shotlog_N.csv to the card (every 200 ms: time, pump power, pressure, scale
//     weight, water pumped, predicted weight) and is listed with the water pumped,
//     the time above 7 bar and the weight that reached the cup (the scale's, or the
//     answer to the cup-weight question, or typed in). After each one the numbers are
//     refitted at once (pumped - cup = fixed amount, from 1 shot; + loss per second above
//     7 bar, from 4) and saved, with the trim at 0. Switching predicted weight on keeps
//     learning on until 5 shots have a cup weight (predictLearned).
//     Only real shots teach (2026-12-23): under 5 s of pumping is not logged (a flush by
//     hand); one that ended in an error, or left under 5 g on a scale, is listed but not
//     used. The newest 10 that teach make the numbers, so new beans soon count.
//
//  3. The numbers in use are kept in /predict.json on the card (so an update keeps
//     them); BUILT-IN deletes it and goes back to Skorch's numbers (config.h). BUILT-IN and
//     SAVE PUMP TEST both forget the shots so far and start the learning again (2026-12-23).
//
//  GET  /api/flowtest   everything the page shows
//  POST /api/flowtest   {"action":"arm"} (the built-in list) or {"action":"arm","powers":[100,120],"seconds":10}
//                       | {"action":"stop"} (also mid-test) | {"action":"clear"} | {"action":"log","on":true}
//                       | {"action":"cup","shot":2,"grams":36.2}   (a test shot, kitchen scale; 0 = leave it out)
//                       | {"action":"saveFlow"} | {"action":"builtIn"}
//   Learning (Skorch, 2026-12-21): every logged shot with a cup weight (answered, typed in, or the
//   scale's) refits the numbers at once; after 5 such shots predictLearned is set.
// ============================================================================
#pragma once

#include <WebServer.h>
#include <stdint.h>

namespace flow_lab {

void begin(WebServer& server);    // loads /predict.json, adds the routes, offers the pump test to the shot module
void update(uint32_t nowMs);      // every pass of the main loop, after shot::update() (the shot log)
void noteCupG(float grams);       // the answer to the cup-weight question: kept with the last logged shot

// Learning (2026-12-21): the logged shots that teach so far, and the report after a
// logged shot weighed by a Bluetooth scale or the load cell ("cup X g, predicted Y g").
uint8_t     learnShots();
bool        reportPending();
float       reportCupG();
float       reportPredictedG();
const char* reportBy();          // "Bluetooth scale" or "load cell"
void        clearReport();

}  // namespace flow_lab
