# Overnight audit: machine firmware (Discreet_v2.0)

Branch `audit/optimisation-2026-12-15`, made from `dev` at `de41513` (V2.3.0 in development).
Safety tag `pre-audit-2026-12-15` marks the starting point. Nothing was pushed, tagged for
release, flashed or uploaded. `dev` and `main` were not changed. The combined summary of both
repos is in `../AUDIT_SUMMARY.md` (the `GIT` folder, outside both repos).

This file is updated as the work goes, so it is current even if the session stops early.

## Answers given before the run (2026-12-15, about 23:58)

1. Start from `dev` and audit from there, including the predicted-weight work, which is written but untested.
2. Ignore v1.7.1 completely. Version 2 only. No v1.8 was found on this PC.
3. Fix obvious safety bugs, and put every one in this report.
4. (No answer given. Default used.) Serial messages stay exactly as they are in normal builds.
5. The web pages stay on the SD card. Nothing is moved into flash, which is too full.
6. `flow_lab` and the predicted-weight code may be reviewed **and edited** (fully untested).
7. The website repo is out of scope.

## 1. TL;DR

- **Nothing was pushed, flashed or released.** All the work is local commits on
  `audit/optimisation-2026-12-15` (made from `dev`). `dev` and `main` are untouched.
- **7 bugs fixed, 3 of them safety-related.** Each has a new test that fails on the old code:
  - a thermocouple reading of exactly 0.0 °C ran the heater flat out (MC-01);
  - the heater kept its state, even steam, while a file uploaded (MN-04);
  - the flow test zeroed the scale with water in the jug, defeating its 900 g limit (MS-02).
- **Tidied:** dead code, out-of-date comments, one warning, and a repeated reply block (-456 bytes
  of flash). The dead-code removals were proven to do the same thing on the chip, instruction by
  instruction.
- **The tests now use ArduinoJson 7.4.3, like the machine.** Before, they silently cut the end off
  the JSON.
- **Numbers:** flash 1,228,145 to 1,227,837 bytes (-308), RAM +8 bytes, warnings 61 to 60.
  25 of 25 test suites pass.
- **No CRITICAL findings** among the 65 (section 4).
- **Your decision is needed (section 7):** no watchdog, plus slow web requests can stall the
  control loop (S1); the update password is public and works on the machine's own open network
  (S2); your home Wi-Fi password can be read over the network (S3).

## 2. Baseline vs final metrics

Measured on this PC. Flash and RAM come from the real ESP32 build (core 2.0.17, the same FQBN and
libraries as `tools/build_release.sh`, but built into a scratch folder so `builds/` is untouched),
compiled with all warnings on (`-Wall -Wextra`, which does not change the code produced).

| Metric | Baseline (`pre-audit-2026-12-15`) | Final |
| --- | --- | --- |
| Firmware lines (`Discreet_V2.0/`: .ino, .h, .cpp; 51 files) | 6,702 | 6,709 (+7: the fixes added 26, the clean-up removed 19) |
| SD card web page lines (`sdcard/`: .html, .js, .css) | 2,926 | 2,926 (unchanged; the `wall.png` picture added, D-109) |
| Host test code lines (`tests/`) | 2,659 | 2,700 (+41: new checks for the fixes) |
| Flash used by the program | 1,228,145 bytes (93% of 1,310,720) | 1,227,837 bytes (93%): -308 (the fixes added 148, the reply helper saved 456) |
| RAM used by global variables | 83,832 bytes (25% of 327,680) | 83,840 bytes (25%): +8 (the upload hook and the flow test's "zeroed" flag) |
| Compiler warnings in the firmware's own files | 61: 60 are the older ArduinoJson style of call (the host tests use ArduinoJson 6, the device 7), 1 is an always-true comparison in the switched-off loop-speed report (`.ino` line 49) | 60, all the older ArduinoJson style of call (kept so version 6 still compiles, D-104); the loop-speed warning is gone (D-105) |
| Compiler warnings in libraries and the ESP32 core | 8 (not ours, not changed) | 8 (unchanged) |
| Host-side tests (WSL) | 25 suites passed, 0 failed | 25 suites passed, 0 failed, now on ArduinoJson 7.4.3 (D-104), with new checks for every fix. The output is line-for-line the same as the recorded run, so `tests/test_results.txt` did not change |

<details><summary>Baseline lines per file</summary>

| File | Lines |
| --- | --- |
| Discreet_V2.0.ino | 117 |
| ble_scale.h | 31 |
| buzzer.h | 62 |
| config.h | 324 |
| control.h | 48 |
| faults.h | 70 |
| flow_lab.h | 46 |
| load_cell.h | 31 |
| machine_status.h | 15 |
| memory_watch.h | 32 |
| network.h | 27 |
| pins.h | 52 |
| predict.h | 61 |
| pressure.h | 28 |
| profile.h | 97 |
| pump.h | 40 |
| scale.h | 89 |
| settings.h | 108 |
| settings_table.h | 160 |
| shot.h | 82 |
| storage.h | 107 |
| temperature.h | 47 |
| types.h | 213 |
| valve.h | 19 |
| web_api.h | 54 |
| web_files.h | 32 |
| web_server.h | 15 |
| wifi_mode.h | 81 |
| ble_scale.cpp | 129 |
| buzzer.cpp | 231 |
| control.cpp | 104 |
| faults.cpp | 224 |
| flow_lab.cpp | 489 |
| load_cell.cpp | 95 |
| machine_status.cpp | 67 |
| memory_watch.cpp | 53 |
| network.cpp | 139 |
| predict.cpp | 70 |
| pressure.cpp | 83 |
| profile.cpp | 270 |
| pump.cpp | 94 |
| scale.cpp | 430 |
| settings.cpp | 340 |
| shot.cpp | 438 |
| storage.cpp | 239 |
| temperature.cpp | 190 |
| valve.cpp | 35 |
| web_api.cpp | 521 |
| web_files.cpp | 174 |
| web_server.cpp | 28 |
| wifi_mode.cpp | 171 |
| sdcard/config.html | 51 |
| sdcard/flowtest.html | 99 |
| sdcard/index.html | 244 |
| sdcard/upload.html | 52 |
| sdcard/alerts.js | 271 |
| sdcard/api.js | 46 |
| sdcard/app.js | 1174 |
| sdcard/config_page.js | 99 |
| sdcard/flowtest_page.js | 119 |
| sdcard/upload_page.js | 109 |
| sdcard/app.css | 424 |
| sdcard/base.css | 205 |
| sdcard/global.css | 33 |

</details>

## 3. Architecture and bird's-eye view

Line numbers in this report are for the starting point (tag `pre-audit-2026-12-15`), unless a
commit is named.

### 3.1 What this code is actually doing (the two-minute version)

- **One main loop does nearly everything.** Arduino's `loop()` runs on core 1, thousands of
  times a second, always in the same order. Each pass it handles Wi-Fi updates, answers **one**
  web request, reads the scale, reads the pressure (every 50 ms during a shot), reads the
  thermocouple and runs the heater PID (every 250 ms), runs the shot and the pump, the
  temporary flow test, the memory watch and the buzzer.
- **Two small background tasks only bring in weight readings.** The load cell (HX711) is read
  on core 0 every 20 ms, and the Bluetooth scale has its own task plus the Bluetooth stack's.
  They publish numbers and the main loop makes every decision. The pump's dimmer library uses
  its own interrupts on the mains zero-cross. No sketch code runs in an interrupt.
- **Heater:** thermocouple (MAX6675), then the PID library (PID_v1), then the solid state relay.
  The relay is switched **on when the PID output is 127 or more**, decided every 250 ms, so it is
  on/off rather than proportional. The protections are:
  - E3, no reading: the heater goes off at once;
  - E6, over 170 °C: locked off until power-off;
  - E7, heater not heating: full output for 5 minutes with under 5 °C of rise, also locked off.
- **Shot:** the brew switch is seen through the dimmer's zero-cross pin. The pump can only fire
  while zero-crosses arrive, so it physically cannot run with the brew switch off. A shot runs
  either Classic (pre-infusion, bloom, extraction) or a pressure profile, with:
  - the scale hold and checks, the weight stop, and the valve release;
  - E1 (no pressure), E2 (pressure sensor stuck) and E8 (90 s limit);
  - flush mode.
- **Web:** a single-threaded web server inside the loop serves the pages from the SD card, and
  the `/api/...` JSON used by the touchscreen and the web page. Settings live in `config.json`
  on the card and are saved safely (a temporary file, then a backup, then the swap).

**The brief's hints, checked against the code:**

| Hint | What the code really has |
| --- | --- |
| Non-blocking buzzer | **Yes.** `buzzer.cpp` steps through patterns by the clock and never waits |
| Watchdog | **No.** The main loop is not watched (MC-02, needs your decision) |
| Basic HTTP auth | **No.** No login anywhere: your decision (HANDOVER section 4, "Login: No") |
| Anti-windup clamping | **Yes.** It comes from the PID library, which clamps its integral to 0..255 |
| EMA derivative filter | **No.** The library's derivative is on the measurement, unfiltered. (The load cell smooths its *weight* with an EMA of 0.2) |
| Integrator reset on brew start | **No** |
| Steam ramp | **No.** Steam switches the target at once (`temperature.cpp:180-183`) |
| PID-only mode | **Yes,** but it only stops shots from starting (`shot.cpp:343`). The heater PID is unchanged |

### 3.2 Module map

```mermaid
flowchart LR
  TC[MAX6675 thermocouple] --> T[temperature: PID, E3 E6 E7]
  T --> HEAT[(heater relay GPIO13)]
  PS[pressure sensor GPIO34] --> P[pressure: E2]
  HX[load cell task, core 0] --> SC[scale: hold, checks, weight stop]
  BLE[Bluetooth scale task] --> SC
  PR[predict: predicted weight] --> SC
  SW[brew switch = zero-cross GPIO19] --> SH[shot: Classic, profile, flush, E1 E8]
  P --> SH
  SC --> SH
  PROF[profile: JSON on SD] --> SH
  FL[flow_lab: TEMPORARY flow test] --> SH
  SH --> PU[pump: dimmer GPIO18] --> PUMP[(pump)]
  SH --> V[valve: relay GPIO27] --> VALVE[(release valve)]
  T --> F[faults: errors, heads-ups, history]
  P --> F
  SH --> F
  SC --> F
  F --> BZ[buzzer GPIO4]
  SET[settings + storage: config.json on SD] --> T
  SET --> SH
  SET --> SC
  MS[machine_status] --> API[web_api: /api/...]
  API --> CTRL[control: commands and adjusts]
  CTRL --> T
  CTRL --> SH
  CTRL --> SC
  API --> WS[web_server]
  WF[web_files: SD pages, uploads] --> WS
  WS --> NET[network + wifi_mode: Wi-Fi, own network, OTA, mDNS]
  NET --> SCREEN[touchscreen and web page]
```

The constants live in `config.h` (timings and thresholds, marked TUNE), `pins.h`,
`settings_table.h` (defaults and limits) and `types.h` (shared enums and structs).

### 3.3 One pass of the main loop, in order (`Discreet_V2.0.ino:102-117`)

1. `now = millis()`, taken once and handed to everything below.
2. `network::update()`: the Wi-Fi update service. It blocks for the whole of an update (about
   30 s), with the heater and pump switched off first. Also the Wi-Fi / own-network rules.
3. `web_server::handleClient()`: **one** web request, run to the end. This includes SD uploads
   and sending files from the card, so a slow upload or a slow phone stalls the loop (MC-03).
4. `scale::update(now)`, then `pressure::update(...)`, then `temperature::update(now)`.
5. `shot::update(now)`: the brew switch, shot logic, pump regulation and valve.
6. `flow_lab::update(now)` (temporary), `faults::update(now)` (now does nothing),
   `memory_watch::update(now)`, `buzzer::update()`, and the loop-speed report (switched off).

`delay()` is only used in `setup()` (start-up waits). There is none in the loop path.

### 3.4 Tasks, interrupts and watchdogs

| Task | Core | Priority | Stack | Does |
| --- | --- | --- | --- | --- |
| Arduino `loopTask` | 1 | 1 | 8 KB | `setup()`, then `loop()`: everything above, including every web handler, OTA and the SD card |
| `loadcell` (`load_cell.cpp:60`) | 0 | 1 | 4 KB | HX711 every 20 ms, smoothing, tare. Publishes `volatile` weight, valid flag and sample count |
| `scale`, Bluetooth (`ble_scale.cpp:113`) | either | 1 | 6 KB | Scan and connect every 500 ms. Weight arrives in the Bluetooth stack's callback |
| System (Wi-Fi, Bluetooth stack, timers) | mostly 0 | high | - | The web server and OTA have no tasks of their own: they run inside `loop()` |

- **Interrupts:** only inside the dimmer library. The zero-cross interrupt is on GPIO19, and a
  timer interrupt fires the thyristor on GPIO18.
- **Watchdogs (ESP32 core 2.0.17 settings):** the task watchdog (5 s, reboots) watches **only
  core 0's idle task**. The main loop on core 1 is never watched: `enableLoopWDT()` is not
  called. The interrupt watchdog and the brownout detector are on. So a crash reboots the
  machine with everything off, but a **hang** inside `loop()` is never caught (MC-02).

### 3.5 What the outputs do at start-up, during updates and when things go wrong

| Situation | Heater relay (GPIO13) | Pump (GPIO18) | Release valve (GPIO27, active low) |
| --- | --- | --- | --- |
| Power-on, before `setup()` | pin not driven (chip default pull-down), so off | the dimmer constructor drives it low: off | not driven. Off if the relay module idles high (depends on the module; not checked) |
| First lines of `setup()` | driven off | off | driven off (high), before `pinMode`, so it never pulses |
| Wi-Fi update (OTA) starts | switched off, then the loop stops for the update | paused | unchanged |
| SD upload or slow page | **keeps its last state for the whole stall** (MC-03) | keeps its last state (uploads are refused during a shot) | unchanged |
| Crash | reboot, so off | off | off |
| **Hang inside `loop()`** | **keeps its last state with no E6 check** (MC-02) | keeps its last state, and only fires while the brew switch is on | unchanged |
| Wi-Fi lost | unaffected: after 10 s the machine starts its own network | unaffected | unaffected |
| Thermocouple open (NaN) | off at once, E3 after 3 reads | - | - |
| Thermocouple data line stuck low (0.0 °C) | was full on until E7 at 5 minutes. **Fixed tonight (MC-01)**: now off at once and E3 | - | - |
| Over 170 °C | E6, locked off until power-off | - | - |
| Solid state relay failed short | **firmware cannot stop it**: only the boiler's own thermostat and fuse can (MC-05) | - | - |

### 3.6 Shared state between tasks

Almost all state is private to its module and is used only by the main loop. Web handlers and
OTA callbacks also run inside the loop, so they cannot race with it. The exceptions are:

| Shared value | Written by | Read by | Protection | Risk |
| --- | --- | --- | --- | --- |
| Load cell weight, valid flag, sample count | load cell task | main loop | `volatile`, each a single 32-bit value | a sample landing between reading the count and the weight is counted twice, so the 3-readings stop can come about 100 ms early (MS-14, rare, from V2.2.1) |
| Bluetooth weight and connected flag | Bluetooth stack / task | main loop | `volatile`, single values | none |
| Bluetooth event (connected or lost) | Bluetooth task | main loop (read, then clear) | none | one slot: an event arriving between the read and the clear is lost (MS-13, practically never) |
| Tare requests | main loop | both scale tasks | `volatile` flags | two requests merge into one: harmless |
| Load cell calibration factor (in settings) | main loop | load cell task | none | a single aligned float, worst case one stale reading. Breaks the "only the main loop" rule in `settings.h:24` (comment only) |
| Buzzer queue, alert history | any | main loop, web API | `portMUX` critical sections | OK |

### 3.7 Memory

- **Flash: 93% of the 1.25 MB program slot.** About 82 KB is left, so new features must be
  small. The web pages are on the SD card, not in flash (your decision tonight).
- **RAM: 83.8 KB of globals (25%).** The free heap is watched at run time (H7 under 20 KB).
  The larger items:
  - `profile.cpp:23` keeps a **6 KB** text buffer all the time, although it is only used while a
    profile is loaded or saved. It could be borrowed from the heap instead: that saves 6 KB, but
    a load would fail when memory is low (suggestion only).
  - Three copies of a profile (936 bytes each, about 2.8 KB). Each has a purpose: the active
    profile, a scratch copy for checking, and the running shot's own copy.
  - The temporary flow test keeps about 5.6 KB (460 log rows, 32 results, 12 shot summaries).
    That goes when `flow_lab` is removed.
- **JSON:** the device uses ArduinoJson 7, where the sizes in `DynamicJsonDocument(N)` are
  ignored: documents grow on the heap as needed and are freed after each request.
- **Stack:** the loop's 8 KB holds small buffers only (the largest is 240 bytes in
  `profile::save`). The memory watch reports the spare stack of all three tasks.

### 3.8 Network, web and storage


- **One web server, inside the control loop.**
  - The core's synchronous `WebServer` on port 80 answers one request per pass of `loop()`
    (`web_server.cpp`).
  - So the web handlers never race with the heater or shot code: they run on the same task, in
    turn.
  - The price: while a request or a file transfer is being handled, the heater, pump, shot and
    fault checks wait. A slow phone can hold the loop for up to 5 s per read (the core's
    timeouts). This is MN-03, and section 7 S1 covers it.
- **24 routes, none with a login (Skorch's decision).**
  - The `/api/...` JSON routes are in `web_api.cpp`.
  - Files on the card are in `web_files.cpp`, plus the temporary `/api/flowtest`.
  - Any other address serves a top-level card file with a safe name.
- **Path traversal: none.** `storage::isSafeFileName` refuses `/`, `\`, `%`, `..` and a
  leading dot before every read, write and delete. Profile names go through the same check.
- **Refused during a shot:** profile save, select and delete, calibration, and file uploads (the
  connection is dropped). Settings and Wi-Fi saves are still accepted (MN-07).
- **Wi-Fi updates (OTA).** ArduinoOTA runs every pass, with the fixed password `discreet` (MN-01).
  When one starts, the heater goes off and the pump pauses. The transfer (about 30 s) then runs
  inside the loop. A failure raises E9.
- **Wi-Fi.**
  - Joining your Wi-Fi at start-up waits up to 10 s, with the heater already off. After joining,
    the address is pinned and the gateway is removed (as in the prototype).
  - If it can't join, or loses your Wi-Fi for 10 s, it starts its own network "Discreet Coffee"
    (H8). It retries yours every 60 s, and asks before switching back.
  - All timers are safe across the 49-day `millis()` rollover.
- **Settings.**
  - There is one table of defaults and limits (`settings_table.h`). A value out of range
    becomes the default, not the limit.
  - Version 1 key names are still read.
  - Saving is the safe save `storage::writeAtomic`: write `config.tmp`, read it back and
    compare, keep the old file as `config.bak`, then rename.
  - At start-up it tries `config.json`, then `config.tmp`, then `config.bak`, then the
    defaults (H5, H6).
  - A counted save (Settings, Wi-Fi, profile choice) also resets the heater target and leaves
    steam mode (MC-07, MN-09).
- **Card wear.** The card is written only when you do something (saves, calibration, profiles,
  uploads, the temporary flow-test logs). There is no NVS or EEPROM use. Wear is negligible.
- **Memory per request.**
  - On the device, ArduinoJson 7 ignores every `StaticJsonDocument<N>` size: all JSON lives on
    the heap and grows as needed.
  - `/api/status` is about 1.3 KB of JSON, built up to 4 times a second for the web page, plus
    the screen's polling. This is the main heap churn. The H7 memory watch is the safety net.
  - Request bodies have no size limit (MN-12).
- **Hard-coded passwords** (flagged, not secrets):
  - the update password `discreet` (`config.h:281`). Its own comment says "TUNE: change for
    release", and it never was;
  - the own-network password `discreetcoffee` (`config.h:287`), public by design and shown on
    the page.

  There are no real Wi-Fi details in any tracked file: both `config.json` templates have an
  empty name and password.

### 3.9 The touchscreen protocol (both repos)

The screen reviewer checked every request against `web_api.cpp`. **Every field name and type
matches**, and so do the command and adjust names (`control.cpp:66-84`) and the profile layout.
The screen polls `/api/status` 4 times a second and `/api/alerts` once a second, each over a new
connection. The fragile points are listed in the screen's report (section 3). The ones that
concern the machine are:

- E2's advice text is 225 characters, and the screen kept 223 of them (SC-04: fixed on the
  screen's audit branch, `b469969`).
- `/api/alerts` has no "machine restarted" marker. The alert numbers start again at 1 on every
  power-on, so the screen can miss a new error that reuses a number it has already dismissed
  (SC-05). A boot id in `/api/alerts` would fix it (a protocol change, so it needs your decision).
- `GET /api/config` returns the home Wi-Fi password in plain text (MN findings, section 4).
- The predicted-weight tuning question (`predictAsk`, `POST /api/predict`) is on the web page
  only, not on the screen (SC-16, feature work).

## 4. Findings

Three reviewers read every line of the firmware and the SD card pages:
- **MC:** core and safety;
- **MN:** network, web and storage;
- **MS:** weight, predicted weight and the flow test.

Every finding was confirmed by reading the code, except those marked *suspected*. The full
notes (failure scenarios and proposed fixes) are summarised here. "Safety" means it could
affect the heater, pump, valve or boiler.

**No CRITICAL findings.** The worst ones were the 0.0 °C thermocouple reading (fixed) and three
things that need your decision: no watchdog on the main loop, the public Wi-Fi update password,
and the home Wi-Fi password being readable over the network.

| ID | Severity | Safety | Where (pre-audit lines) | What is wrong | Status |
| --- | --- | --- | --- | --- | --- |
| MC-01 | HIGH | Y | `temperature.cpp:99`, `config.h:60` | A thermocouple reading of exactly 0.0 °C counted as real. The MAX6675 gives 0.0 when its data line is stuck low (it only gives "no reading" for an open thermocouple). The heater then ran flat out, E6 could never trip, and only E7 stopped it after 5 minutes | **Fixed** `2d935b7` (0.0 is now no reading: heater off, E3) |
| MC-02 | HIGH | Y | `Discreet_V2.0.ino` (no watchdog anywhere) | Nothing watches the main loop. If `loop()` ever hangs with the heater on, the heater stays on with no over-temperature check | **Needs your decision** (section 7) |
| MN-01 | HIGH | Y | `config.h:281`, `network.cpp:107-123` | The Wi-Fi update password is the fixed public word `discreet`. Since V2.2.0 anyone near the machine while it runs its own network (public password) can install any firmware | **Needs your decision** (you chose "Leave" on 2026-12-01, before the own network existed; section 7) |
| MN-02 | HIGH | N | `settings.cpp:175`, `web_api.cpp:141-148`, `web_files.cpp:156-160` | Anyone on the network can read your home Wi-Fi password: `GET /api/config` returns it, and `/config.json` (also `.bak`, `.tmp`) can be downloaded. Since V2.2.0 that includes anyone who joins "Discreet Coffee" | **Needs your decision** (section 7) |
| MC-03 / MN-04 | MEDIUM | Y | `web_files.cpp:110-127` | While a file is uploaded, the main loop is stopped and the heater kept its last state (also in steam mode), with no over-temperature check. A Wi-Fi update already switches the heater off first; an upload did not | **Fixed** `826911c`: the heater is switched off when an upload starts (D-102) |
| MN-03 | MEDIUM | Y | `web_server.cpp`, core `WebServer` | The web server runs inside the control loop. One slow or stalled request can hold the loop for up to 5 s per read, freezing the heater and the pump's overpressure cut in their last state | **Needs your decision** (same fix family as MC-02, section 7) |
| MC-04 | MEDIUM | Y | `shot.cpp:175-186` | Flush mode has no time limit and no E1. Left on, the pump runs until the switch goes off, even with an empty tank | **Needs your decision** (your flush-mode design, section 7) |
| MC-05 | MEDIUM | Y | `temperature.cpp` (design) | A solid state relay that fails short keeps the heater on, and firmware cannot stop it. Only the boiler's own thermostat and fuse can | **Needs your decision** (hardware: keep the thermostat and fuses in series; section 7) |
| MS-01 | MEDIUM | Y | `flow_lab.cpp:61, 388-409` | The temporary flow test can be armed by anyone on the network, never expires, and is not shown in `/api/status`. A forgotten arm turns the next shot into a pump sweep of up to 11 minutes | **Needs your decision** (section 7) |
| MS-02 | MEDIUM | Y | `flow_lab.cpp:140-145` | Carrying on with a sweep zeroed the scale again with water in the jug, defeating the 900 g jug limit (overflow, load cell overloaded) | **Fixed** `78ce99a` |
| MN-05 | MEDIUM | N | `web_api.cpp:104-111`, `web_files.cpp:166-167` | Any web page you visit could control the machine (no CSRF protection): POSTs are accepted with any content type | **Needs your decision** (it would refuse clients that don't send the JSON header) |
| MN-06 | MEDIUM | N | `web_files.cpp:109-139` | Upload failures are reported as "Uploaded". An upload cut off part way leaves a truncated file (for example a broken `app.js`) | Not fixed: not safety; backlog (section 10) |
| MS-03 | MEDIUM | N | `scale.cpp:111`, `predict.cpp:58-61` | When a scale fails mid-shot, predicted weight takes over from a figure clipped at 0. While the model still thinks the puck is soaking, the shot can overshoot by up to the 22 g "puck keeps" figure. Only matters once `kPredictReady` is on | Not fixed: a model choice (decision log) |
| MS-05 | MEDIUM | N | `load_cell.cpp:58`, HX711 library | *Suspected:* with no load cell fitted, the HX711 data pin floats. If it reads low, the machine thinks a load cell is there, so predicted weight would never be used on exactly the machines it is for | **Needs a hardware check**: does a machine with no HX711 print `[scale] load cell found`? |
| MC-06 | LOW | N | `temperature.cpp:120` | The PID library keeps its own 250 ms clock, so after a slow loop pass a heater decision can be skipped (sample time occasionally doubles) | Not fixed: changes the tuning slightly; backlog |
| MC-07 / MN-09 | LOW | N | `profile.cpp:108-115`, `web_api.cpp:183`, `temperature.cpp:55-63` | Choosing a profile or sending Wi-Fi details from the screen counts as a settings save, which ends steam mode and drops the +/- nudge | Not fixed: a behaviour change (safe direction); backlog |
| MC-08 | LOW | Y | `settings_table.h:69-70` | The highest steam setting (150 + offset 15 = 165 °C on the sensor) is only 5 °C under the latched E6 limit, so an overshoot can trip E6 | Not fixed: needs your decision on the limits (backlog) |
| MC-09 | LOW | N | `shot.cpp:68` | A shot starts on a single low sample of the brew switch pin (no debounce). Prototype behaviour, held by `shot_vs_prototype` | Not fixed (prototype behaviour; changing it needs your approval) |
| MC-10 / MN-19 | LOW | N | `network.cpp:107-132` | A Wi-Fi update is accepted during a shot (safe: heater and pump go off, but the shot is lost) | Not fixed: backlog |
| MC-11 | LOW | Y | `shot.cpp:147-148` | *Suspected:* in PID-only mode the pump dimmer keeps whatever power it last had | Not fixed: needs your answer on what PID-only should do with the pump |
| MC-12 | LOW | N | `temperature.cpp:96`, `web_api.cpp:316` | During E3 the status temperature is NaN, sent as `null` | Not fixed: display only |
| MC-13 | LOW | N | `faults.cpp:87-96` | Unreachable code after `return;` in `faults::update()` | **Fixed** `729dffe` |
| MC-14 / MN-26 | LOW | N | comments | Out-of-date comments (old `/adjust` links, repeated error beeps, `flow_test.html`, and others) | Partly fixed `ee8cb5f` (the code comments; the README route list, `index.html:206` and the plain-text password field in `config.html:19` are in the backlog) |
| MC-15 | LOW | N | `pressure.cpp:56-60` | `pressure::begin()` is never called by the firmware (harmless today: it only clears zeros) | Not fixed: harmless |
| MC-16 | LOW | N | `temperature.h:28`, `pressure.h:26`, `config.h:75` | Unused `temperature::sensorC()`, `pressure::rawCount()`, `config::kPumpOff` | **Fixed** `5eaff9e` |
| MC-17 | LOW | N | `temperature.cpp:21-24` | Placeholder PID numbers in the constructor (overwritten in `begin()`) | Not fixed: harmless |
| MC-18 | LOW | N | `temperature.cpp:78-93` | E7 could false-trip during a very long flush (cold water and full heater for 5 min) | Not fixed: linked to MC-04 |
| MN-07 | LOW | Y | `web_api.cpp:150-189` | Settings and Wi-Fi saves are accepted during a shot: an SD write inside the loop mid-shot, and the heater target resets | Not fixed: backlog (a consistency choice) |
| MN-08 | LOW | N | `web_api.cpp:315,397,447`, `tests/env_web/*.json` | The host tests silently cut the end off the status and limits JSON (ArduinoJson 6 sizes on a 64-bit PC), so the page tests use incomplete data | **Fixed** `08b8d63` (the tests now use ArduinoJson 7.4.3, D-104) |
| MN-10 | LOW | N | `settings.cpp:333`, `web_api.cpp:121-125` | `delta` in `/api/adjust` is not limited, so a huge value overflows an `int` (undefined behaviour) | **Fixed** `13f12ef` (D-103) |
| MN-11 | LOW | N | `profile.cpp:224-228` | If the card can't save a profile choice, the profile is used but the temperature is not switched | Not fixed: backlog |
| MN-12 | LOW | N | core `Parsing.cpp` | No size limit on request bodies: a huge POST can exhaust memory and restart the machine | Not fixed: backlog |
| MN-13 | LOW | N | `web_files.cpp:36,46` | No caching headers, so every page open re-sends all the page files through the control loop | Not fixed: backlog |
| MN-14 | LOW | N | `sdcard/alerts.js:189-265` | The main page asks for `/api/status` twice (every 250 ms and every 3 s) | Not fixed: backlog |
| MN-15 | LOW | N | `network.cpp:29-32` | After joining, the address is pinned and the DHCP lease never renewed (as in the prototype) | Not fixed: backlog |
| MN-16 | LOW | N | `network.cpp:43` | The result of starting the own network is not checked | Not fixed: backlog |
| MN-17 | LOW | N | `load_cell.cpp:35-37` | The load cell task reads the calibration factor with no lock (harmless on the ESP32) | Not fixed: harmless |
| MN-18 | LOW | N | `web_api.cpp:176-177, 217-218` | Error messages hard-code numbers, and `/api/predict` gives the wrong reason for a cup weight of 0 or over 200 g | Not fixed: backlog |
| MN-20 | LOW | N | `web_api.cpp:69-71` | Heads-ups H7 (memory low) and H8 (own network) are sent with an empty code, so the pop-up shows no "H7" or "H8" | **Fixed** `2e9d0b7` |
| MN-21 | LOW | N | `sdcard/index.html:12`, `upload.html:9`, `global.css:17` | `wall.png` is used by the pages but is not in `sdcard/` (only in `builds/sdcard_ready/`) | **Fixed** `32a4f8c` (copied into `sdcard/`, D-109) |
| MN-22 | LOW | N | `settings.cpp:205-236` | A card with no `config.json` gives H6 at every start-up until settings are saved once | Not fixed: backlog |
| MN-23 | LOW | N | `settings.cpp:207,217` | A stale `config.tmp` left by a power cut is never cleaned up | Not fixed: backlog |
| MN-24 | LOW | N | `control.cpp:48` | TARE is accepted mid-shot. A tap during extraction turns the weight stop off (H3) and the shot runs to 90 s | Not fixed: needs your decision |
| MN-25 | LOW | N | `network.cpp:125-129` | *Suspected:* mDNS is started twice | Not fixed: hardware check |
| MS-04 | LOW | N | `shot.cpp:380-383` | The tuning question is also asked after shots that switched to predicted weight part way | Not fixed: decision |
| MS-06 | LOW | Y | `flow_lab.cpp:443-450` | The shot log is written 3 s after a shot. If a new shot starts within those 3 s, the write stalls the loop while the pump runs | Not fixed: temporary tool; backlog |
| MS-07 | LOW | N | `flow_lab.cpp:89-93` | With no scale answering, the sweep stayed armed, so every later brew-switch-on did nothing until STOP | **Fixed** `9a9aaa5` |
| MS-08 | LOW | N | `flow_lab.cpp:57` | The sweep can switch scales part way if the Bluetooth scale connects or drops | Not fixed: temporary tool |
| MS-09 | LOW | N | `flow_lab.cpp:394-399` | A refused arm still changed the stored powers | **Fixed** `d7e4c34` |
| MS-10 | LOW | N | `control.cpp:49`, `scale.cpp:372` | E10 Continue passes a time from the web handler that is a few ms in the future, so the 5 s lockout is skipped for one pass | Not fixed: no visible effect today (3 readings are needed, at most 1 can happen); backlog |
| MS-11, MS-12 | LOW | N | `flow_lab.cpp` | Shot logging continues after the shot stops; log numbers stop at 99 | Not fixed: temporary tool |
| MS-13, MS-14 | LOW | N | `ble_scale.cpp:120`, `scale.cpp:81-84` | Small cross-task timing gaps (an event can be lost; a sample counted twice) | Not fixed: practically never; backlog |
| MS-15 | LOW | N | `shot.cpp:282` | A profile's "until weight" reads Bluetooth-if-connected, not the scale chosen for the shot (from V2.2.1) | Not fixed: backlog |
| MS-16 | LOW | N | `machine_status.cpp:35-41` | Between shots the tile would show the last predicted weight | Not fixed: display only, once predicted weight is on |
| MS-17 | LOW | N | `web_api.cpp:217` | A magic 200 g limit for the tuning answer | Not fixed: backlog (with MN-18) |
| MS-18, MS-19 | LOW | N | `flowtest_page.js` | The page polls without waiting for the last answer; cup weights are matched by list position | Not fixed: temporary tool |
| MS-20 | LOW | N | `flow_lab.cpp` | The flow test keeps about 5.6 KB of RAM all the time | Not fixed: goes with the tool |
| MS-21 | LOW | N | `load_cell.cpp:69`, HX711 library | *Suspected:* the boot tare waits forever if the HX711 is unplugged during the first second | Not fixed: hardware check |

The touchscreen's findings (SC-01 to SC-19) are in its own report, `docs/REVIEW_REPORT.md` in the touchscreen repository (Screen_Discreet).

## 5. Optimisation changes

Flash and RAM come from the ESP32 build after each commit (`arduino-cli`, core 2.0.17, the same
settings as the release build). Lines are the sketch lines added and removed by the commit (tests
are counted separately). Warnings are counted on clean builds only (section 2).

**5.1 Safety and correctness fixes (Phase 2)**

| Commit | Finding | What changed | Sketch lines (+/-) | Flash after (bytes) | RAM after (bytes) | How it was checked |
| --- | --- | --- | --- | --- | --- | --- |
| (baseline) | | `pre-audit-2026-12-15` | | 1,228,145 | 83,832 | 25 of 25 test suites passed |
| `2d935b7` | MC-01 | 0.0 °C from the thermocouple counts as no reading | +4 / -3 | 1,228,145 | 83,832 | new `temperature_test` checks fail on the old code, pass now; 25/25 |
| `78ce99a` | MS-02 | the flow test zeroes the scale only once per sweep | +6 / -1 | 1,228,169 | 83,832 | new `flow_lab_test` section fails on the old code; 25/25 |
| `9a9aaa5` | MS-07 | the flow test disarms when no scale answers | +1 / -0 | 1,228,177 | 83,832 | new check fails on the old code; 25/25 |
| `d7e4c34` | MS-09 | a refused flow-test arm leaves the armed sweep unchanged | +3 / -1 | 1,228,217 | 83,832 | new check fails on the old code; 25/25 |
| `826911c` | MN-04 / MC-03 | heater off when a file upload starts | +9 / -0 | 1,228,269 | 83,840 | new `web_files_test` checks; 25/25 |
| `2e9d0b7` | MN-20 | H7 and H8 carry their codes in `/api/alerts` | +4 / -2 | 1,228,285 | 83,840 | new `web_api_test` check fails on the old code; 25/25 |
| `13f12ef` | MN-10 | the `/api/adjust` step is capped at ±1000 | +7 / -1 | 1,228,293 | 83,840 | new `web_api_test` checks fail on the old code; 25/25 |

**5.2 Optimisations (Phase 3)**

Every row was built for the ESP32 and passed all 25 host test suites. "Fingerprint" means:
- both versions were built with the build date and time fixed;
- every part that goes onto the chip was compared byte for byte;
- where they differed, the disassembly was compared, instruction by instruction.

Two builds of the same commit give identical bytes, so a difference is always real.

| Commit | What | Sketch lines (+/-) | Flash after (bytes) | RAM after (bytes) | Warnings | How "same behaviour" was checked |
| --- | --- | --- | --- | --- | --- | --- |
| `729dffe` | Unreachable error-repeat code removed (MC-13): the loop after `return;` in `faults::update()`, `soundsOnce()`, `s_nextRepeatMs` | +2 / -17 | 1,228,293 (same) | 83,840 (same) | 61 | grep: used nowhere else. Fingerprint: the only change on the chip is that `faults::raise()` no longer calls `millis()` once more just to fill the dead timer (the compiler had already dropped the rest). `millis()` only reads the clock |
| `5eaff9e` | Three unused names removed (MC-16): `temperature::sensorC()`, `pressure::rawCount()`, `config::kPumpOff` | +0 / -5 | same | same | 61 | grep: no caller anywhere. Fingerprint: every function at the same address with the same size; the only byte difference is one instruction in `temperature::update()` written in its 3-byte form instead of 2 bytes plus a padding byte (the assembler's alignment) |
| `ee8cb5f` | Five out-of-date comments (MC-14, MN-26) | +11 / -9 | same | same | 61 | Fingerprint: **byte-for-byte identical** |
| `65e07fe` | The switched-off loop-speed report no longer warns (D-105) | +5 / -1 | same | same | **60** | Fingerprint: **byte-for-byte identical** |
| `08b8d63` | Host tests use ArduinoJson 7.4.3, the device's own version (D-104, MN-08); docs updated | +2 / -2 (comments) | same | same | 60 | 25/25 on 7.4.3 with no code change; the status and limits samples are now complete |
| `fc7919b` | One `sendJson()` helper for the JSON replies (F2) | +13 / -18 | **1,227,837 (-456)** | same | 60 | `web_api_test` compares every reply's code and body (passes on ArduinoJson 7.4.3 and 6.21.5); the regenerated status sample is unchanged apart from its time stamp |
| `32a4f8c` | The page icon `wall.png` added to `sdcard/` (MN-21, D-109) | card file only | n/a | n/a | n/a | byte-for-byte copy of `builds/sdcard_ready/wall.png` |

Considered and **not** done (no proof of a gain worth the change, or not provably the same): a logging
macro (D-108: the messages cost 3,940 bytes and are your main diagnostic), sharing the profile buffers
(F1, 7 KB of RAM that is not short), the version 1 key output path (F5, F6), and minifying or moving the
pages (your decision: they stay on the card).

## 6. DECISIONS LOG

Format: D-number | repo | file or area | question | option A | option B | option C | recommended
and implemented | commit | how to undo. Machine decisions are numbered from D-101, screen from D-201.

Each row: the question, three options, which one was recommended and done, the commit, and how to undo it.
To undo one, run `git revert <hash>` on the audit branch. It makes a new commit that takes the change back out;
nothing is lost.

| D | Repo | File or area | Question | Option A | Option B | Option C | Recommended and implemented | Commit | How to undo |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| D-101 | Discreet_V2.0 | `temperature.cpp`, `config.h` (MC-01) | Is a thermocouple reading of exactly 0.0 °C real? | Count 0.0 as "no reading": heater off at once, then E3, as for an unplugged thermocouple | Treat anything under 5 °C as no reading (a cold garage could then show E3) | Leave it: only E7 stops the heater, after 5 minutes at full power | **A** (an obvious safety bug; nothing else changes) | `2d935b7` | `git revert 2d935b7` |
| D-102 | Discreet_V2.0 | `web_files.cpp`, `.ino` (MN-04 / MC-03) | The loop stops while a file uploads, so what should the heater do? | Switch it off when an upload starts, as a Wi-Fi update already does (a hook, so `web_files` stays testable) | Refuse uploads while the heater is on (uploads would rarely work) | Leave it | **A** (mirrors the existing "heater off during updates" rule; only in the safe direction) | `826911c` | `git revert 826911c` |
| D-103 | Discreet_V2.0 | `web_api.cpp` (MN-10) | A huge `delta` in `/api/adjust` overflows an `int` | Cap it at ±1000 in the handler (wider than every range, so every real request gives the same result) | Add in 64 bits inside `settings` and `temperature` (3 places) | Refuse a big delta with 400 (a new error reply) | **A** (one place; identical for every real request) | `13f12ef` | `git revert 13f12ef` |
| D-104 | Discreet_V2.0 | ArduinoJson in the tests and the firmware (MN-08; the 60 warnings) | The tests used ArduinoJson 6.21.5 and the device 7.4.3. Version 6 silently cut the end off the status and limits JSON in the tests. The firmware's version 6 style of call gives 60 "deprecated" warnings on the device | Tests to 7.4.3 **and** rename the 60 calls to the version 7 style: 0 warnings, but a builder with ArduinoJson 6 could no longer compile | Tests to 7.4.3 only. Keep the firmware's style, so 6.21.5 still compiles it (the warnings stay) | Leave both | **B** (the tests now check the device's real library. A is the next step once you confirm nobody builds with version 6: the README says 7.4.3, but HANDOVER's build steps said 6.21.5 until tonight) | `08b8d63` | `git revert 08b8d63` |
| D-105 | Discreet_V2.0 | `Discreet_V2.0.ino:49`, the loop-speed report | The report is switched off (0), and the compiler warns that its time check is "always true" | Keep the switch and write the check so it does not warn (HANDOVER section 8 uses the report for the brew switch debounce check) | Delete the report (your 2026-12-01 decision was "Remove", and it was done by switching it off) | Leave the warning | **A** (byte-for-byte the same firmware) | `65e07fe` | `git revert 65e07fe` |
| D-106 | Discreet_V2.0 | `scale.cpp:111`, `predict.cpp` (MS-03) | When a scale fails mid-shot, predicted weight takes over from a figure clipped at 0, so a shot can overshoot by up to the 22 g the puck keeps | Leave it until the flow-test numbers are in | Count only "water in = water out" from the hand-over | Hybrid: B if the scale had already shown drops, else the model | **Not applied** (recommended: C, once measured). Predicted weight is off (`kPredictReady` false) and every number in it is a placeholder, so no choice can be checked tonight | none | nothing to undo |
| D-107 | Discreet_V2.0 | `control.cpp:49`, `scale.cpp:372` (MS-10) | E10 Continue passes a time a few ms in the future, so a 5 s lockout is skipped for one pass | Pass the loop's own time | Make the age check signed | Leave it | **Not applied** (recommended: A, later). No visible effect today: the lockout needs 3 readings and only 1 can happen in that window | none | nothing to undo |
| D-108 | Discreet_V2.0 | all modules (55 serial messages) | Should the serial messages go through a logging macro that can be compiled out? | A switch (`LOG_*` macros, on by default, so output and binary stay identical); off saves the flash below | Two levels (problems only / everything): saves less than A when on "problems only" | Leave the 55 calls as they are, and record what they cost | **C** (measured: all 55 messages take **3,940 bytes** of flash, 0.3%. The saving only comes by switching off the messages you and builders diagnose with; removing the temporary flow test will free more) | none | nothing to undo |
| D-109 | Discreet_V2.0 | `sdcard/` (MN-21) | The pages use `/wall.png` (icon and background), but it was only ever in `builds/sdcard_ready/`, not in `sdcard/` | Add a copy to `sdcard/` | Remove the references from the pages | Leave it | **A** (a byte-for-byte copy; `builds/` untouched) | `32a4f8c` | `git revert 32a4f8c` |

## 7. NEEDS HUMAN DECISION - SAFETY

None of these were changed. Each needs your decision, and most need a test on the machine afterwards.

**S1. No watchdog on the main loop (MC-02), and the web server can stall it (MN-03).**
- *Today:* a crash reboots the machine with everything off, which is safe. A **hang** is different.
  Everything runs in one loop: a library that never returns, an SD call stuck, or a slow phone
  stalling a page. If it hangs while the heater is on, the heater stays on with no
  over-temperature check. Only the boiler's thermostat and fuse remain. Each slow web request
  can also hold the loop for up to 5 s.
- *Options:*
  - A. `enableLoopWDT()` at the end of `setup()`. The core then reboots the machine if one pass
    of `loop()` takes over 5 s. Pause it during Wi-Fi updates, and feed it while an upload
    arrives. About 5 lines.
  - B. A separate guard task, or a timer, that switches the heater relay and the pump off if the
    loop has not finished a pass for about 1 s. The loop then carries on when it can. About 30
    lines. It covers slow web requests too, without rebooting.
  - C. Leave it as it is.
- *Recommendation:* **B**, or A if you want the smallest change. Either needs a test on the
  machine: Wi-Fi updates, big uploads, a Bluetooth scale connecting, and page loads on weak Wi-Fi.

- **Decided (Skorch, 2026-12-18): B, the guard task.** Built in `accd76f`: `loop_guard` (heater relay
  and pump off after 1 s with no pass of the loop, kept off while it is stuck, no restart). Host
  suite `loop_guard`. Not yet tested on the machine (Wi-Fi update, big upload, scale connecting).

**S2. The Wi-Fi update password is public (MN-01).**
- *Today:* the update password `discreet` is in the public repo (your 2026-12-01 decision was
  "Leave"). That was before V2.2.0, when the machine started running its own open-password
  network "Discreet Coffee". Anyone in radio range while it runs that network can install
  firmware, and a malicious firmware could hold the heater on.
- *Options:*
  - A. A per-machine password, kept in `config.json` (blank = updates off).
  - B. Accept updates only on your home Wi-Fi, never on the machine's own network.
  - C. Accept updates only for 10 minutes after a button press on the screen or web page.
- *Recommendation:* **B** now (small), then A.

- **Decided (Skorch, 2026-12-18): none of these.** Both passwords stay as they are (a forgotten
  per-machine password would mean reflashing by cable). Instead every own-network message (web
  page `5b05adc`, screen `9f25036`) warns that its password is the public default. **The risk
  stays:** anyone who joins "Discreet Coffee" while it runs can still send an update.

**S3. The home Wi-Fi password can be read (MN-02).** This is not about the heater, but it is
your password.
- *Today:* `GET /api/config` sends it in plain text, and `/config.json` can be downloaded by
  anyone on the network. Since V2.2.0 that includes anyone who joins "Discreet Coffee".
- *Recommendation:*
  - Never send the password (send "a password is set" instead).
  - Keep the saved password when a save leaves it out.
  - Refuse to serve or list `config.*` from the card.
  - Change the old Settings page so it does not send the password back.

  The screen is not affected: it never reads it.

- **Decided (Skorch, 2026-12-18): only on the machine's own network** (on the home Wi-Fi it doesn't
  matter). Built in `524f033`: there `/api/config` sends the password blank (a blank save keeps
  it) and `config.json`, `.bak`, `.tmp` are not served, listed or deletable. The Config page
  says so. (The old Settings page this mentions was removed on 2026-12-02.)

**S4. Flush mode has no time limit (MC-04).** Left on, the pump runs as long as the brew switch is
on, also with an empty tank. Recommendation: a cap (for example 60 s), then stop with an
E8-style beep. Your flush design, so your call.

**S5. A solid state relay that fails short (MC-05).** Firmware cannot stop it. E6 only shows the
error. Recommendation: say in the build guide that the boiler's thermostat and thermal fuses
must stay in series with the relay. Optionally add a second, independent cut-off (a relay
dropped by E6).

**S6. The temporary flow test can be armed by anyone and never expires (MS-01).**
Recommendation: forget an arm after 10 minutes. Show "flow test armed" in `/api/status`, so the
screen and page can display it. Optionally stop a power if the pressure passes 2 bar in its
first seconds, which means a portafilter is still in. It goes away with `flow_lab` anyway.

**S7. The highest steam setting is 5 °C under E6 (MC-08).** Steam 150 plus offset 15 means the
sensor aims for 165 °C, and E6 latches at 170 °C. The heater is on/off, so an overshoot can
latch E6 until power-off. Recommendation: cap steam + offset at about 160 when saving.

**S8. PID-only mode and the pump (MC-11, suspected).** In PID-only mode no shot logic runs, and
the pump dimmer keeps whatever power it last had. That is 0 after a restart, but it can be the
last shot's power after a shot. Question: what should PID-only do with the pump (off, full, or
the switch only)? Then set it explicitly.

**S9. TARE during a shot (MN-24).** A TARE tapped during extraction drops the weight more than
5 g below its peak. That turns the weight stop off (H3), and the shot runs to the 90 s limit.
Recommendation: ignore TARE while the brew switch is on, as WEIGHT ON/OFF already is.

**S10. A phantom load cell (MS-05, needs a hardware check).** With no HX711 fitted, its data pin
floats and may look like a load cell. Then predicted weight is never used, on exactly the
machines it is for. Check: does a machine with no HX711 print `[scale] load cell found`? If
yes, the fix is `pinMode(16, INPUT_PULLUP)` after the HX711 starts.

## 8. SCOPE QUESTIONS

- v1.7.1 is a tag in the version 1 repo (`GIT/Discreet_v1`). It was not opened or touched, as agreed.
- v1.8 (the SD-card-free variant) was not found anywhere on this PC: not as a folder, branch,
  tag or file in either repo or in the workspace. Nothing was done about it.

## 9. Things I could not verify

- No hardware: nothing was flashed or run on the machine. "Behaviour-identical" claims rest on
  the host-side tests and on reading the code, as stated against each change.
- cppcheck and clang-tidy are not installed, and installing them would need a system-wide
  install (not allowed tonight). Static checking used the real ESP32 compiler with all warnings on
  (`-Wall -Wextra`), plus the address and undefined-behaviour sanitizers that the host tests already use.
- **How "behaviour-identical" was checked**, beyond the tests: a fingerprint build.
  - The firmware is built with its date and time fixed, and every part that goes onto the chip
    is hashed. Two builds of the same commit gave identical bytes, so any difference is real.
  - The comment and loop-speed commits came out byte-for-byte identical.
  - The two dead-code commits were explained instruction by instruction (section 5.2).
  - The reply helper (F2) and the fixes change the code on purpose. They rest on the tests.
- **Not seen on a real machine:**
  - The MAX6675 reading exactly 0.0 °C with its data line stuck low (MC-01) is from how the chip
    reports. It was not reproduced.
  - The heater switching off for uploads (MN-04) was tested against the stand-ins only.
- **The network reviewer's line numbers were re-checked** for every claim used in this report:
  the password in `/api/config`, `/config.json` being served, the update password, and no
  watchdog. Its other line numbers are from the same pre-audit code, but they were not each
  re-checked.
- **The touchscreen has no host tests.** Its changes rest on reading the code and on its builds
  (its own report, section 9).

## 10. Suggested next steps

In order of value. None of these were done tonight. The safety items are in section 7.

**First, your decisions (section 7):** the loop guard or watchdog (S1), the update password
(S2), and the Wi-Fi password exposure (S3). Each is small to build once you choose.

**Quick wins (small, safe, each about 5 to 20 lines):**
1. **ArduinoJson spelling (D-104, option A). Done 2026-12-18 (`2bc6ff8`, Skorch: "go to 7 and see what breaks"): 0 warnings.** If no builder still uses ArduinoJson 6, rename the
   60 old-style calls. It is the same code on the device (the fingerprint build can prove it),
   and the warnings go from 60 to 0. (Not fingerprinted in the end: the build came out 496 bytes
   bigger, so it is not byte-identical; the 26 host suites all pass on 7.4.3.)
2. **MN-07:** refuse settings and Wi-Fi saves during a shot (409, as profiles already do).
3. **MN-09 / MC-07:** saving Wi-Fi details should not end steam mode. Use a setter that saves
   without counting as a settings save, as `setWeightOn` does.
4. **MN-24:** ignore TARE while the brew switch is on (see S9).
5. **MN-06:** report upload failures, and remove the part-written file when an upload is cut
   off. Better still, upload to `name.tmp`, then rename.
6. **MN-18 / MS-17:** build the `/api/predict` and Wi-Fi error messages from the constants, and
   give "cup weight must be 1 to 200 g" its own message.
7. **MN-16:** log it if the own network fails to start.
8. **MN-22, MN-23:** write `config.json` once when the defaults are used, and remove a stale
   `config.tmp`.
9. **MN-14:** the main page asks for `/api/status` twice; let `app.js` feed the Wi-Fi box.
10. **MN-13:** cache headers for `.css`, `.js` and `.png`, so pages load faster and stall the
    loop less.
11. **F1:** share the profile text and scratch buffers between `web_api` and `profile`. That
    frees 7,080 bytes of RAM. RAM is not short (about 240 KB free), so it can wait.
12. **F5, F6:** drop the unused version 1 key *output* path and `LiveSpec::legacyKey`, about
    170 bytes of flash. The version 1 names are still *read*, as you decided.
13. **CSS tidy (F3, F4):** about 75 unused lines in `base.css` and `global.css` (card files
    only).
14. **Release script (workspace `tools/build_release.sh`):** it copies the card files with
    `cp -f` and never deletes. So `builds/sdcard_ready/` still holds the removed theme files
    (`Theme-Gold.css`, `themes.html`, `themes_page.js`), and the next release would ship them.
    Clear the folder first, or list the files explicitly.

**Bigger items:**
- **MN-05 (any web page can press the machine's buttons):** refuse POSTs without
  `Content-Type: application/json`. The screen and the web pages already send it.
- **MN-12:** a size limit for request bodies.
- **MN-15:** keep DHCP after joining (pinning the address can clash once the router's lease
  runs out).
- **MC-06:** let the PID run on the loop's own 250 ms clock. This changes the tuning
  slightly, so test on the machine.
- **MS-03 (D-106):** how predicted weight takes over from a failed scale. Decide it with the
  flow-test numbers.
- **The touchscreen:** see `docs/REVIEW_REPORT.md` in the touchscreen repository (Screen_Discreet) section 10. In particular,
  a "machine restarted" marker in `/api/alerts` (SC-05) needs a small change on both sides.

## 11. How to roll everything back

Nothing on `dev` or `main` was changed, so the simplest way back is: `git switch dev`.
To throw the audit away completely: `git switch dev` then `git branch -D audit/optimisation-2026-12-15`.
To undo one change and keep the rest: on the audit branch, `git revert <commit>` (commits are listed in sections 5 and 6).
To reset the audit branch to the start: `git reset --hard pre-audit-2026-12-15` (only on the audit branch).
