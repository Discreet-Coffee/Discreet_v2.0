// The OPV check: is the pressure sensor right? The OPV opens at a known pressure, so pushing just past it with a blind basket shows whether
// the sensor agrees. With "Not sure" the climb goes on until WATER is tapped, and the reading just before the tap is the OPV.
//
// One START, then the brew switch on: the pump flat out for 5 s to fill the OPV's pipe; the relay lets the pressure out; up to 10 bar at 190,
// then slowly at 150; the pump stops 1 bar past the OPV (above 11.5 bar the sensor can't be trusted, so the rise is carried on as a line);
// 20 s of readings, then /opvtest_N.csv. E2 is not watched meanwhile.
//
// GET  /api/opvcheck?from=N   the run, and its readings from N on (40 at a time)
// POST /api/opvcheck          {"action":"start","opvBar":12,"known":true,"aboveBar":1} | {"action":"stop"} | {"action":"answer","water":true}
//                             | {"action":"water"} (Not sure: water seen now) | {"action":"reset"}
#pragma once

#include <WebServer.h>
#include <stdint.h>

namespace opv_check {

void begin(WebServer& server);    // adds the routes and offers the check to the shot module
void update(uint32_t nowMs);      // every pass of the main loop: E2 back on when no check is running

}  // namespace opv_check
