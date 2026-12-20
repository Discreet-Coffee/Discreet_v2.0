# Discreet Coffee: Firmware V2 Handover

*Machine firmware and web pages, rewritten from the prototype into separate modules. Read this before you flash anything.*

## 1. Status in one paragraph

**Now (18 Dec 2026): the audit branch is on Skorch's machine (V2.3.0 flashed over Wi-Fi, the 13 changed web files uploaded through `/api/files/upload` and checked byte for byte), and the flow test has been run (twice, cold at 30 C, no portafilter, load cell: the two sweeps agree within a few %).** The measured open flow is now the table in `config.h` (2.3 g/s at power 120 up to 8.4 g/s at 255; the placeholders were too low). V2.3.1 (built, not flashed yet: the machine was off): once the flow test says All done, a brew switch left on no longer ends in E8 after 90 s (the pump is held off instead; seen on the bench). Still to do for predicted weight: at least 5 logged hot shots on `flowtest.html` (for `kPredictStallBar` and `kPredictRetainG`), then `kPredictReady`. Later the same day, while Skorch was out, four audit decisions were built into V2.3.1 (section 4; tests and builds only, nothing flashed): the loop guard (S1), the public-password warning on the own network (S2, also screen V1.4.4), the Wi-Fi password and `config.*` hidden on the own network (S3), and ArduinoJson 7 (0 warnings). 26/26 suites pass; flash 1,234,173 (94%). Also V2.3.1: the cup-moving pause. Machine V2.3.1 flashed over Wi-Fi that evening and `alerts.js`, `config_page.js` uploaded (checked byte for byte); it came back at 30 C, lowest free memory 66 KB, loop stack 4.9 KB spare. Screen V1.4.4 flashed too, then V1.4.6 on 19 Dec (info bar is one line: no machine memory, no photo frame status). Machine V2.3.2 flashed over Wi-Fi on 20 Dec: adds the OPV test (section 10 item 28).

**Now (16 Dec 2026): an overnight audit on the branch `audit/optimisation-2026-12-15` (made from `dev`; not merged, not flashed).** Read `REVIEW_REPORT.md` first. It fixed 7 bugs, 3 of them safety-related: a thermocouple reading of exactly 0.0 C ran the heater flat out; the heater kept its state while a file uploaded; the flow test zeroed the scale with water in the jug. It also removed dead code and moved the host tests to ArduinoJson 7.4.3. Its section 7 lists ten safety questions for Skorch (watchdog, update password, Wi-Fi password exposure and more). To-do 25.

**Now (11 Dec 2026): predicted weight (PBW), firmware V2.3.0 and screen V1.4.0, written but not committed, flashed or tested on the hardware.** With no scale, the weight in the cup is worked out from the pump power, the pressure and the time (`predict`), and shown as PREDICT on the weight tile. A switch on the weight tile turns weighing off altogether. E10's Continue, and a scale that fails mid-shot, carry on with predicted weight. **The numbers are placeholders until Skorch measures them**, so `kPredictReady` is false: until then the machine behaves exactly as V2.2.1 (shot_vs_prototype: 0 differences) apart from the switch. The measuring tools are temporary: `flow_lab` and the page `flowtest.html` (to-do 20). All 25 host-side suites pass; ESP32 build 93% flash.

**Now (9 Dec 2026): firmware V2.2.0 and screen V1.3.0 are on Skorch's machine and screen for testing (not released yet).** V2.2.0 adds the machine's own Wi-Fi network "Discreet Coffee" (password discreetcoffee): with no Wi-Fi set, or when it can't join yours within 10 s, or yours drops for 10 s, it starts its own network so the screen and phones can still reach it (`wifi_mode`, heads-up H8 replaces E4). It asks before going back to your Wi-Fi. The screen (V1.2.0/V1.3.0) now chooses its Wi-Fi on the touchscreen and follows the machine onto its own network. All 23 host-side suites pass; not yet tested on the hardware (section 10, item 17).

**Before that (5 Dec 2026): firmware V2.1.2, screen V1.1.1. V2.1.2 is the stable release** (GitHub Release, 5 Dec). Skorch has pulled many shots on it and it works well; it is released so other people can test it too. Edge cases may still turn up. V2.1.2 adds the memory watch (heads-up H7) and is on the machine (flashed over Wi-Fi 4 Dec, started cleanly with no H7). The shot, screen and web page results below were on V2.1.1. On the machine, a pressure profile shot at 93 C followed its ramps with no E2; the screen's footer, dark mode and graph (no resets, no gaps) look right; and the web page works on a phone, a laptop and a tablet (Skorch, 4 Dec). All 22 host-side test suites pass. Still to do: the rest of the bench checklist, the E2 stuck-high check, and checking the pressure sensor against a gauge (section 10).

*Original status, when V2 was first written:* the whole machine firmware was rewritten into 43 source files (about 4,300 lines) plus the web pages for the SD card, every module tested on a computer against stand-ins for the hardware. The shot logic, pump control and pressure reading gave the same results as the prototype on every one of 22.3 million simulated loop passes.

## 2. What is in the repository (Discreet-Coffee/Discreet_v2.0)

| Folder or file | What it is |
| --- | --- |
| `Discreet_V2.0/` | The firmware: `Discreet_V2.0.ino` + 42 `.h` and `.cpp` files, one sketch folder (the folder and the `.ino` must share a name) |
| `sdcard/` | The web pages and styles to copy to the SD card |
| `tests/` | The test harness, `run_all.sh` (needs g++, node and ArduinoJson 7.4.3, the firmware's own version, since 2026-12-16) and `test_results.txt` (the last full run) |
| `builds/` | The ready-to-flash `.bin` files and `sdcard_ready/` (the card contents, with a `config.json` holding placeholder Wi-Fi details) |
| `docs/` | Printable beep cheat sheet and machine test checklist |

### Firmware files

| Group | Files | Job |
| --- | --- | --- |
| Constants | `pins.h`, `config.h`, `settings_table.h`, `types.h` | Every pin, timing, threshold, limit and default. Shared names and data structures |
| Storage | `storage`, `settings` | The SD card, safe saving, recovery, and the saved settings |
| Alerts | `buzzer`, `faults` | The three beep families and the error list |
| The machine | `temperature`, `pressure`, `pump`, `valve` | Heater and PID, pressure sensor, pump dimmer, release valve relay |
| Weighing | `load_cell`, `ble_scale`, `scale` | The two scales, and the rules for trusting them |
| Predicted weight | `predict`; `flow_lab` (TEMPORARY) | The weight in the cup worked out from the pump (2026-12-11). The flow test and test shot log, removed once the numbers are measured |
| The shot | `shot`, `control`, `machine_status` | Pre-infusion, bloom, extraction, weight stop. Commands from the buttons. One snapshot of the whole machine |
| Network | `network`, `web_server`, `web_api`, `web_files` | Wi-Fi and updates, the standard interface (also used by the touchscreen), files |

**Naming standard:** files `lower_snake_case`; types `PascalCase`; functions and variables `camelCase`; constants `kPascalCase`; units in names (`Ms`, `C`, `Bar`, `G`); one namespace per module (`pressure::bar()`); JSON names `camelCase`.

## 3. How to build and install

1. Make a folder `Discreet` and put every file from the firmware list in it.
2. Use the **same libraries as the prototype**: ArduinoJson 7.4.3 (README; version 7 is needed since 2026-12-18: the code uses its style of call, D-104), DimmableLight (`dimmable_light.h`), MAX6675 (`max6675.h`), PID\_v1, NimBLE-Arduino 2.x (the code uses `NimBLEScanCallbacks`), HX711 (Bogdan Necula). The Wi-Fi, WebServer, SD, SPI, ArduinoOTA and ESPmDNS libraries come with the ESP32 board package.
3. Choose a partition scheme with **two app slots** (updates over Wi-Fi need it).
4. Copy the contents of `sdcard/` to the card, **keeping your own** `chart.js`, `gauge.min.js`, `wall.png`. Delete any old `Theme-*.css`, `themes.html` and `themes_page.js` (themes were removed in V2.3.0). Your old `config.json` is read as it is (old key names accepted) and is rewritten with the new names on the first save.
5. Version 1 web pages and the version 1 touchscreen firmware do not work with V2: the old addresses were removed on 2026-12-02. Use the pages in `sdcard/` and the updated touchscreen.

## 4. Decisions you made (and how they were applied)

| Item | Your decision | In the code |
| --- | --- | --- |
| Login | No | None added. The Wi-Fi password is still stored in plain text and returned by the settings routes |
| Safe settings save | Yes | Write `config.tmp`, check it, move the old file to `config.bak`, put the new one in place. Recovery order at start-up: `config.json`, `config.tmp`, `config.bak`, defaults |
| Fault detection | Yes, with beep codes | Section 8 |
| Over-temperature | Yes, 170 °C | E6, latched until power-off |
| Proportional heater control | No | Heater still switches at output 127 |
| Pause pump | Removed (2026-12-03) | It never worked mid-shot. The screen and web page have no Pause, and the `pumpPause`/`pumpResume` commands are gone |
| Pre-infusion overwrite | Fix | The setting is never changed. 8 s is used for that shot only when bloom is on and pre-infusion is under 5 s |
| Brew switch debounce | Leave | Still 100 passes. A 10 ms minimum was added as a safeguard |
| Load cell calibration | Yes | Calibrate on the settings page; the factor is saved |
| POST for changes | Yes | The new interface uses POST. The old `/adjust` links stay until the screen moves |
| Wi-Fi setup mode, version and fault flags in the feed | No | Not added |
| Defaults and name mismatch | Fix | One defaults table. `targetWeight` everywhere |
| Load cell start-up | Yes, hard-coded | Pump hold, zero window, lockout, plausibility, several readings in a row |
| Screen firmware | Not touched | Needs a separate update (section 10) |
| E1 during group flushes (2026-12-01) | Leave | Unchanged. A flush with no portafilter stops with E1 after 4 s |
| Update password (2026-12-01) | Leave | `kOtaPassword` stays `"discreet"`, as in the prototype |
| Heater off at start, heater and pump off during updates, no uploads during a shot (2026-12-01) | Yes | Section 5, item 9 |
| Loop speed report (2026-12-01) | Remove | `kLoopRateReportMs` set to 0 (off) |
| Good news numbers (2026-12-02) | Renumber | 1 SD found, 2 Wi-Fi connected, 3 Bluetooth scale connected, 4 steam ready (was 1 SD, 2 scale, 3 steam, 4 Wi-Fi). Tests and docs updated to the new counts |
| Build setup (2026-12-01) | Match the prototype | ESP32 core 2.0.17 (the dimmer library fails on newer), Default 4MB with spiffs, ArduinoJson 7.4.3, HX711 0.7.5 (Bogdan Necula), NimBLE-Arduino 2.6.0 |
| V2 becomes the main firmware (2026-12-02) | Yes | After a great shot, Skorch chose to move fully to V2 and remove legacy parts step by step. The prototype is no longer the reference: `shot_vs_prototype` stays as a record of how V2 differs from version 1, and every intended difference is still listed in section 5 and approved |
| Old settings key names (2026-12-02) | Keep | V2 still reads a version 1 `config.json` (`ssid`, `Kp`, `setpoint`...), so builders can upgrade without redoing it |
| Alerts on the screen and web page (2026-12-02) | Yes | New address `/api/alerts`. Errors: pop-up with OK, then a red strip while still active. Heads-ups and good news: shown 3 s, no button. Dismissing only affects that display. Beeps unchanged |
| Screen update scope (2026-12-02) | New addresses + alerts only | Calibrate screen and matched limits later. Then `web_legacy.cpp` is removed once the updated screen is checked on the machine |
| Prototype quirks (2026-12-02, decided 2026-12-03) | Fixed | Pause button replaced by Profiles; brew temp +/- ignored while steaming; pump power shown is the real drive (section 5) |
| Old web addresses (2026-12-02) | Remove | After Skorch checked the updated touchscreen on the machine: `web_legacy.cpp` and the old file and theme routes are gone. Builders update the screen and SD card pages with the machine |
| E2 only during a shot (2026-12-03) | Yes | Between shots the closed boiler reads up to 12 bar while heating (a quirk of the Gaggia Classic), which raised E2 again and again. E2 is now watched only while the pressure is read during a shot: still at the top of the scale 2 s in means the sensor is stuck or the brew solenoid did not dump the boiler pressure. Clears when the brew switch goes off |
| Pressure profiles (2026-12-03) | Yes | JSON files in `profiles/` on the card, up to 20 steps: a pressure (jump or ramp) or pump off, a time, and an optional early end on pressure or weight. One temperature per profile (the +/- buttons still nudge it). Each profile chooses at the weight: dump the pressure or let it ramp down. "Classic" (no profile) is the old behaviour, unchanged. On the screen: the Controls tiles a profile overrides are greyed out; a profile editor with a graph and step cards, plus templates. No web editor for now |
| Scale checks (2026-12-03) | Rewrite | All checks before the pump starts: zero, then within 1 g for 0.5 s and still 0.5 s later, two tries (about 1.5 s normally). If it fails, or a fitted scale stops answering: **E10**, the pump waits; the screen offers Continue with shot (no weight stop); brew switch off clears it. No zero checks once the pump runs. Weight climbing faster than 8 g/s or falling 5 g below its peak turns the weight stop off (H3), shot carries on. 5 s lockout kept. Same rules for the Bluetooth scale. A load cell counts as fitted once it has answered since start-up; if it never has, the scale is "DISABLED" and shots start at once. E8 now counts 90 s from pump start |
| Flush mode (2026-12-03) | Yes | FLUSH on the screen's Brew page. While on, the brew switch just runs the pump (aims for 9 bar with the overpressure cut; E2 still stops it). No scale, profile, weight stop, E1 or 90 s limit. STOP FLUSH MODE turns it off; not saved, so a restart turns it off. Replaces trying to detect a flush |
| Error beeps (2026-12-03) | Once | Errors beep once when raised and no longer repeat every 10 s. They stay on the screen while active |
| E1 limit (2026-12-02) | Fix | A flush with no portafilter read 0.7 to 1.2 bar on the machine, so the old 0.5 bar limit never triggered. The limit is now 1.8 bar, or half the target for that part of the shot if lower (`kNoPressureBelowBar`, `kNoPressureTargetFraction`) |
| Own Wi-Fi (2026-12-09) | V2.2.0, H8 | Skorch: the machine must always work, with or without Wi-Fi. No Wi-Fi set: it starts its own network "Discreet Coffee" (password "discreetcoffee", in `config.h`) at once, silently. Wi-Fi set but not joined within 10 s (was 20 s), or lost for 10 s while running: own network, heads-up H8 (E4 no longer used). On its own network it tries your Wi-Fi once a minute; when it joins, it does not switch by itself but asks (`wifi.homeBack` in `/api/status`; the screen and web page show SWITCH BACK / STAY, commands `wifiUseHome` / `wifiStayOwn`). Rules in `wifi_mode.cpp` (tested on a computer), actions in `network.cpp`. A phone on "Discreet Coffee" opens the web page at 192.168.4.1. Skorch tested (a) to (e) of to-do 17 on 2026-12-09: all worked |
| Machine Wi-Fi from the screen (2026-12-09) | V2.2.1 | Skorch: a builder who flashes both and copies the SD card without editing config.json must be able to set the machine's Wi-Fi from the screen. `POST /api/wifi {ssid,password}` saves them in config.json (as the Config page does) and the machine joins at once while "Discreet Coffee" stays on (`wifi_mode::tryNew`). `/api/status` `wifi.tryId` / `wifi.tryState` ("trying", "joined", "failed"; 20 s to join). Joined from its own network: it closes "Discreet Coffee" 15 s later without asking (the user chose it on the screen), and the screen saves the same network and moves too. Failed: stays on (or goes back to) its own network, nothing lost. The screen's top bar says "Discreet AP" on the machine's network |
| Predicted weight (2026-12-11) | V2.3.0, written, not tested | Skorch: with no load cell or Bluetooth scale, predict the weight from pump power and time, allowing for the water the puck soaks up. Labelled PREDICT on the weight tile (with LOAD CELL and BLE SCALE). E10's Continue carries on with predicted weight instead of no weight stop. A switch on the weight tile turns the weight service off completely (saved setting `weightOn`, commands `weightOn` / `weightOff`). Test code to measure ml per second at each pump power and the puck's water, removed afterwards. Claude's choices while Skorch was flying (all to review): the model is open flow (table by power) x (1 - pressure / stall pressure), minus a fixed amount the puck keeps; a scale that fails mid-shot (H1, H3, H4) hands over to predicted weight from the last weight the scale was sure of; the switch is saved and ignored during a shot; nothing changes until `kPredictReady` is set after the measurements |
| Themes and the Files page (2026-12-11) | Themes removed; Files page restyled | Skorch: themes are not used any more (the pages have light and dark). Gone: `themes.html`, `themes_page.js`, `Theme-Gold.css`, `/api/themes/apply` and `/api/themes/current`. `global.css` stays (the colours for the Wi-Fi and flow test pages). The Files page (`upload.html`) now has the main page's look (`app.css`), uploads several files in one go, and deletes with a second tap to confirm |
| The cup being moved mid-shot (2026-12-18) | V2.3.1, built, not tested on the machine | Skorch: pushing the cup into the middle of the scale makes the weight jump about for half a second or so, and it could stop the shot early (3 readings over target) or turn the weight stop off (H3). Now a reading that changes by more than coffee could add since the last one (8 g/s) plus 1.5 g pauses the cut-off and the believability check until the weight has been still for 0.5 s; jumping about for over 1.5 s is judged as usual. `config.h` kDisturbMarginG, kDisturbSettleMs, kDisturbMaxMs (TUNE). Cost: a weight that leaps straight over target is cut 0.5 s later than before. `scale` tests: the cup pushed about for 0.6 s, and jumping for 4 s still gives H3 |
| Loop guard (2026-12-18, audit S1) | V2.3.1, built, not tested on the machine | Skorch chose a guard task over a reboot: `loop_guard` checks every 100 ms from its own task; if the main loop has not finished a pass for 1 s (`kLoopStallMs`), it switches the heater relay and the pump off and keeps them off while the loop is stuck. When the loop carries on it takes them back as normal and prints how long it was stuck. No restart. Starts at the end of `setup()`. To test on the machine: a Wi-Fi update, a big upload, a Bluetooth scale connecting, page loads on weak Wi-Fi |
| Public own-network password (2026-12-18, audit S2) | V2.3.1 web page and screen V1.4.4, built | Skorch: keep the update password `discreet` and the own network's `discreetcoffee` (a per-machine one, if forgotten, would mean reflashing by cable). Every own-network message on the web page and the screen now says its password is the public default. The risk stays: anyone who joins it while it runs can send an update |
| Wi-Fi password on the own network (2026-12-18, audit S3) | V2.3.1, built | Skorch: on the home Wi-Fi it doesn't matter; protect the own network, which anyone can join. There (`own_network.h`: the request came in at `WiFi.softAPIP()`) `/api/config` sends the password blank with `wifiPasswordHidden`, a blank save keeps the saved one, and `config.json`/`.bak`/`.tmp` are not served, listed or deletable. A password typed in is still saved, so Wi-Fi can be set up from the own network. Can't be cleared from there |
| ArduinoJson 7 (2026-12-18, D-104 option A) | V2.3.1, built | Skorch: "go to 7 and see what breaks". The code uses the version 7 style of call; version 6 no longer compiles it. 0 warnings (was 60) |
| Memory watch (2026-12-04) | H7, V2.1.2 | Instead of reading the memory line by hand, the machine watches itself: heads-up H7 "Memory low" once per power-on when the lowest free memory is under 20 KB or any task has under 0.5 KB spare stack. A heads-up, not an error, so a shot is never stopped by it |

## 5. Where behaviour differs from the prototype

These are the only intended differences. Everything else was compared against the prototype.

1. **Heater limit:** the prototype forced the heater off above 160 °C silently. Now the heater runs up to 170 °C; above that is error E6 and the heater is locked out until power-off.
2. **Scale shots (rewritten 2026-12-03, Skorch approved; load cell and Bluetooth alike):**
   - The pump stays off for about 1.5 seconds while the scale is zeroed and checked (within 1 g for 0.5 s, and still 0.5 s later; two tries). If it cannot, or the scale stops answering, error E10: the pump waits for "continue with shot" (no weight stop) or the brew switch going off.
   - The shot clock, and the 90 s limit, start when the pump starts.
   - No zero checks once the pump runs. No weight stop in the first 5 seconds of pumping; a weight climbing faster than 3 g plus 8 g per second, or falling more than 5 g below its peak, is not believed (H3, the shot carries on); 3 readings in a row at or over target are needed.
   - No scale fitted (no Bluetooth scale, and the load cell has not answered since start-up): no hold and no weight stop.
   - The Bluetooth scale used to keep the prototype's check (zero from 0.5 to 1.5 s, cut-off after 1.5 s). It now follows these rules, so `shot_vs_prototype` will show this difference for Bluetooth shots.
   - Heads-up H2 (zero check failed) is no longer raised; E10 replaces it.
12. **Flush mode and error beeps (2026-12-03):** see section 4. Errors beep once.
3. **Faults:** pressure stuck at the top, no pressure, no temperature reading, heater not heating, 90 second shot limit (these end the shot or switch the heater off). E1 counts as "no pressure" under 1.8 bar, or half the target for that part of the shot if lower (changed from 0.5 bar on 2026-12-02, approved). The `shot_vs_prototype` comparison keeps its random pressures at 2 bar or more, so it compares the pump and valve logic and leaves E1 to `shot_new_features`. E2 is only watched during a shot (from 0.5 s in, while the pressure is shown) and clears when the shot ends (changed 2026-12-03: between shots the boiler normally reads up to 12 bar).
4. **Beeps:** a new, non-blocking beep language. The old beeps no longer sound.
5. **Settings:**
   - The file now always holds every setting, with new key names.
   - Out-of-range values are replaced by the default, as before.
   - A failed card write no longer refuses the change: it stays in force until power-off.
   - After a save, the brew temperature that "Brew" returns to is the newly saved one (the prototype returned to a stale value).
   - When no settings file exists, the unified defaults are used (the prototype used different numbers and mis-added the offset).
6. **Brew switch off:** needs 100 passes **and** 10 ms.
7. **Web:** file names are checked (no paths outside the card's top folder); theme copying is buffered; file listing skips folders; the data feed's JSON buffer is 768 bytes, not 512.
8. **New interface:** `/api/...` (section 9) and new pages in `sdcard/`. The settings page now sends `targetWeightG` correctly.
9. **Safety while the loop is stopped (added 2026-12-01, Skorch approved):**
   - The heater output is driven off at the very start of `setup()`, right after the valve relay. In the prototype it floated until after Wi-Fi connected (up to about 24 s).
   - When a Wi-Fi update starts, the heater and pump are switched off (`ArduinoOTA.onStart`), because the main loop does not run during the update. If the update fails, the loop resumes and the controls take over again.
   - Uploads are refused while the brew switch is on: the connection is dropped at once, so the upload cannot stop the loop during a shot. Uploads work as before otherwise.
10. **Version 1 web addresses removed (2026-12-02):** `/getValues`, `/adjust?var=`, `/getConfig`, `/saveConfig`, `/temp`, `/pressure` and the old file and theme routes are gone. The touchscreen and the pages use `/api/...`. A version 1 `config.json` is still read.
11. **Pressure profiles (2026-12-03):** with a profile selected, its steps run instead of pre-infusion, bloom and extraction, and its own temperature and stop weight are used (`profile.cpp`, and `runProfile` in `shot.cpp`). With Classic selected nothing changes, which `shot_vs_prototype` still checks. Selecting, saving or deleting a profile is refused while a shot is running; a running shot works from its own copy of the profile.

**Prototype quirks (decided 2026-12-03):**
- Pause was overwritten by the control loop during a shot, so it never worked. The screen's Pause Pump button is now a Profiles button. The `pumpPause`/`pumpResume` commands were removed once the web page was rebuilt (2026-12-03).
- The brew temperature +/- now does nothing while steaming (it used to drop the target into the brew range).
- The pump power in `/api/status` is what the pump is actually driven at (`pump::appliedPower`): 0 between shots, when paused and during an overpressure cut. It no longer follows the pressure buttons or keeps its last value between shots.

## 6. Error codes (all errors are 2 long beeps, then N short)

| Code | Name | Machine does | Clears |
| --- | --- | --- | --- |
| E1 | No pressure | Stops the shot | Brew switch off |
| E2 | Pressure stuck high during a shot (sensor or solenoid) | Stops the shot | Brew switch off |
| E3 | No temperature reading | Heater off | Valid for 5 s |
| E4 | No Wi-Fi (not used since V2.2.0: the machine starts its own network instead, H8) | - | - |
| E5 | No SD card | Defaults, sounds once | Next start |
| E6 | Over-temperature (170 °C) | Heater locked off | Power cycle |
| E7 | Heater not heating | Heater locked off | Power cycle |
| E8 | Maximum shot time (90 s) | Stops the shot and releases the valve | Brew switch off |
| E9 | Update failed | Keeps running | Sounds once |
| E10 | Problem with the scale (would not zero, or stopped answering) | Pump waits; the screen offers Continue with shot (no weight stop) | Brew switch off, or Continue |

Since 2026-12-03 every error beeps once when raised (no 10 s repeats).

**Heads-ups** (N short, then one long): H1 Bluetooth scale lost, H2 scale failed the zero check (not used since 2026-12-03, replaced by E10), H3 scale reading not believable, H4 load cell not responding, H5 settings backup used, H6 settings reset to defaults, H7 memory low (since V2.1.2: the machine carries on; send the developer a screenshot of the Defaults page footer), H8 running its own Wi-Fi (since V2.2.0: it could not join your Wi-Fi, or lost it, so it started "Discreet Coffee"; everything still works). **Good news** (short only): 1 SD found, 2 Wi-Fi connected, 3 Bluetooth scale connected, 4 steam ready (numbers changed by Skorch 2026-12-02).

## 7. Test results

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
| `whole_firmware_scenario_1` to `_6` | The real `setup()` and `loop()` on fake hardware: normal boot, no card (E5), no Wi-Fi (E4), damaged settings (H5, H6), a whole load cell shot to the weight stop, and E3 |
| `memory_watch` | H7 sounds once when the lowest free memory drops under 20 KB or any task's spare stack under 0.5 KB, never while memory is healthy, and only once per power-on (added 2026-12-04) |
| `web_page_scripts` | The real page scripts run against the real JSON the firmware produces |

Last run: **25 suites passed, 0 failed** on 2026-12-16 (the audit branch, with ArduinoJson 7.4.3 in the tests from now on; `REVIEW_REPORT.md`). Before that: 23 on 2026-12-09 (V2.2.0; `wifi_mode` added, and the whole-firmware scenario for no Wi-Fi now checks the own network, H8, the retry, the question and switching back). Before that: 22 on 2026-12-04 (V2.1.2; `memory_watch` added) (see `test_results.txt`). The `profiles` suite was added on 2026-12-03, and `web_api` and `web_page_scripts` check the version number and memory readings since V2.1.1.

Two problems the tests found and that are fixed: settings recovery wrote a truncated file (the JSON library was editing the text in place); and the hold state from one shot leaked into the next.

The tests run in WSL on Skorch's PC (command in CLAUDE.md).

### On the machine (`docs/machine_test_checklist.html`)

Built with ESP32 core 2.0.17 and the prototype's libraries. V2.1.2: flash 1,208,449 bytes (92% of the 1.2 MB app slot), globals 77,848 bytes (first V2 build: 1,193,853 and 61,320; prototype: 1,172,605 and 61,072). Flashed by USB on 2026-12-01, updated over Wi-Fi since.

| Test | Date | Result | Notes |
| --- | --- | --- | --- |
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

## 8. Not verified, and where to look first

- **Compiling for the board.** The Bluetooth (NimBLE), update (ArduinoOTA), web server upload and streaming, mDNS and HX711 code was checked only against stand-ins. Expect to fix small compile differences.
- **Memory.** Task stack sizes are unchanged from the prototype. Since V2.1.1 the status reports the free heap, the lowest it has been, and the spare stack of the main loop and both tasks (shown at the bottom of Defaults and Tuning). First reading, idle with no Bluetooth scale: 71 KB free, lowest 42 KB; spare stack loop 4.8 KB, scale 5.0 KB, load cell 3.2 KB. Still to read after real shots with the Bluetooth scale connected.
- **Loop speed.** The brew-off debounce counts loop passes. Check the serial line `Loop: N passes/s` (every 10 s) against the prototype. If the new loop is much faster, raise `kBrewSwitchOffPasses`.
- **E1 and group flushes.** Running the pump with no portafilter stops the flush with E1 after 4 seconds (on purpose). With no portafilter the shower screen still reads about 1 bar, so the limit is 1.8 bar, or half the target if lower. Check a real shot is never stopped by it.
- **The 170 °C limit** sits above the 165 °C steam thermostat. The thermostat acts first. A steam target of 150 plus an offset of 15 is 165.
- **The tuning numbers** (config.h, marked TUNE): hold times, 5 s lockout, 3 s zero window, flow limit, 3 readings, fault thresholds, beep timings.
- **SD card rename.** The safe save relies on rename working on your card.
- **The old web pages** against the new firmware.

## 9. Interfaces

**Standard (new):** `GET /api/status`, `GET /api/profiles`, `GET`/`POST`/`DELETE /api/profile?name=`, `POST /api/profiles/select` (layout and rules in `profile.h` and `web_api.h`), `POST /api/adjust`, `POST /api/command`, `GET` and `POST /api/config`, `GET /api/limits`, `POST /api/calibrate`, `GET /api/calibration`, `GET /api/alerts` (errors active now and the last 8 events, for pop-ups; see `web_api.h`), `GET /api/files`, `DELETE /api/files?name=`, `POST /upload`, `POST /api/files/upload`, `POST /api/predict` (V2.3.0); the theme routes were removed in V2.3.0. Changes need POST with a JSON body. Fault codes are not in the data feed (your decision).

**Old (version 1) addresses:** removed on 2026-12-02 (`/getValues`, `/adjust?var=&val=`, `/getConfig`, `/saveConfig`, `/temp`, `/pressure`, `/listFiles`, `/delete`, `/applyTheme`, `/getCurrentTheme`). The touchscreen uses the standard ones.

## 10. To-do list

Kept up to date as work is done. Finished items move to the decision log (section 4) and the test log (section 7).

**Testing**
1. ~~Run the host-side tests~~: all 21 suites passed on 2026-12-03 in WSL. The first run found one real bug (the profile list kept pointers to a reused name buffer; harmless on the device, whose ArduinoJson 7 copies, but now copied explicitly) and three out-of-date tests (steam ready is 4 beeps since the renumbering, a pump check I broke, and a missing include).
2. Checklist (`docs/machine_test_checklist.html`, rewritten 2026-12-03): everything not marked done. A6 (build stamps), B1 to B4 and B6 to B9 (shots, pump power, E2, pop-ups), P1 to P9 (profile shots), S1 to S9 (screen pages and limits), C (steam, including +/- ignored while steaming), D1 to D6, E, G. D7 (calibration) passed 2026-12-03. The machine is kept at 30 C during development, so set it to 93 C for these.
3. E2 on a real shot: ~~no E2 during a profile shot~~ (passed 2026-12-04). Still to check: E2 if the pressure stays at 12 bar 2 s into a shot.
4. ~~Read the memory line by hand~~: replaced 2026-12-04 by the memory watch (V2.1.2, Skorch's idea). The machine sounds heads-up H7 "Memory low" once per power-on when the lowest free memory is under 20 KB or any task has under 0.5 KB spare stack (limits in `config.h`, TUNE), and asks for a screenshot of the Defaults footer. Flashed 2026-12-04: started cleanly, no H7 (72 KB free, lowest 63 KB, spare stack loop 4.9 KB, scale 5.1 KB, load cell 3.3 KB). Skorch will report if H7 ever sounds.
4a. ~~A real shot with a pressure profile~~: passed 2026-12-04 at 93 C, ramps followed, no E2. Original note: (the machine side is built and its addresses were checked on the machine on 2026-12-03, but no profile shot has been pulled yet). Watch how the pump follows ramps: it trims power in small steps, so a fast ramp may lag (tuning in `config.h`).

**Machine**
5. ~~A firmware build stamp in `/api/status` and the web page footer~~: `built` in `/api/status`, shown on the screen and at the bottom of the web page's Defaults and Tuning pages (2026-12-03).
6. ~~The prototype quirks~~: decided 2026-12-03 (section 5).
7. ~~H2 during group flushes~~: solved by flush mode (2026-12-03).
7a. ~~**Profile ramps after an early end**~~: fixed 2026-12-03 (Skorch's go-ahead). The next ramp now starts from wherever the cut-short ramp's line had got to; a step that runs its full time hands on its own pressure as before. Tests: `shot_test.cpp`, "a ramp cut short carries on" (fails on the old code). Original note: When a step ends early on its "until" pressure or weight, the next ramp starts from that step's set pressure, not from where the pressure had got to. Example: a ramp 3 to 9 bar over 10 s ends at 5 s (about 6 bar); a following ramp starts from 9 bar, so the pump jumps first. Fix: start the next ramp from the target the cut-short step had reached (`stepEndBar` in `shot.cpp`). None of the profiles on the machine hit this today.
7b. ~~Host tests for the new scale rules~~: rewritten and passing (2026-12-03).
7c. ~~Rebuild the web page to mirror the screen~~: done 2026-12-03 (`sdcard/index.html`, `app.js`, `app.css`). The screen's four pages (Brew, Controls, Defaults with Tuning, Profiles with the editor), flush mode and the E10 Continue button, laid out for a phone held upright (tabs at the bottom). The Wi-Fi and Files pages are unchanged and linked from Defaults. The old dashboard files (`dashboard.js`, `gauge_view.js`, `chart_view.js`, `theme_vars.js`, `chart.js`, `gauge.min.js`) are no longer used; themes only affect the old pages. Checked against a stand-in machine in phone-sized screenshots and by the page tests, not yet on the real machine or a phone.
7d. ~~Retire the `pumpPause` and `pumpResume` commands~~: removed 2026-12-03 (Skorch's go-ahead). `pump::pause()` stays: a Wi-Fi update uses it to stop the pump.

**Screen** (Screen_Discreet repository)
8. ~~A load cell calibrate screen~~: done (the Defaults page calibration card, 400 g).
9. ~~Match the screen's limits to `/api/limits`~~: done (read from the machine, with built-in fallbacks). Original note: (it allows Kp to 500, steam to 170, offset to -30 and weight offset to 20).
10. ~~Pressure profiles on the screen~~: done, and the screen was checked on the machine on 2026-12-04. Original note: the Profiles page (list, select, edit with a graph and step cards, templates), the Brew page line "Profile  <name>" (tap to open Profiles, step during a shot; this replaces the broken "Profile" line), and the Controls tiles a profile overrides greyed out.

**Pressure sensor** (talked through 2026-12-05, nothing built)
15. Check the sensor against a portafilter pressure gauge (0 to 16 bar): 0.0 bar when depressurised, then about 3, 6, 9 and 11 bar (not 12: the reading tops out there, and the ESP32 input is least accurate near the top). Set the OPV to about 11 to 11.5 bar with the same gauge, so a blind-basket run shows the OPV as a flat line the sensor can see. Find the sensor's rated range: if it goes above 12 bar, the cap is the wiring or `kPressureFullScaleBar`, not the sensor.

**Fresh install from the website** (added 2026-12-05)
16. **Machine part done 2026-12-09:** Skorch flashed `Discreet_V2.2.1_full_flash_at_0x0.bin` onto a new ESP32 (CH340, ESP32-D0WD-V3) on a Discreet board with esptool-js, and it worked. Lessons now in the Install page and README, with his screenshots (`docs/images/flash_*.png`): it connected at **115200** (921600 failed; BOOT was not needed, so the guides give BOOT only as the fix for "Failed to connect"); the Flash Address starts as 0x1000 and must be changed to **0x0** (the likely cause of his first, silent attempt; not confirmed); tick Erase all; press EN after Disconnect. `tools/test_firmware/Blink_Test_full_flash_at_0x0.bin` in the workspace (2 beeps, LED on GPIO2 blinks) is a quick check of the upload path. **Still to do:** the screen's fresh install, when Skorch gets his new screen (add screenshots to the screen README if its steps differ). Original task: On Skorch's spare ESP32 DevKit, follow only the Install page (discreetcoffee.co.uk/install): flash `Discreet_V2.1.2_full_flash_at_0x0.bin` at 0x0 with esptool-js in Chrome or Edge, unzip the SD card files, start it. Expect 2 short beeps then 1 (or E codes for missing sensors: a bare board raises E3, and E5 without a card; since V2.2.0 no Wi-Fi means its own network "Discreet Coffee", silently when none is set, H8 when it cannot join). Note any step that is unclear and fix the page. The downloaded file was checked byte-for-byte against the build on 2026-12-05.

**Own Wi-Fi** (V2.2.0 machine, V1.3.0 screen; flashed 9 Dec, not tested on the hardware yet)
17. Test on the machine and screen: (a) machine on your Wi-Fi as normal: nothing new shows; (b) wrong Wi-Fi password in config.json (or router off) and restart: H8 after about 10 s, "Discreet Coffee" appears, the screen joins it and shows the amber box; a phone on it opens 192.168.4.1; (c) router back on: within a minute or two the screen and web page ask "Your Wi-Fi is back"; STAY keeps it, SWITCH BACK closes "Discreet Coffee" and the screen follows to your Wi-Fi; (d) router off while running: own network after 10 s (H8); (e) no Wi-Fi in config.json: own network at once, no beep. Watch: the SD card while the own network starts at runtime (the card has failed before when Wi-Fi started with it running, which is why start-up releases it first), and whether the screen drops off "Discreet Coffee" for a moment each minute when the machine retries your Wi-Fi. Done 2026-12-09: all worked.
18. **Done 2026-12-09: Skorch tested (a) wrong password, (b) right password and (d) restart; all worked.** (Released 2026-12-09 as v2.2.1 / screen v1.3.1; the SD card config.json now ships with the Wi-Fi empty, so a fresh machine starts its own network quietly.) Test V2.2.1 with screen V1.3.1 (MACHINE WI-FI): (a) no Wi-Fi in config.json, machine and screen on "Discreet Coffee" (top bar "Discreet AP"); Defaults, WI-FI, MACHINE WI-FI, pick your network, wrong password: "couldn't join", still on Discreet Coffee; (b) right password: "joined", about 15 s later "Discreet Coffee" disappears and both are on your Wi-Fi (config.json now has it); (c) from your Wi-Fi, set a network that doesn't exist: after 20 s the machine starts "Discreet Coffee" and the screen follows; (d) restart the machine afterwards: it joins the saved network.

19. **Screen V1.3.2** (built and pushed 2026-12-09, flashed to Skorch's screen the same day, not tested yet): test with no Wi-Fi saved on the screen and the machine switched on after it: Wi-Fi setup opens after 30 s, and once the machine starts "Discreet Coffee" it closes by itself within about 15 s and the screen shows Discreet AP. Also check that it stays open when you tap a network first.

**Predicted weight** (written 2026-12-11 while Skorch was flying; not committed, flashed or tested)
20. Measure, then finish: (a) flash V2.3.0 (`tools/test_round_V2.3.0/` in the workspace: the machine and screen .bin files, the 7 changed card files in `sdcard_upload/`, and `WHAT_TO_TEST.md`; built 2026-12-11); (b) at 93 C with a full tank, open discreet.local/flowtest.html: the flow test, fully automatic (Skorch, 2026-12-11): portafilter out, an empty 1 litre jug on the load cell, ARM, brew switch on and left on; it runs powers 100, 120, 130 ... 200, 220, 255 for 10 s each with 10 s for the drips between (about 4 minutes, about half a litre), then says All done; run it twice; (c) Skorch's plan once the flow table is in: remove the flow test, keep the shot logging, pull 10 shots, and Claude tunes the stall pressure and the puck's water from the logs; (d) DOWNLOAD the results and the `shotlog_N.csv` files from the card and give them to Claude: `node tools/predict_fit.js flowtest_results.csv shotlog_*.csv` (workspace) prints the numbers for `config.h` section 14; (e) set them, `kPredictReady = true`, and check with the scale switched off (Bluetooth off, load cell unplugged) how close the shots land; (f) once happy: delete `flow_lab.*`, its two lines (`web_server.cpp`, `Discreet_V2.0.ino`), `flowtest.html`, `flowtest_page.js`, the flow_test_TEMPORARY suite and `config.h`'s flow test constants; list the change in section 5 and update shot_vs_prototype (it will then differ: no scale fitted now stops on predicted weight); update the beep cheat sheet and checklist (H1, H3, H4 and E10 texts), the READMEs and the website.
21. Screen V1.4.0 (built 2026-12-11, not flashed): the weight tile's ON/OFF switch, PREDICT and WEIGHT OFF labels, and CONTINUE WITH PREDICT on E10 once the machine says so. Needs machine V2.3.0 for the switch (older machines: the switch shows ON and does nothing).
22. **Storing the numbers for other users** (Skorch, 2026-12-11): Skorch's measured numbers become the built-in defaults in `config.h`, so everyone gets them with the firmware. Proposed on top (not built, ask first): a `predict.json` on the SD card that, when present, replaces them, so a builder whose pump or OPV differs can use their own (or shared) numbers without a new firmware.
23. **Tank refill warning** (Skorch's idea, 2026-12-11, once predicted weight is dialled in; not built, ask first): the machine already adds up the water the pump moves (`predict::pumpedG()`), so it can keep a running total across shots and flushes (saved, so a restart does not lose it). A tank size setting (for example 1.6 litres, filled to the line) and a warning after, say, 1.3 litres: "Check the water tank". A TANK REFILLED button on the screen and web page sets it back to zero. Open questions: hot water and steam (the pump may run outside a shot; does the machine see it?), water the OPV sends back to the tank (counts as pumped but never leaves), and how close the count is over a whole tank.
24. **Tuning predicted weight by the user** (Skorch, 2026-12-11; built in V2.3.0, web page only, not tested on the machine): for builders with no Bluetooth scale and a kitchen scale. Tuning page: TUNE PREDICT switch (setting `predictTune`, off by default: Skorch chose "only when switched on") and PREDICT TRIM g (`predictTrimG`, -20 to 20). With the switch on, after a shot that stopped on predicted weight a card asks what the cup weighed, starting at the target and showing "x g too much / too little" as it changes (Skorch chose both on one card). SAVE sends `POST /api/predict`; half the difference goes into the trim (Skorch's choice; `config::kPredictTuneShare`); answers over 30 g off are refused. The trim is added to every predicted weight. Not yet: the screen card (needs a screen go-ahead), and the shot must reach its weight (a shot stopped by the brew switch is not asked about).
25. **Overnight audit, 2026-12-16** (branch `audit/optimisation-2026-12-15`, not merged; nothing flashed): read `REVIEW_REPORT.md` (and the screen's), then (a) answer the ten safety questions in its section 7 (the loop watchdog S1, the update password S2 and the Wi-Fi password exposure S3 first); (b) say whether any builder still uses ArduinoJson 6: if not, D-104 option A renames the 60 old-style calls (0 warnings, same code on the device); (c) if happy, merge the branch into `dev`, flash, and check on the machine: an unplugged thermocouple and a stuck-low reading both give E3 with the heater off (MC-01), and the heater goes off while a big file uploads (MN-04); (d) once merged, list MC-01 and MN-04 in section 5 if the prototype behaved differently.
25a. **Logged hot shots** (V2.3.1, `/api/flowtest` log, files `shotlog_N.csv` on the card): 18 Dec shots 1-2 (35.4 s / 31.6 s, 23 / 19 s above 7 bar, pumped 98.3 / 87.5 g for 36.4 g), 19 Dec shots 3-4 (42.4 s / 39.2 s, 32 / 29 s above 7 bar; all four brewed at about 8.8 bar, the log's avgBar includes pre-infusion and the 3 s tail, so ignore it, pumped 117.6 / 110.4 g for 36.6 / 36.1 g). Fitting all four: stall 11.1 bar, retain 38.8 g, but rms 6.8 g, and the 18 Dec shots come out 9-15 g low: one stall + retain pair does not fit both days. "Pumped" is itself an estimate (open flow, measured with no puck, scaled by pressure), so the pressure scaling is the weak part. Skorch's idea: the first shot after a rest refills drained pipes (pumped before the first drip: 40.8 vs 29.0 g on 18 Dec, 50.7 vs 48.4 g on 19 Dec). Weighing the tank was dropped (Skorch, 19 Dec: too much of a pain): instead, logging is left on and every shot is kept, to fit from more and more varied shots. 20 Dec shots 5-6 (shot 5 first after an 18 h rest; 26.8 s / 31.6 s, 15 / 22 s above 7 bar, pumped 83.9 / 96.6 g for 37.0 / 36.8 g). Pumped when the cup first reads 2 g: 44.7, 36.4, 58.4, 52.7, 32.6, 30.4 g for shots 1-6, so the rested shot 5 needed no extra water: the rest idea is not supported. The drip point follows shot speed instead (slow shots 3-4 push far more water first). Fit over all six: stall 11.1 bar, retain 37.5 g, rms 6.3 g; it is right for the slow shots and 8-13 g low for every faster shot (1, 2, 5, 6), so a fixed "retained" amount is the wrong shape. Strong trend over all six (rms 1.1 g): pumped minus cup = 14.6 g + 2.05 g per second above 7 bar. So about 2 g/s at full pressure never reaches the cup: either the over-pressure valve bleeding back to the tank or the pumped estimate counting too much at high pressure (cannot tell which without measuring). Skorch, 20 Dec: the OPV never opens during a shot (shots peak below 10 bar, the OPV is 12), so it is the pumped estimate counting too much at high pressure. A next model could subtract this instead of a fixed amount, but needs testing first. `kPredictReady` stays false.

**Heater** (talked through 2026-12-19, nothing built)
26. **Proportional heater control, to test later** (Skorch, 2026-12-19). Idea from a fellow builder's version 1 changes: a 2 s window, the heater on for the PID's share of it (0 to 100%, 20 ms steps = 1%), instead of fully on at output 127 and above. Skorch sees a very steady temperature at idle, but the heater switches on and off during a shot, where the PID output is hovering around 127. Downsides: the PID gains (set for the 127 switch) will need re-tuning hot, the heater switches up to every 2 s (possible light flicker), the heater light blinks. About 30 lines in `temperature.cpp`; E3, E6, E7, updates, uploads and the loop guard must still cut it at once, mid-window. The section 4 decision ("No") stands until Skorch tests it.
27. **Shelved ideas from the same builder's list** (2026-12-19, nothing built; ask Skorch before any): (a) average the last 4 thermocouple readings (the MAX6675 steps in 0.25 C); (b) a pressure offset setting (bar taken off every reading, not below 0): less needed, as V2 shows no pressure without AC at the dimmer; (c) pin the Wi-Fi update callback port (espota) so one firewall rule covers it; (d) PID autotune, only after item 26; (e) browser caching of the SD card's JS/CSS (24 h), careful: an uploaded page could stay stale.
28. **OPV test, V2.3.2 (Skorch, 2026-12-20), to run.** Is the pressure sensor right? A third tool on `flowtest.html` (`flow_lab`, TEMPORARY): blind basket, the pump at one power (default 120), the pressure logged 20 times a second. The pump stops when the reading goes flat with the pump on (the OPV opened below the sensor's top: the sensor reads low by 12 minus that), or once the sensor reads its top (one beep) when the rise fitted from 6 to 10.5 bar says 13 bar (at most 1.5 s on, before E2 at 2 s), or after 20 s; two beeps. WATER SEEN / NO WATER buttons time and answer whether the OPV opened. Logging carries on 20 s with the pump off (does it hold?), then `/opvtest_N.csv`. One run per ARM; E2 untouched; normal shots unchanged. Caveats: the sensor cannot read above 12 bar (`kPressureFullScaleBar`), and the ESP32's input squashes readings near its top, so readings over about 11 bar are doubtful. Flashed over Wi-Fi 20 Dec, page files uploaded and checked byte for byte; 26/26 suites pass (8 new OPV cases), flash 1,240,337 (94%).

**Sharing**
11. ~~A "V2 is here" link on the old Discreet repository's README.~~ Done 2026-12-04, with the website link.
12. ~~The `.bin` files as a GitHub Release~~: V2.1.2 published 2026-12-05 (full flash, app and SD card zip), first as a pre-release, then the same day as the **stable release** (Skorch: "draw a line in the sand"). The README, the screen's README and Release V1.1.1, and the website's Install page all say so. The website box on the three repos (not v1) is set to discreetcoffee.co.uk. Future releases: `gh release create` (the GitHub tool is signed in on the PC).
14. ~~Graph gaps mid-shot~~: none seen (2026-12-04). ~~Web page on a laptop and a tablet~~: works (2026-12-04).
13. Dropped 2026-12-10: builders install the libraries manually (the READMEs and the website say so).
