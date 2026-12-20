// ============================================================================
//  flow_lab.h  -  TEMPORARY measuring tools for predicted weight (2026-12-11)
//
//  Remove this module (and its two lines in web_server.cpp and Discreet_V2.0.ino,
//  and sdcard/flowtest.html + flowtest_page.js) once the numbers in config.h
//  section 14 are measured. Nothing else depends on it.
//
//  Three tools, all run from the page flowtest.html:
//
//  1. FLOW TEST: how many grams per second the pump moves at each power.
//     The page arms a list of powers (for example 100, 120 ... 255) and a time.
//     No portafilter, a 1 litre jug on the load cell (Skorch, 2026-12-11). One
//     brew-switch-on runs the whole list by itself:
//       wait 1.5 s, zero the scale, wait 1.5 s, then for each power: pump at it
//       for the time, pump off, wait 10 s for the drips, weigh what it added.
//     Each result is also added to /flowtest.csv on the card at once, so switching
//     off cannot lose it (the same columns as the page's DOWNLOAD).
//     Needs a scale (the load cell or the Bluetooth scale). The pump is cut above
//     10 bar (a portafilter left in); E2 still applies; the 90 s shot limit is
//     replaced by the sweep's own planned length plus 20 s; it stops if the scale
//     stops answering or the jug passes 900 g (a 1 kg load cell). Turning the brew
//     switch off part way drops the power running; switching on again carries on
//     from it.
//
//  2. TEST SHOTS: normal shots, logged. With logging on, every shot writes
//     /shotlog_N.csv to the card (every 200 ms: time, pump power, pressure,
//     scale weight, water pumped, predicted weight), and the page lists each
//     shot's water pumped against the weight that reached the cup (the scale's,
//     or typed in from a kitchen scale). The difference is what the puck kept.
//
//  3. OPV TEST (2026-12-20): what the pressure sensor reads when the over-pressure valve
//     (12 bar) opens. A blind basket; the pump at 190 until the reading reaches 10 bar, then
//     at the chosen power (default 130; Skorch: slow powers took too long to get there). The
//     pressure is read 20 times a second. The rise at the chosen power (10 bar to the top) is
//     fitted, so the page can carry the line on past 12 bar. The pump stops 10 s after the
//     sensor reads its top (one beep, the only one), or after 30 s in all. E2 is not watched during the run (Skorch: the reading sits at its top on purpose);
//     it is back on when the brew switch goes off. The page's WATER SEEN button times the OPV opening. The readings go
//     on for 20 s with the pump off, then /opvtest_N.csv is written (and again on brew
//     switch off). One run per ARM.
//
//  GET  /api/flowtest   everything the page shows (?opvFrom=N: the OPV readings from N on)
//  POST /api/flowtest   {"action":"arm","powers":[100,120],"seconds":10} | {"action":"stop"} (also mid-sweep)
//                       | {"action":"opv","power":120} | {"action":"water"} | {"action":"nowater"}
//                       | {"action":"clear"} | {"action":"log","on":true}
//                       | {"action":"cup","shot":2,"grams":36.2}      (a test shot, kitchen scale)
// ============================================================================
#pragma once

#include <WebServer.h>
#include <stdint.h>

namespace flow_lab {

void begin(WebServer& server);    // adds the routes and offers the flow test to the shot module
void update(uint32_t nowMs);      // every pass of the main loop, after shot::update() (the shot log)

}  // namespace flow_lab
