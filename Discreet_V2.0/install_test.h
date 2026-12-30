// The new install test: does a freshly built machine work? It runs on the machine itself, so closing the page does no harm.
// START selects Maintenance (30 C), so a power cut leaves the machine cool. The boiler must be under 45 C to start.
//
// 1. PRESSURE: cold water and a blind basket, 3 to 10 bar in steps, each held for 2 s with the pump off. Losing 1.5 bar is a leak, climbing
//    1 bar more is a pump that has not stopped. Stuck at 8 bar or more is a warning: most likely a 9 bar OPV. It comes first because it
//    proves there is water in the boiler before the heater works, and a leak is cold water.
// 2. THE 3-WAY VALVE, if its relay is fitted: click, then the boiler must read empty. The sensor is on the boiler side, so the pressure
//    only leaves when the valve opens again.
// 3. THE HEATER, once the brew switch is off: 40, 60, 80, 90 C. Each passes when the boiler got there, peaked and is coming back down, so the
//    heater is seen to switch on and off.
//
// It stops, pump off and back to 30 C, on: STOP, the brew switch going off too soon, 11.5 bar, E3, E6, E7, 20 C past a target, 15 minutes on
// one temperature, or nobody watching for 5 minutes. Its place is kept on the card, so after a restart it can say which part it was in.
//
// GET  /api/installtest?from=N   where it is, the results, and the graph's rows from N on (40 at a time)
// POST /api/installtest          {"action":"start"} | {"action":"stop"} | {"action":"reset"}
#pragma once

#include <WebServer.h>
#include <stdint.h>

namespace install_test {

void begin(WebServer& server);    // adds the routes and offers the pressure part to the shot module
enum class Restart : uint8_t { kSwitchedOn, kPowerDipped, kOther };
void afterRestart(Restart why);   // once at start-up, after begin(), with the card in: was a test cut short?
void update(uint32_t nowMs);      // every pass of the main loop: the heater part, and the time limits

}  // namespace install_test
