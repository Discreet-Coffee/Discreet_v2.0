# Discreet Coffee: Firmware V2 Handover

*Machine firmware and web pages, rewritten from the prototype into separate modules. Read this before you flash anything.*

## Where things stand (2 Jan 2027)

- **Released on 2 January 2027: machine V2.4.16,** with screen V1.5.7 as before. Only change: no H9 in PID only mode. Not flashed to Skorch's machine, which has V2.4.15.
- **Released on 31 December 2026: machine V2.4.15 and screen V1.5.7,** the builds on Skorch's machine and screen. His load cell is steady since its HX711 board runs on the ESP32's 3.3 V (30 December). That wire still has to be soldered.
- **Released on 29 December 2026: machine V2.4.9 and screen V1.5.5,** the builds on Skorch's machine and screen. The web page's new names came after the tag v2.4.9: they are on `main` and in the SD card files.
- **Released on 27 December 2026: machine V2.4.6 and screen V1.5.4** (before that V2.4.0 and V1.5.0, on 24 December). What it holds is in CHANGELOG.md, and what has
  not been tried on a real machine is in TESTING.md.
- **On Skorch's machine and screen since 24 December:** the released builds. V2.4.0 went on by USB after a full wipe on 23 December. The
  new install test has passed every time, with the relay on, and shots stop by themselves on the weight: two with coffee on 25 December (TESTING.md).
- **V2.4.6 and V1.5.4** (27 December, the released files): the machine notices when steaming is over and goes back to brew by itself. Full power all the time in steam mode, and
  only the pressure says when the steam valve is opened and shut. V2.4.1 is in it (25 December: a hand or a spoon on the scale mid-shot no longer ends the shot early).
- **On his machine 28 to 30 December: V2.4.9:** his new board's 5 V relay has its jumper on H, which is a setting now (V2.4.8), and the weight on the screens stands still. His load cell was noisy after the new
  board went in (0.5 g a reading; it was about 0.05), and its HX711 board restarts now and then: TODO.md.
- **After it:** small releases as V2.4.x and V1.5.x. What to do next is in TODO.md: predicted weight stopping real shots, the ideas
  from the Wi-Fi trouble (item 43), and the rest of the review of 22 December, one point at a time (item 41).
- **Tests:** 34 suites, run in WSL on Skorch's PC and on GitHub on every push to `main` or `dev`.
- **Every flashed version:** a CHANGELOG.md entry, a "V2.x.y: ..." commit and a tag (CLAUDE.md).

## The project documents

| File | What is in it |
| --- | --- |
| `HANDOVER.md` | This page: where things stand, what is where, how to build, the error codes, the interfaces |
| `TODO.md` | The to-do list: open items by what they wait for, then everything finished |
| `DECISIONS.md` | Every decision Skorch made, and how V2 differs from the version 1 prototype |
| `TESTING.md` | What the tests prove, what was checked on the machine, and what never was |
| `CHANGELOG.md` | What changed in each version, and how it was tested |
| `HISTORY.md` | The old status paragraphs, newest first |
| `CLAUDE.md` | The rules for working on the code |
| `BUILDING.md` | How to build, test and flash with the tools on Skorch's PC |

Until 2026-12-21 all of this was one HANDOVER.md: its section 1 is now HISTORY.md, sections 4 and 5
DECISIONS.md, 7 and 8 TESTING.md, and 10 TODO.md. Nothing was dropped. Three finished documents left before the release of V2.4.0:
the audit of 2026-12-16 (`docs/REVIEW_REPORT.md`), the tidy-up notes of 2026-12-21 (`docs/CLEANUP-NOTES.md`) and the first test checklist.
Their open ideas are TODO item 44; to read one: `git show aa83d4c:docs/REVIEW_REPORT.md`.

## What is in the repository (Discreet-Coffee/Discreet_v2.0)

| Folder or file | What it is |
| --- | --- |
| `Discreet_V2.0/` | The firmware: `Discreet_V2.0.ino` + 64 `.h` and `.cpp` files, one sketch folder (the folder and the `.ino` must share a name) |
| `sdcard/` | The web pages and styles to copy to the SD card |
| `tests/` | The test harness, `run_all.sh` (needs g++, node and ArduinoJson 7.4.3, the firmware's own version, since 2026-12-16) and `test_results.txt` (the last full run) |
| `builds/` | The ready-to-flash `.bin` files and `sdcard_ready/` (the card contents, with a `config.json` holding placeholder Wi-Fi details, and `profiles/` with three starter profiles) |
| `docs/` | Printable beep cheat sheet, and the pictures |

### Firmware files

| Group | Files | Job |
| --- | --- | --- |
| Constants | `pins.h`, `config.h`, `settings_table.h`, `types.h` | Every pin, timing, threshold, limit and default. Shared names and data structures |
| Storage | `storage`, `settings` | The SD card, safe saving, recovery, and the saved settings |
| Alerts | `buzzer`, `faults` | The three beeps and the error list |
| The machine | `temperature`, `pressure`, `pump`, `valve` | Heater and PID, pressure sensor, pump dimmer, release valve relay |
| Steaming | `steam_watch` | Is the steam valve open, and has it been shut again? Worked out from the boiler pressure (V2.4.4). `temperature` then goes back to brew; `shot` keeps the pump off while steam is on (`shot::setSteamCheck`) |
| Weighing | `load_cell`, `ble_scale`, `scale` | The two scales, the rules for trusting them |
| Predicted weight | `predict`; `flow_lab` | The weight in the cup worked out from the pump (2026-12-11). Its calibration: the pump test, learning (every shot logged, the numbers refitted after each cup weight) and `/predict.json` |
| Water tank | `tank` | How much water is left, counted from what the pump moves since the last TANK REFILLED (2026-12-23). Kept in `/tank.json`. Low: a shot asks first (`shot::setWaterCheck`) |
| Checks | `opv_check`; `install_test` | The pressure sensor against the OPV. The test for a newly built machine: pressure, valve, heater (V2.3.13) |
| The shot | `shot`, `control` | Pre-infusion, bloom, extraction, weight stop. Commands from the buttons. |
| Network | `network`, `web_server`, `web_api`, `web_files` | Wi-Fi and updates, the standard interface (also used by the touchscreen), files |

**Naming standard:** files `lower_snake_case`; types `PascalCase`; functions and variables `camelCase`; constants `kPascalCase`; units in names (`Ms`, `C`, `Bar`, `G`); one namespace per module (`pressure::bar()`); JSON names `camelCase`.

## How to build and install

1. Make a folder `Discreet` and put every file from the firmware list in it.
2. Use the **same libraries as the prototype**: ArduinoJson 7.4.3 (README; version 7 is needed since 2026-12-18: the code uses its style of call, D-104), DimmableLight (`dimmable_light.h`), MAX6675 (`max6675.h`), PID\_v1, NimBLE-Arduino 2.x (the code uses `NimBLEScanCallbacks`), HX711 (Bogdan Necula). The Wi-Fi, WebServer, SD, SPI, ArduinoOTA and ESPmDNS libraries come with the ESP32 board package.
3. Choose the partition scheme **Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)** (since V2.4.0; before, Default 4MB with spiffs). It has two program slots, which updates over Wi-Fi need. Only an upload by USB changes a chip's layout.
4. Copy the contents of `sdcard/` to the card. Updating? Not `config.json`: your own is read as it is (old key names accepted) and is rewritten with the new names on the first save. Files from older versions do no harm; none of the version 1 pages (`chart.js`, `gauge.min.js`, `themes.html`, `Theme-*.css`) are used any more.
5. Version 1 web pages and the version 1 touchscreen firmware do not work with V2: the old addresses were removed on 2026-12-02. Use the pages in `sdcard/` and the updated touchscreen.

## Error codes

Since 2026-12-23 a beep only says how serious it is: 2 long = an error, 2 short = look at the screen (heads-ups, and whenever the pump waits for an answer), 1 short = just so you know. The screens show the code.

| Code | Name | Machine does | Clears |
| --- | --- | --- | --- |
| E1 | No pressure | Stops the shot | Brew switch off |
| E2 | Pressure at about 12 bar from the start of a shot (blind basket left in, solenoid or sensor) | Stops the shot | Brew switch off |
| E3 | No temperature reading | Heater off | Valid for 5 s |
| E4 | No Wi-Fi (not used since V2.2.0: the machine starts its own network instead, H8) | - | - |
| E5 | No SD card | Defaults, sounds once | Next start |
| E6 | Over-temperature (170 °C) | Heater locked off | Power cycle |
| E7 | Heater not heating | Heater locked off | Power cycle |
| E8 | Maximum shot time (90 s) | Stops the shot and releases the valve | Brew switch off |
| E9 | Update failed | Keeps running | Sounds once |
| E10 | Problem with the scale (would not zero, or stopped answering) | Pump waits; the screen offers Continue with shot (no weight stop) | Brew switch off, or Continue |

Since 2026-12-03 every error beeps once when raised (no 10 s repeats).

**Heads-ups** (2 short): H1 Bluetooth scale lost, H2 scale failed the zero check (not used since 2026-12-03, replaced by E10), H3 scale reading not believable, H4 load cell not responding, H5 settings backup used, H6 settings reset to defaults, H7 memory low (since V2.1.2: the machine carries on; send the developer a screenshot of the Defaults page footer), H8 running its own Wi-Fi (since V2.2.0: it could not join your Wi-Fi, or lost it, so it started "Discreet Coffee"; everything still works), H9 brew switch was on at start-up (since V2.3.17: the pump waits until it has been turned off once). **Good news** (1 short; 2 when it needs you: 5 Maintenance and 6 low water, where the pump waits, 7 steaming finished, now flush, and 8 the brew switch went on while steam is on): 1 SD found, 2 Wi-Fi connected, 3 Bluetooth scale connected, 4 steam ready (numbers changed by Skorch 2026-12-02), 9 steam switched off, nobody steamed for 10 minutes (7 to 9 since V2.4.2).

## Interfaces

**Standard (new):** `GET /api/status`, `GET /api/profiles`, `GET`/`POST`/`DELETE /api/profile?name=`, `POST /api/profiles/select` (layout and rules in `profile.h` and `web_api.h`), `POST /api/adjust`, `POST /api/command`, `GET` and `POST /api/config`, `GET /api/limits`, `POST /api/calibrate`, `GET /api/calibration`, `GET /api/alerts` (errors active now and the last 8 events, for pop-ups; see `web_api.h`), `GET /api/files`, `DELETE /api/files?name=`, `POST /upload`, `POST /api/files/upload`, `POST /api/predict` (V2.3.0); the theme routes were removed in V2.3.0. Changes need POST with a JSON body. Fault codes are not in the data feed (your decision).

**Old (version 1) addresses:** removed on 2026-12-02 (`/getValues`, `/adjust?var=&val=`, `/getConfig`, `/saveConfig`, `/temp`, `/pressure`, `/listFiles`, `/delete`, `/applyTheme`, `/getCurrentTheme`). The touchscreen uses the standard ones.
