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

A separate **touchscreen** (Waveshare ESP32-S3 7B) talks to this machine over Wi-Fi. It is its own repository (Discreet-Coffee/Screen_Discreet). Never change it from here, and never share files or libraries with it. It still uses the machine's OLD web addresses, which is why they are kept.

## Where things are (this repository: Discreet-Coffee/Discreet_v2.0)

```
Discreet_V2.0/      the Arduino sketch: Discreet_V2.0.ino plus the .h/.cpp modules. Only firmware code here
sdcard/             the web pages to copy onto the SD card
tests/              host-side tests, run_all.sh, and test_results.txt (the last full run)
builds/             the two .bin files, and sdcard_ready/ (the card contents, with a placeholder config.json)
docs/               printable beep cheat sheet and machine test checklist
HANDOVER.md         decisions, differences from the prototype, test results, risks, next steps
```

The libraries are not in this repository. They are shared as a zip on the Discord (versions in README.md).

Module map (details in HANDOVER.md): constants (`pins.h`, `config.h`, `settings_table.h`, `types.h`); storage and settings; `buzzer`, `faults`; `temperature`, `pressure`, `pump`, `valve`; `load_cell`, `ble_scale`, `scale`; `shot`, `control`, `machine_status`; `network`, `web_server`, `web_api`, `web_files`, `web_legacy`.

## Current status (be honest about this)

- Builds for the ESP32 with core 2.0.17 and the prototype's library versions (README.md). Flash 91% of the 1.2 MB app slot.
- Flashed to Skorch's machine on 2026-12-02: it started, pulled two shots and stopped a shot at 90 s with E8. Bench testing with `docs/machine_test_checklist.html` is in progress.
- The 20 host-side test suites last passed before the safety changes and the good news renumbering (2026-12-01/02). The tests were updated for those changes but have not been run since.
- Do not say the firmware "works". Say what was tested and what was not.

## Rules for working here

1. **V2 is the reference now (decided 2026-12-02).** The prototype no longer is. `shot_vs_prototype` (V2's shot code against a copy of the prototype loop) currently shows **0 differences** and stays as a record of how V2 differs from version 1. A change that makes it differ is allowed only once Skorch has approved it. Then list it in HANDOVER.md section 5 and update the test to expect it. Never change the test to hide an unintended difference.
2. **Ask before changing behaviour.** Skorch makes the decisions (the decision log is in HANDOVER.md section 4). Do not add features, remove limits or faults, or change timings and defaults without asking. Tuning constants live in `config.h` (marked TUNE) and defaults and limits in `settings_table.h`.
3. **Never weaken safety.** Do not remove or relax: the heater over-temperature lock (E6, 170 C), the heater-not-heating check (E7), the pump cut on overpressure, the relay and heater being off at start-up, the heater and pump off during updates, no uploads during a shot, or the safe settings save. If a test fails, fix the cause. Do not loosen the test.
4. **Keep the old web addresses working** (`web_legacy.cpp`) until Skorch confirms the updated touchscreen (on the `/api/...` addresses) works on the machine. Then they are removed (planned). Old settings key names must still be read: Skorch chose to keep them for builders upgrading from version 1.
5. **Naming standard.** Files `lower_snake_case`; types `PascalCase`; functions and variables `camelCase`; constants `kPascalCase`; units in names (`Ms`, `C`, `Bar`, `G`); one namespace per module; JSON names `camelCase`. Header comments say what a module does in plain English.
6. **Surgical changes.** Small, one-purpose edits. Explain what you changed and why in plain English. Show test results, not just claims.
7. **Do not use the 64-bit test host's results as proof for the ESP32 in memory-sensitive places** (JSON buffer sizes, stack sizes). The ESP32 is 32-bit. The device uses ArduinoJson 7.4.3, where the JSON capacity limits are not enforced; the tests use 6.21.5.
8. **No secrets in the repository.** `config.json` on the card holds the Wi-Fi password in plain text (a decision, see HANDOVER.md). `.gitignore` blocks every `config.json` except the two placeholder templates (`sdcard/` and `builds/sdcard_ready/`). Never put real credentials in those.

## How to run the tests

Needs Linux (or WSL), g++, node, and ArduinoJson 6.21.5 (the version-6 calls are used):

```
ARDUINOJSON=/path/to/ArduinoJson-6.21.5/src bash tests/run_all.sh
```

Expect `20 suites passed, 0 failed`. The test stand-ins are in `tests/env_modules`, `tests/env_storage` and `tests/env_web`.

## Open items

- The touchscreen update (POST requests, the `/api/...` addresses, a calibrate screen, limits matched to `/api/limits`) belongs in the screen repository.
- Remove `web_legacy.cpp` only after the screen has moved.
- Measure the stack use of the two tasks (`ble_scale` 6144 bytes, `load_cell` 4096 bytes) and the free heap on the device.

## Quirks that are kept on purpose (do not "fix" without asking)

- Adjusting brew temperature while in steam mode drops the target into the brew range.
- The pump power shown follows the pressure buttons, and stays at its last value between shots.
- Pause pump is overwritten by the control loop during a shot.
- The brew switch off detection counts 100 loop passes (plus a 10 ms minimum).
- The Bluetooth scale keeps the prototype's behaviour exactly; the new checks apply to the load cell only.
- A group flush with no portafilter stops with E1 after 4 s (Skorch's decision).

## Error code reference

Errors: two long beeps, then N short. E1 no pressure, E2 pressure sensor fault, E3 no temperature reading, E4 no Wi-Fi, E5 no SD card, E6 over-temperature, E7 heater not heating, E8 maximum shot time, E9 update failed.
Heads-ups: N short, then one long. H1 Bluetooth scale lost, H2 scale failed the zero check, H3 scale reading not believable, H4 load cell not responding, H5 settings backup used, H6 settings reset to defaults.
Good news: short beeps only. 1 SD found, 2 Wi-Fi connected, 3 Bluetooth scale connected, 4 steam ready.
