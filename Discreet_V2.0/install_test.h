// ============================================================================
//  install_test.h  -  the new install test: does a freshly built machine work?
//                     (Skorch, 2026-12-22, V2.4.0)
//
//  Started from NEW INSTALL (Settings, Advanced) on the web page (install.html) or the
//  touchscreen. It runs here, on the machine, so closing the page cannot confuse it.
//  START selects Maintenance (30 C), so whatever happens next, even a power cut, the
//  machine comes back cool. The boiler must be under 45 C to start.
//
//    1. PRESSURE, with cold water and a blind basket. The brew switch goes on. The pump
//       runs at 150 to 3 bar, stops for 2 s, then 4, 5 ... 10 bar. A step not reached in
//       10 s gets 5 more power every 3 s, up to 190. Losing 1.5 bar in the 2 s is a leak, and
//       climbing 1 bar more is a pump that has not stopped. Each step passes after its 2 s, one
//       line each on the page and the touchscreen (Skorch, 2026-12-24).
//       Stuck at 8 bar or more: most likely a 9 bar OPV, a warning, and the test goes on.
//       First, because it proves there is water in the boiler before the heater works, and
//       a leak is cold water.
//    2. THE 3-WAY VALVE, if its relay is fitted (the valveRelay setting): one click, then
//       the boiler must read empty (up to three if it does not). The sensor is on the boiler side, so the
//       pressure only leaves when the valve opens again, and that is when it is read.
//       With no relay this is skipped.
//    3. THE HEATER, once the brew switch is off: 40, 60, 80, then 90 C. Each one passes
//       when the boiler got there, peaked (15 C over at most) and is coming back down with the
//       heater off, so the heater is seen to switch on and off. It does not wait for a steady
//       temperature: that takes a 10 minute warm-up (Skorch, 2026-12-23). Staying within 2 C for
//       30 s passes too, for a boiler that hardly goes over.
//
//  It stops, with the pump off and the boiler back to 30 C, on: STOP, the brew switch
//  going off too soon, 11.5 bar, E3, E6 or E7, 20 C past a target, 15 minutes on one
//  temperature, or nobody watching (no page or screen asking for 5 minutes) while heating.
//  E2 is not watched during the pressure part, as in the OPV check: the test has its own cut.
//
//  A restart in the middle (V2.3.14): its place is kept on the card (/installtest.run) while it runs,
//  so afterwards it says which part it was in and why. The pump stays off until the brew switch has
//  gone off, and the Maintenance question is not asked. The pressures are saved before the valve
//  clicks: Skorch's first real run (2026-12-22) ended in a brownout there.
//
//  GET  /api/installtest?from=N   where it is, the results, and the graph's rows from N on (40 at a time)
//  POST /api/installtest          {"action":"start"} | {"action":"stop"} | {"action":"reset"}
//  Each run writes /installtest_pressure.csv and /installtest_temperature.csv on the card.
// ============================================================================
#pragma once

#include <WebServer.h>
#include <stdint.h>

namespace install_test {

void begin(WebServer& server);    // adds the routes and offers the pressure part to the shot module
enum class Restart : uint8_t { kSwitchedOn, kPowerDipped, kOther };
void afterRestart(Restart why);   // once at start-up, after begin(), with the card in: was a test cut short?
void update(uint32_t nowMs);      // every pass of the main loop: the heater part, and the time limits

}  // namespace install_test
