# Discreet Coffee: project context for Claude Code

Read this first. Then read `HANDOVER.md` (the full handover document) in this folder.

## What this project is

Firmware for **Discreet**, a controller for a Gaggia Classic espresso machine, built by Skorch (the owner, who is not a professional embedded developer, so explain things in plain English).

It runs on an **ESP32 DevKit (ESP-WROOM-32)** and does:
- PID heater control (thermocouple in, solid state relay out)
- A pressure-profiled pump (mains dimmer, pressure sensor 0 to 3.3 V)
- A weight stop using a Bluetooth scale or an HX711 load cell, with a relay that releases pressure
- A web interface served from an SD card, and updates over Wi-Fi
- Beep codes for errors

It is a **mains-powered appliance** (heater, pump, solenoid). Safety behaviour matters more than features.

A separate **touchscreen controller** (Waveshare ESP32-S3 7B, 7 inch) talks to this machine over Wi-Fi. Its code is in `Screen_Discreet/`, a separate git repository with its own libraries (`screen_libraries/`) and build. Only change it when Skorch asks for screen work. It still uses the machine's OLD web addresses, which is why they are kept.

## Where things are

```
Discreet_V2.0/             the firmware: Discreet_V2.0.ino plus .h/.cpp modules (one Arduino sketch folder)
Discreet_V2.0/sdcard/      the web pages to copy onto the SD card
Discreet_V2.0/tests/       host-side tests and run_all.sh
Discreet_V2.0/test_results.txt   the last full test run
discreet_libraries/        the machine firmware's Arduino libraries (zipped and shared with other builders)
build_release.sh           builds the shareable .bin files into builds/ (ESP32 core 2.0.17)
builds/                    the .bin files, and sdcard_ready/ (the card contents, without config.json)
docs/                      printable beep cheat sheet and machine test checklist
HANDOVER.md                the handover document (decisions, differences, test results, risks, next steps)

Screen_Discreet/           NOT part of this firmware: the touchscreen project, its own git repo
screen_libraries/          NOT part of this firmware: the touchscreen's libraries
```

The two projects are ring-fenced. Never use `screen_libraries/` for the machine build or
`discreet_libraries/` for the screen, and never copy files between the two projects.

Module map (details in HANDOVER.md): constants (`pins.h`, `config.h`, `settings_table.h`, `types.h`); storage and settings; `buzzer`, `faults`; `temperature`, `pressure`, `pump`, `valve`; `load_cell`, `ble_scale`, `scale`; `shot`, `control`, `machine_status`; `network`, `web_server`, `web_api`, `web_files`, `web_legacy`.

## Current status (be honest about this)

- The whole firmware was rewritten from a working prototype and **tested on a computer only**, against stand-ins for the Arduino and hardware libraries. 20 test suites pass.
- It has **never been compiled for the real board and never run on the machine.** The Bluetooth (NimBLE), ArduinoOTA, WebServer upload/streaming, mDNS, HX711 and real SD card code were only checked against stand-ins.
- Do not say the firmware "works". Say what was tested and what was not.

## Rules for working here

1. **Behaviour parity.** The rewrite must behave like the prototype except for the listed differences in HANDOVER.md section 5. The test `shot_vs_prototype` compares the new shot code against a copy of the prototype loop and must keep showing **0 differences**. If a change makes it differ on purpose, say so, explain why, and get Skorch's approval before changing the test.
2. **Ask before changing behaviour.** Skorch makes the decisions (the decision log is in HANDOVER.md section 4). Do not add features, remove limits or faults, or change timings and defaults without asking. Tuning constants live in `config.h` (marked TUNE) and defaults and limits in `settings_table.h`.
3. **Never weaken safety.** Do not remove or relax: the heater over-temperature lock (E6, 170 C), the heater-not-heating check (E7), the pump cut on overpressure, the relay being off at start-up, or the safe settings save. If a test fails, fix the cause. Do not loosen the test.
4. **Keep the old web addresses working** (`web_legacy.cpp`) until Skorch confirms the touchscreen has moved to the `/api/...` addresses. Old settings key names must still be read.
5. **Naming standard.** Files `lower_snake_case`; types `PascalCase`; functions and variables `camelCase`; constants `kPascalCase`; units in names (`Ms`, `C`, `Bar`, `G`); one namespace per module; JSON names `camelCase`. Header comments say what a module does in plain English.
6. **Surgical changes.** Small, one-purpose edits. Explain what you changed and why in plain English. Show test results, not just claims.
7. **Do not use the 64-bit test host's results as proof for the ESP32 in memory-sensitive places** (JSON buffer sizes, stack sizes). The ESP32 is 32-bit.
8. **No secrets in files you create.** `config.json` on the card holds the Wi-Fi password in plain text (a decision, see HANDOVER.md). Do not copy real credentials into the repository.

## How to run the tests

Needs g++, node, and ArduinoJson 6.21.5 (the version-6 calls are used):

```
ARDUINOJSON=/path/to/ArduinoJson-6.21.5/src bash Discreet_V2/tests/run_all.sh
```

Binaries are built in a temporary folder (the output folder may not allow running programs). Expect `20 suites passed, 0 failed`. The test stand-ins are in `tests/env_modules`, `tests/env_storage` and `tests/env_web`.

## What to do first

1. Read `HANDOVER.md`. Run the tests and report the result.
2. **Get a real compile for the ESP32.** Set up `arduino-cli` (or PlatformIO) with the ESP32 board package and the same libraries the prototype used, then compile `Discreet_V2/Discreet.ino` and fix compile errors. Libraries (confirm exact names and versions with Skorch, who has them installed in the Arduino IDE): ArduinoJson 6.x, DimmableLight (`dimmable_light.h`), MAX6675 (`max6675.h`), PID_v1, NimBLE-Arduino 2.x (the code uses `NimBLEScanCallbacks`), HX711 (Bogdan Necula). Wi-Fi, WebServer, SD, SPI, ArduinoOTA and ESPmDNS come with the ESP32 package. Use a partition scheme with two app slots.
3. Report the flash and RAM use and the stack sizes of the two tasks (`ble_scale`, `load_cell`) against the prototype.
4. Review the areas that were never tested on hardware (HANDOVER.md section 8) and tell Skorch what to check on the bench.
5. Help write the bench test checklist and compare serial output with his recorded baseline shots.

## Things Skorch has asked for that are still open

- Update the touchscreen firmware separately (POST requests, the `/api/...` addresses, a calibrate screen, limits matched to `/api/limits`). That code is not here. Ask him to provide it.
- Remove `web_legacy.cpp` only after the screen has moved.
- Before release: change `kOtaPassword` in `config.h`, set `kLoopRateReportMs` to 0, and decide how error E1 should treat a group flush with no portafilter.

## Quirks that are kept on purpose (do not "fix" without asking)

- Adjusting brew temperature while in steam mode drops the target into the brew range.
- The pump power shown follows the pressure buttons, and stays at its last value between shots.
- Pause pump is overwritten by the control loop during a shot.
- The brew switch off detection counts 100 loop passes (plus a 10 ms minimum).
- The Bluetooth scale keeps the prototype's behaviour exactly; the new checks apply to the load cell only.

## Error code reference

Errors: two long beeps, then N short. E1 no pressure, E2 pressure sensor fault, E3 no temperature reading, E4 no Wi-Fi, E5 no SD card, E6 over-temperature, E7 heater not heating, E8 maximum shot time, E9 update failed.
Heads-ups: N short, then one long. H1 Bluetooth scale lost, H2 scale failed the zero check, H3 scale reading not believable, H4 load cell not responding, H5 settings backup used, H6 settings reset to defaults.
Good news: short beeps only. 1 SD found, 2 Wi-Fi connected, 3 Bluetooth scale connected, 4 steam ready (numbers changed by Skorch 2026-12-02).
