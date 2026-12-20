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
//  2. TEST SHOTS: normal shots, logged. With logging on, every shot writes
//     /shotlog_N.csv to the card (every 200 ms: time, pump power, pressure, scale
//     weight, water pumped, predicted weight) and is listed with the water pumped,
//     the time above 7 bar and the weight that reached the cup (the scale's, or the
//     answer to the cup-weight question, or typed in). Once 4 shots have a cup
//     weight, the fit (pumped - cup = fixed amount + loss per second above 7 bar)
//     is offered; SAVE SHOT FIT uses it and sets the trim back to 0.
//
//  3. The numbers in use are kept in /predict.json on the card (so an update keeps
//     them); BUILT-IN deletes it and goes back to Skorch's numbers (config.h).
//
//  GET  /api/flowtest   everything the page shows
//  POST /api/flowtest   {"action":"arm"} (the built-in list) or {"action":"arm","powers":[100,120],"seconds":10}
//                       | {"action":"stop"} (also mid-test) | {"action":"clear"} | {"action":"log","on":true}
//                       | {"action":"cup","shot":2,"grams":36.2}   (a test shot, kitchen scale)
//                       | {"action":"saveFlow"} | {"action":"saveShots"} | {"action":"builtIn"}
// ============================================================================
#pragma once

#include <WebServer.h>
#include <stdint.h>

namespace flow_lab {

void begin(WebServer& server);    // loads /predict.json, adds the routes, offers the pump test to the shot module
void update(uint32_t nowMs);      // every pass of the main loop, after shot::update() (the shot log)
void noteCupG(float grams);       // the answer to the cup-weight question: kept with the last logged shot

}  // namespace flow_lab
