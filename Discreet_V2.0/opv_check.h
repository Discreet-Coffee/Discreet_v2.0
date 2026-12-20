// ============================================================================
//  opv_check.h  -  the OPV check: is the pressure sensor right? (Skorch, 2026-12-20)
//
//  A post-installation check, run from opv.html (Post-installation checks on the
//  Defaults page). The OPV (over-pressure valve) opens at a known pressure, 12 bar on
//  most machines, so pushing just past it with a blind basket shows whether the
//  sensor agrees: water from the OPV's pipe by the time the sensor says 1 bar more.
//  With "Not sure" there is no target: the climb goes on (190 to 3 bar, then 150) until
//  WATER is tapped on the page, and the reading 0.5 s before the tap (the line's past
//  11.5 bar) is the OPV; no tap: it stops 6 s after the sensor tops out (12 bar).
//
//  One START, then the brew switch on and left on:
//    1. the pump flat out (255) for 5 s, so the OPV's pipe is full of water;
//    2. pump off, the valve relay lets the pressure out for 1.5 s (version 2 boards),
//       then closes; if the reading has not dropped, it stops and says so;
//    3. the pump at 190 until 10 bar (2 bar under the OPV if that is lower), then at 150
//       (Skorch: 140 and 145 could not hold 10 bar, 150 climbs slowly);
//    4. the pump stops 1 bar past the OPV (2 bar on a second run after "no water"): on the reading, or, past what the sensor
//       can trust (11.5 bar; it tops out at 12), when the rise at 150 carried on
//       reaches it. Two beeps. The page asks "Did you see water?";
//    5. the readings go on for 20 s with the pump off, then /opvtest_N.csv.
//  E2 (the reading at its top for 2 s) is not watched during a run (Skorch); it is
//  back as soon as the brew switch goes off. The pump stops after 30 s of climbing.
//
//  GET  /api/opvcheck?from=N   the run, and its readings from N on (40 at a time)
//  POST /api/opvcheck          {"action":"start","opvBar":12,"known":true,"aboveBar":1} | {"action":"stop"}
//                              | {"action":"answer","water":true} | {"action":"water"} (Not sure: water seen now)
//                              | {"action":"reset"} (pump off, the last result cleared)
// ============================================================================
#pragma once

#include <WebServer.h>
#include <stdint.h>

namespace opv_check {

void begin(WebServer& server);    // adds the routes and offers the check to the shot module
void update(uint32_t nowMs);      // every pass of the main loop: E2 back on when no check is running

}  // namespace opv_check
