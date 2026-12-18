# Discreet V2: project context for Claude Code

Read this first, then `HANDOVER.md` in this folder.

## What this project is

Firmware for **Discreet**, a controller for a Gaggia Classic espresso machine, built by Skorch (the owner, who is not a professional embedded developer, so explain things in plain English).

It runs on an **ESP32 DevKit (ESP-WROOM-32)** and does:
- PID heater control (thermocouple in, solid state relay out)
- A pressure-profiled pump (mains dimmer, pressure sensor 0 to 3.3 V)
- A weight stop using a Bluetooth scale or an HX711 load cell, with a relay that releases pressure
- A web interface served from an SD card, and updates over Wi-Fi
- Beep codes for errors

It is a **mains-powered appliance** (heater, pump, solenoid). Safety behaviour matters more than features.

A separate **touchscreen** (Waveshare ESP32-S3 7B) talks to this machine over Wi-Fi, through the `/api/...` addresses. It is its own repository (Discreet-Coffee/Screen_Discreet). Never change it from here, and never share files or libraries with it.

## Where things are (this repository: Discreet-Coffee/Discreet_v2.0)

```
Discreet_V2.0/      the Arduino sketch: Discreet_V2.0.ino plus the .h/.cpp modules. Only firmware code here
sdcard/             the web pages to copy onto the SD card
tests/              host-side tests, run_all.sh, and test_results.txt (the last full run)
builds/             the two .bin files, and sdcard_ready/ (the card contents, with a placeholder config.json)
docs/               printable beep cheat sheet and machine test checklist
HANDOVER.md         decisions, differences from the prototype, test results, risks, next steps
```

The libraries are not in this repository, and are not shared as a zip (Skorch can't, 2026-12-10): builders install them manually (versions in README.md).

Module map (details in HANDOVER.md): `loop_guard` (heater and pump off if the loop freezes, 2026-12-18), `own_network.h` (what the own network may not see); constants (`pins.h`, `config.h`, `settings_table.h`, `types.h`); storage and settings; `buzzer`, `faults`; `temperature`, `pressure`, `pump`, `valve`; `load_cell`, `ble_scale`, `scale`, `predict` (predicted weight, V2.3.0), `flow_lab` (TEMPORARY: its measuring tools); `shot`, `profile`, `control`, `machine_status`; `network`, `wifi_mode` (its own Wi-Fi, V2.2.0), `web_server`, `web_api`, `web_files`; `memory_watch` (H7).

## Current status (be honest about this)

- **V2.3.0 (2026-12-11, in development on the `dev` branch: not flashed or tested on the hardware; `main` stays at the released V2.2.1 until Skorch says merge):** predicted weight (`predict.h`), the weight tile's on/off switch (`weightOn`), tuning predicted weight from the cup's real weight (`predictTune`, `POST /api/predict`), and the temporary flow test (`flow_lab.h`, `sdcard/flowtest.html`, results saved to `flowtest.csv`). Placeholder numbers, `kPredictReady` false, so shots behave as V2.2.1 until Skorch's measurements are in (HANDOVER to-do 20).
- **V2.2.1 (2026-12-09, released; MACHINE WI-FI tested by Skorch on his machine and screen, all worked):** MACHINE WI-FI from the screen (`POST /api/wifi`, HANDOVER to-do 18).
- **V2.2.0 (2026-12-09, on Skorch's machine for testing, not released):** the machine's own Wi-Fi "Discreet Coffee" when it has none or can't join yours (`wifi_mode.h`; HANDOVER section 4 and to-do 17). Flash 92%.
- Builds for the ESP32 with core 2.0.17 and the prototype's library versions (README.md). Flash 92% of the 1.2 MB app slot (V2.1.2).
- **V2.1.2 is the stable release (2026-12-05, Skorch's call after many shots on his machine).** Released for other people to test. The bench checklist (`docs/machine_test_checklist.html`) is not finished; carry on with it, and treat reports from other builders as the next source of bugs.
- All 22 host-side test suites passed on 2026-12-04 (WSL on this PC; `tests/test_results.txt`). How to run them from Windows: `wsl bash -lc "cd /mnt/c/.../GIT/Discreet_V2.0 && ARDUINOJSON=/mnt/c/.../libraries/discreet_libraries/ArduinoJson/src bash tests/run_all.sh"` (ArduinoJson 7.4.3, the firmware's own copy, since 2026-12-16).
- Do not say the firmware "works". Say what was tested and what was not.

## Rules for working here

1. **V2 is the reference now (decided 2026-12-02).** The prototype no longer is. `shot_vs_prototype` (V2's shot code against a copy of the prototype loop) currently shows **0 differences** and stays as a record of how V2 differs from version 1. A change that makes it differ is allowed only once Skorch has approved it. Then list it in HANDOVER.md section 5 and update the test to expect it. Never change the test to hide an unintended difference.
2. **Ask before changing behaviour.** Skorch makes the decisions (the decision log is in HANDOVER.md section 4). Do not add features, remove limits or faults, or change timings and defaults without asking. Tuning constants live in `config.h` (marked TUNE) and defaults and limits in `settings_table.h`.
3. **Never weaken safety.** Do not remove or relax: the heater over-temperature lock (E6, 170 C), the heater-not-heating check (E7), the pump cut on overpressure, the relay and heater being off at start-up, the heater and pump off during updates, no uploads during a shot, or the safe settings save. If a test fails, fix the cause. Do not loosen the test.
4. **Only the standard `/api/...` addresses.** The version 1 addresses (`web_legacy.cpp`) were removed on 2026-12-02, once Skorch had checked the updated touchscreen. Do not bring them back. Old settings key names must still be read: Skorch chose to keep them for builders upgrading from version 1.
5. **Naming standard.** Files `lower_snake_case`; types `PascalCase`; functions and variables `camelCase`; constants `kPascalCase`; units in names (`Ms`, `C`, `Bar`, `G`); one namespace per module; JSON names `camelCase`. Header comments say what a module does in plain English.
6. **Surgical changes.** Small, one-purpose edits. Explain what you changed and why in plain English. Show test results, not just claims.
7. **Do not use the 64-bit test host's results as proof for the ESP32 in memory-sensitive places** (JSON buffer sizes, stack sizes). The ESP32 is 32-bit. The device uses ArduinoJson 7.4.3, where the JSON capacity limits are not enforced; since 2026-12-16 the tests use the same 7.4.3, and since 2026-12-18 the code uses the version 7 style of call (`JsonDocument`, `doc["k"].to<JsonObject>()`), so ArduinoJson 6 no longer compiles it (0 warnings; Skorch, D-104 option A).
8. **No secrets in the repository.** `config.json` on the card holds the Wi-Fi password in plain text (a decision, see HANDOVER.md). `.gitignore` blocks every `config.json` except the two placeholder templates (`sdcard/` and `builds/sdcard_ready/`). Never put real credentials in those.

## How to run the tests

Needs Linux (or WSL), g++, node, and ArduinoJson 7.4.3, the firmware's own version (the workspace copy in `libraries/discreet_libraries/ArduinoJson` works from WSL; since 2026-12-16, before that 6.21.5):

```
ARDUINOJSON=/path/to/ArduinoJson/src bash tests/run_all.sh
```

Expect `26 suites passed, 0 failed` (`loop_guard` added 2026-12-18, `profiles` added 2026-12-03, `memory_watch` 2026-12-04, `wifi_mode` 2026-12-09, `predicted_weight` and `flow_test_TEMPORARY` 2026-12-11; delete the second with `flow_lab`). The test stand-ins are in `tests/env_modules`, `tests/env_storage` and `tests/env_web`.

## Open items

- The to-do list is HANDOVER.md section 10. Keep it up to date as work is done.

## Quirks that are kept on purpose (do not "fix" without asking)

- (Changed 2026-12-03, Skorch's decisions: brew temperature buttons are ignored while
  steaming, the pump power shown is the real drive, and the screen's Pause button is gone.)
- The brew switch off detection counts 100 loop passes (plus a 10 ms minimum).
- The scale rules (2026-12-03) apply to both the load cell and the Bluetooth scale (HANDOVER section 5, item 2).
- A group flush with no portafilter stops with E1 after 4 s, unless flush mode is on (the screen's FLUSH button, 2026-12-03).

## Error code reference

Errors: two long beeps, then N short. E1 no pressure, E2 pressure sensor fault, E3 no temperature reading, E4 no Wi-Fi (unused since V2.2.0: own network and H8 instead), E5 no SD card, E6 over-temperature, E7 heater not heating, E8 maximum shot time, E9 update failed, E10 problem with the scale (pump waits; the screen offers Continue). Errors beep once (since 2026-12-03).
Heads-ups: N short, then one long. H1 Bluetooth scale lost, H2 scale failed the zero check (unused since 2026-12-03), H3 scale reading not believable, H4 load cell not responding, H5 settings backup used, H6 settings reset to defaults, H7 memory low (V2.1.2, `memory_watch`: once per power-on when the lowest free memory is under 20 KB or any task has under 0.5 KB spare stack; the machine carries on), H8 running its own Wi-Fi "Discreet Coffee" (V2.2.0: couldn't join your Wi-Fi at start-up or lost it for 10 s; no beep when no Wi-Fi is set at all).
Good news: short beeps only. 1 SD found, 2 Wi-Fi connected, 3 Bluetooth scale connected, 4 steam ready.
