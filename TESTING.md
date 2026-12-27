# Discreet V2: testing

What the tests prove, what was checked on the machine, and what has never been checked. Word for word
from HANDOVER.md sections 7 and 8 (until 2026-12-21). The latest host test run is in
tests/test_results.txt; GitHub runs them on every push (.github/workflows/tests.yml).

## Test results

Run `tests/run_all.sh`. The tests use stand-ins for the Arduino libraries, so they prove the logic, not the hardware.

| Suite | What it proved |
| --- | --- |
| `shot_vs_prototype` | The prototype's loop was copied into the test and run side by side with the new shot code: 889 random shots, **22,299,092 loop passes, 0 differences** (pump brightness, pump power, pressure, valve, shot timer, weight stop, brew-off detection). 100 shots were stopped by weight |
| `valve_pump_pressure` | Pump matches the prototype's `SetPump` on 2,000,000 ticks; pressure matches `GetPressure` on 200,000 readings; E2 raises and clears |
| `web_api` | The standard interface, alerts, and that the version 1 addresses are gone (until 2026-12-02 it also proved `/getValues`, `/temp` and `/pressure` matched the prototype for 4,000 random states) |
| `storage_power_cut` | Power cut before every card operation and mid-write: a valid settings copy always survives |
| `settings` | Old and new key names, bad values, recovery order, saves, power cuts during a save |
| `shot_new_features` | Hold, weight stop, E1, E2, E8, brew-off minimum, PID only |
| `scale` | Every load cell check and the Bluetooth behaviour, plus calibration |
| `temperature`, `faults`, `buzzer`, `load_cell`, `control`, `web_files` | The rest of the modules |
| `whole_firmware_scenario_1` to `_8` | The real `setup()` and `loop()` on fake hardware: normal boot, no card (E5), no Wi-Fi (E4), damaged settings (H5, H6), a whole load cell shot to the weight stop, a nearly empty tank, a restart with the brew switch on and E3, and steaming from STEAM to the next shot |
| `steaming` | Steam mode on three pretend boilers with a steam valve (fitted to Skorch's machine, none with the numbers of the firmware's own model), from STEAM to brew: ready, a purge, a jug, the end, a second jug, CLOSE at every point, nobody steaming, an empty boiler, weak and strong heaters, no readings for 5 s. And his real steaming of 22 December 2026 (`tests/data/steaming_2026-12-22.csv`) (added 2026-12-27) |
| `install_test` | The whole new install test on a simulated machine (added 2026-12-22): a pass with and without the relay, a relay that does nothing, a 9 bar OPV, a tired pump, a leak, a dry pump, every way of stopping, an overshooting boiler, a stuck and a dead heater, a lost thermocouple, bad PID values, nobody watching. Each pressure passes only after its 2 s, with what it held; a pump that does not stop (2026-12-24) |
| `memory_watch` | H7 sounds once when the lowest free memory drops under 20 KB or any task's spare stack under 0.5 KB, never while memory is healthy, and only once per power-on (added 2026-12-04) |
| `web_page_scripts` | The real page scripts run against the real JSON the firmware produces |

Last run: **33 suites passed, 0 failed** on 2026-12-27 (V2.4.2, on Skorch's PC; `test_results.txt`). It was 22 on 2026-12-04 (V2.1.2).

Two problems the tests found and that are fixed: settings recovery wrote a truncated file (the JSON library was editing the text in place); and the hold state from one shot leaked into the next.

The tests run in WSL on Skorch's PC (command in CLAUDE.md).

### On the machine

Built with ESP32 core 2.0.17 and the prototype's libraries. V2.1.2: flash 1,208,449 bytes (92% of the 1.2 MB app slot), globals 77,848 bytes (first V2 build: 1,193,853 and 61,320; prototype: 1,172,605 and 61,072). Flashed by USB on 2026-12-01, updated over Wi-Fi since.

| Test | Date | Result | Notes |
| --- | --- | --- | --- |
| Steaming, V2.4.2 and screen V1.5.2 | 2026-12-27 | Pass, on the PC only | Not on the real machine yet. Skorch's recording of 22 December (a reading every 2.2 s): the heat that goes missing is 0.1 to 0.3 with the valve shut and about 1.0 while he steams, and it is gone 9 s after he stopped; the heater's strength comes out at 0.96 of the model's. The machine's own code on 3,000 pretend sessions of each kind, on 19 boilers that all fit his recordings: steam taken away too early 0 to 0.13% (one purge, then a jug of 20 to 60 s; also straight after a shot, from cold, and for a second jug), the jug noticed in 96 to 99.9% after about 10 s, the end in 94 to 99.5% about 12 s after the valve is shut (9 in 10 within 17 s). A jug of 12 to 20 s: the end noticed in 60%. The valve opened before "ready": 75%. Two purges, then waiting: 8% finish by mistake. Nobody steaming: off at 10 minutes every time. Boilers 30% stronger, weaker or slower: 1 to 3% too early. The whole story, with the flush after it, on the virtual machine with the real touchscreen program: stopped at 105 C, 92 C half a minute later |
| A hand on the scale mid-shot, V2.4.1 | 2026-12-25 | Pass, on the PC only | Not on the real machine yet. The scale code on the 16 logged shots with a pretend hand (25 to 300 g, up to 4 s): every one within 3.2 g of where it stops with nobody near it, 94% or more within 1 g (V2.4.0: 35% within 3 g for up to 2 s, 6% for 2 to 4 s). A finger (5 to 25 g, up to 2 s): 91% (V2.4.0: 51%). With nothing on the scale: the same moment as V2.4.0 in 3,200 replays and 2,784 made-up shots. Also tried: a Bluetooth link that hangs for up to 3.5 s, very shaky scales, HX711 boards that read 50 times a second, 9.5 g/s: as good as V2.4.0 or better, except a very shaky board that reads 50 times a second (92% within 3 g, V2.4.0 95%). The whole firmware on the pretend machine: 60 of 60 shots at 36.4 g (V2.4.0: 3 of 60). ESP32 build: flash 65%, no warnings |
| **Two coffee shots that stopped by themselves** | 2026-12-25 | **Pass** | Skorch, the released V2.4.0 and V1.5.0, Classic, 90 C, load cell, target 36 g, weight offset 1 g. 26 and 32 s, 8.8 and 8.9 bar on average (9.7 and 9.9 at most), the pump off 0.2 and 0.4 s after the scale passed 35 g, the valve opened, no alerts, no restart. 37.4 g in the cup both times: 2.4 g came after the stop. The scale read 0.0 to 0.1 g from the first moment. Learning, shots 2 and 3 of 5: predicted 36.7 and 39.0 g. The wipe on 23 December had put his weight offset from 2 g back to 1 g and his brew temperature from 93 C back to 90 C, the values of a new machine. Over the last 8 shots that stopped by weight, 1.7 to 3.4 g (2.6 on average) came after the stop. Logs: shotlog_2026-12-25_shot1 and shot2 in the workspace |
| V2.4.0 and V1.5.0 again, with the pressures listed and the lost contact message | 2026-12-24 | Pass | Both over Wi-Fi, idle, in 33 and 25 s; the 2 changed web files are identical on the card; settings kept, no alerts. On the simulated machine (the real firmware and the real touchscreen program): the whole install test, and a shot that lost contact at 8 g and stopped by itself at 35.7 g. The new list and the message have not been seen on the real screen yet |
| **The weight stop on V2.4.0** | 2026-12-24 | **Pass** | Real machine, load cell, the released build. Water through a pressurised basket with no coffee, Skorch's own cold profile, target 36 g: it stopped by itself at 12 s, 0.3 s after the scale passed 35 g, and the valve opened. The cup went on to 46 g because the empty basket drained, which a puck stops (2 g came after the stop with coffee that morning). Learning was off for it |
| The install test with the pressures listed, all of it | 2026-12-24 | Pass | Real machine, the released build. Held at 2.95, 4.14, 5.02, 6.03, 6.94, 7.89, 8.82 and 9.84 bar, highest 10.14, one valve click, 0.00 left. Heater 72 s: 40 C 12 s (5.0 over), 60 C 18 s (6.7), 80 C 24 s (4.2), 90 C 18 s (4.2). The pressure part also passed on its own, minutes before |
| **The new Wi-Fi page** | 2026-12-24 | **Pass** | Real machine, Skorch from his phone: "put in my Wi-Fi, and it connected and worked". The machine's log has a try that failed (H8, its own Wi-Fi) and then one that joined, a minute later, with no restart. Before that, on the simulated machine: a wrong password says so after 20 s, the right one says joined |
| The web page on a phone, and the graph's weight line | 2026-12-24 | Pass on the PC | From Skorch's pictures. Every page and pop-up at 360, 384 and 430 wide, light and dark (`web_pictures.ps1 -Only phone` in the workspace tools: it finds what he saw on the old pages, and nothing on the new ones). The weight line: a shot on the simulated machine with a 77 g cup put on just before it draws the green line with the old touchscreen program and none with the new one; the 13 logged shots draw in full. On his machine and screen since 14:36, no shot pulled with them yet |
| The low water question on the real machine | 2026-12-24 | Pass | Skorch: EMPTY under CONFIGURE TANK SIZE, then the brew switch. It would not let him pull a shot. Still to measure: how closely the count follows the water really used |
| New install test again, with the new rule for the heater | 2026-12-24 | Pass | Real machine, run by Skorch. 3 to 10 bar in 25 s, highest 10.19, one valve click, 0.00 bar left, no restart. The heater part took 50 s instead of 5 minutes: 60 C 17 s (7.5 over), 80 C 18 s (3.7), 90 C 15 s (4.7); 40 C was skipped, the boiler was at 44 |
| Two shots on V2.4.0 / V1.5.0, Classic | 2026-12-24 | Part | About 9 bar (9.4 at most), 86.5 to 91 C, no restart on the valve click. Shot 1, 45 g: the glass slid off the scale at 16 s, so H3 and no weight stop, as designed. Shot 2, 31 g: the touchscreen had lost the machine, so Skorch switched off about 3 s before the weight stop. **A shot that stops by itself on this version is still to be seen.** Predicted weight, not in charge: it would have stopped them at about 42 and 39 g instead of 36 |
| The machine's Wi-Fi, on Skorch's new router | 2026-12-24 | See notes | About 65% of pings lost for part of the morning, during and after shot 2, while the touchscreen lost 3% and the PC none; 4% after he moved the router. The shots themselves were not affected |
| V2.4.0 with the three beeps, and screen V1.5.0 | 2026-12-23 | Pass | Both over Wi-Fi in under 30 s, idle at 30 C. The 2 changed web files are byte-identical on the card. A normal start, no alerts. A command sent as if from another website was refused (403), and an upload answered as it should. All 31 suites passed on GitHub. The beeps, the full-screen message and the new pass rule have not been seen on the machine yet |
| **New install test, the whole of it (V2.4.0)** | 2026-12-23 | **Pass** | Real machine, relay on, from the touchscreen. 3 to 10 bar in 24 s at power 150, highest 10.24, one valve click, 0.00 bar left, no restart. Heater 31 to 90 C in 310 s: 40 C 14 s (8.0 over), 60 C 19 s (6.5), 80 C 221 s (6.5, then swinging 78 to 86), 90 C 56 s (7.7). Lowest free memory 25.6 KB |
| V1.5.0 on the real screen | 2026-12-23 | Pass | Every page, the profile editor and the keyboard, no freeze. V1.4.16 froze minutes before, on the same steps |
| V2.4.0 by USB after a full wipe | 2026-12-23 | Pass | Verified, clean start with nothing connected and no "load cell found" (S10), new SD card files, 30 C in Maintenance, 19 web files the right size |
| Bare board start-up (no SD, no sensors) | 2026-12-01 | Pass | Ran 45 s, no restarts. E4, E5, E3 raised as expected |
| Two shots on the machine | 2026-12-02 | Pass | Reported by Skorch |
| A1 to A5 Start-up, web page, touchscreen, holding temperature, Bluetooth scale | 2026-12-02 | Pass | |
| B5 90 s shot limit (E8) | 2026-12-02 | Pass | Pump stopped and pressure released at 90 s |
| Pressure profile shot at 93 C | 2026-12-04 | Pass | V2.1.1. Followed the ramps; no E2 (Skorch) |
| Screen V1.1.1: footer, dark mode, live graph | 2026-12-04 | Pass | Two-line footer fits; dark mode right on every page; graph does not reset mid-shot, no gaps (Skorch) |
| Web page on a laptop and a tablet | 2026-12-04 | Pass | "Works good, all of it" (Skorch) |
| Memory readings, idle | 2026-12-04 | Reading | 68 KB free, lowest 66 KB; spare stack loop 4.8 KB, scale 4.9 KB, load cell 3.2 KB (no Bluetooth scale connected) |
| V2.1.2 Wi-Fi update and start-up | 2026-12-04 | Pass | Memory watch running, no H7. espota needed `-I 192.168.1.5` (the PC's address) to get the machine's answer |
| F1 Wi-Fi update | 2026-12-02 | Pass | First try blocked by Windows Firewall on the PC (E9 sounded, machine carried on). After the fix: 100%, restarted, settings kept. Temperature then settled around 93 C with the heater cycling |
| Audit branch V2.3.0 flashed, web files uploaded | 2026-12-18 | Pass | Over Wi-Fi (machine 192.168.1.22 after a router change). 13 files uploaded with `POST /api/files/upload`, all byte-identical when read back; `themes.html` and `themes_page.js` deleted |
| Flow test (predicted weight), two sweeps | 2026-12-18 | Pass | 12 powers each, 10 s pumping, 10 s drips, load cell, no portafilter, 30 C. Repeat within a few %. Found: brew switch left on after All done gave E8 at 90 s (fixed in V2.3.1, not yet flashed) |

| V2.3.16 flashed, memory measured | 2026-12-22 | Pass | Idle 60 KB free (47 before). Lowest in 3 fresh page loads 22.1 KB (19.1 before, which set off H7). Shot list and profiles still there, no alerts |
| V2.3.15 and screen V1.4.16 flashed | 2026-12-22 | Pass | flashed over Wi-Fi, 2 web files byte-identical, idle at 30 C, no alerts. A real flush not tried yet |
| Learning shots 5 and 6 (shotlog_12 and 13, V2.3.16) | 2026-12-23 | Pass | Classic, 93 C, load cell, both stopped by weight: 33 s, 36.6 g in the cup, predicted 40.3 g; 26 s, 36.7 g, predicted 37.5 g. The first learning is done. The machine's own refit: 17.4 g and 1.86 g/s. The valve released the pressure at the end of both, with no restart. Fitted with the other 11 shots for V2.4.0: 17.9 and 1.86 |
| Learning shot 4 of 5 (shotlog_11, V2.3.14) | 2026-12-22 | Pass | Classic, 93 C, load cell: stopped by weight at 45.5 s, 35.7 g in the cup, predicted 32.7 g. Refit: retain 12.5 to 16.1 g, loss 2.05 to 1.88 g/s; by hand, the refit puts all 4 shots within 1.6 g. The scale read 1.0 g from the start. The valve clicked once with the relay still on 3.3 V: no restart. H7 (memory low, 17.8 KB) had come up about 25 minutes before the shot: cause not found yet |
| V2.3.14 and screen V1.4.15 flashed | 2026-12-22 | Pass | Over Wi-Fi, idle at 30 C. 2 web files byte-identical, no alerts. The test itself not run again yet |
| New install test, first real run (V2.3.13) | 2026-12-22 | Restarted | The pressures were tested (Skorch), then a brownout restart and the Maintenance question. No results file saved. Fixed to explain itself in V2.3.14 (TODO.md item 40) |
| V2.3.13 and screen V1.4.14 flashed | 2026-12-22 | Pass | Over Wi-Fi, idle at 30 C. 7 web files byte-identical, relay setting saved, profiles in the new order, no alerts. Lowest free memory 31 KB |

## Not verified, and where to look first

- **The new install test** has passed once, on Skorch's machine (2026-12-23), before its heater rule changed. Other boilers may go further over than his 8 C.
- **The question in Maintenance (V2.3.13)** has only been tested on the PC.
- **Steaming (V2.4.2)** goes by a model made from one recording of 47 seconds of steaming, with a reading every 2.2 s, on one machine. The climb after the valve is shut was not in it. The numbers are in
  config.h, section 3b. A boiler whose sensor sits somewhere else, or with a much bigger or smaller one, may not be noticed (it then stays in steam mode, as before) or finish too early (tap STEAM again).
- **Compiling for the board.** The Bluetooth (NimBLE), update (ArduinoOTA), web server upload and streaming, mDNS and HX711 code was checked only against stand-ins. Expect to fix small compile differences.
- **Memory.** Task stack sizes are unchanged from the prototype. Since V2.1.1 the status reports the free heap, the lowest it has been, and the spare stack of the main loop and both tasks (shown at the bottom of Defaults and Tuning). First reading, idle with no Bluetooth scale: 71 KB free, lowest 42 KB; spare stack loop 4.8 KB, scale 5.0 KB, load cell 3.2 KB. Still to read after real shots with the Bluetooth scale connected.
- **Loop speed.** The brew-off debounce counts loop passes. Check the serial line `Loop: N passes/s` (every 10 s) against the prototype. If the new loop is much faster, raise `kBrewSwitchOffPasses`.
- **E1 and group flushes.** Running the pump with no portafilter stops the flush with E1 after 4 seconds (on purpose). With no portafilter the shower screen still reads about 1 bar, so the limit is 1.8 bar, or half the target if lower. Check a real shot is never stopped by it.
- **The 170 °C limit** sits above the 165 °C steam thermostat. The thermostat acts first. A steam target of 150 plus an offset of 15 is 165.
- **The tuning numbers** (config.h, marked TUNE): hold times, 5 s lockout, 3 s zero window, flow limit, 3 readings, fault thresholds, beep timings.
- **SD card rename.** The safe save relies on rename working on your card.
- **The old web pages** against the new firmware.
