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

(Written at the end.)

## 2. Baseline vs final metrics

Measured on this PC. Flash and RAM come from the real ESP32 build (core 2.0.17, the same FQBN and
libraries as `tools/build_release.sh`, but built into a scratch folder so `builds/` is untouched),
compiled with all warnings on (`-Wall -Wextra`, which does not change the code produced).

| Metric | Baseline (`pre-audit-2026-12-15`) | Final |
| --- | --- | --- |
| Firmware lines (`Discreet_V2.0/`: .ino, .h, .cpp; 51 files) | 6,702 | (at the end) |
| SD card web page lines (`sdcard/`: .html, .js, .css) | 2,926 | (at the end) |
| Host test code lines (`tests/`) | 2,659 | (at the end) |
| Flash used by the program | 1,228,145 bytes (93% of 1,310,720) | (at the end) |
| RAM used by global variables | 83,832 bytes (25% of 327,680) | (at the end) |
| Compiler warnings in the firmware's own files | 61: 60 are the older ArduinoJson style of call (the host tests use ArduinoJson 6, the device 7), 1 is an always-true comparison in the switched-off loop-speed report (`.ino` line 49) | (at the end) |
| Compiler warnings in libraries and the ESP32 core | 8 (not ours, not changed) | (at the end) |
| Host-side tests (WSL) | 25 suites passed, 0 failed | (at the end) |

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

(Phase 1, in progress.)

## 4. Findings

(Phase 2, in progress.)

## 5. Optimisation changes

(Phase 3, not started.)

## 6. DECISIONS LOG

Format: D-number | repo | file or area | question | option A | option B | option C | recommended
and implemented | commit | how to undo. Machine decisions are numbered from D-101, screen from D-201.

## 7. NEEDS HUMAN DECISION - SAFETY

(None yet.)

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

## 10. Suggested next steps

(Written at the end.)

## 11. How to roll everything back

Nothing on `dev` or `main` was changed, so the simplest way back is: `git switch dev`.
To throw the audit away completely: `git switch dev` then `git branch -D audit/optimisation-2026-12-15`.
To undo one change and keep the rest: on the audit branch, `git revert <commit>` (commits are listed in sections 5 and 6).
To reset the audit branch to the start: `git reset --hard pre-audit-2026-12-15` (only on the audit branch).
