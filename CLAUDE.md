# Discreet V2: project context for Claude Code

Read this first, then `HANDOVER.md` (where things stand) and `TODO.md` (the to-do list) in this folder.

## What this project is

Firmware for **Discreet**, a controller for a Gaggia Classic espresso machine, built by Skorch (the owner, who is not a professional embedded developer, so explain things in plain English).

It runs on an **ESP32 DevKit (ESP-WROOM-32)** and does:
- PID heater control (thermocouple in, solid state relay out)
- A pressure-profiled pump (mains dimmer, pressure sensor 0 to 3.3 V)
- A weight stop using a Bluetooth scale or an HX711 load cell, with a relay that releases pressure
- A web interface served from an SD card, and updates over Wi-Fi
- Beeps that say how serious it is, with the code on the screens

It is a **mains-powered appliance** (heater, pump, solenoid). Safety behaviour matters more than features.

A separate **touchscreen** (Waveshare ESP32-S3 7B) talks to this machine over Wi-Fi, through the `/api/...` addresses. It is its own repository (Discreet-Coffee/Screen_Discreet). Never change it from here, and never share files or libraries with it.

## Where things are (this repository: Discreet-Coffee/Discreet_v2.0)

The libraries are not in this repository, and are not shared as a zip (Skorch can't, 2026-12-10): builders install them manually (versions in README.md).

Module map (details in HANDOVER.md, "Firmware files"): `loop_guard` (heater and pump off if the loop freezes, 2026-12-18), `own_network.h` (what the own network may not see); constants (`pins.h`, `config.h`, `settings_table.h`, `types.h`); storage and settings; `buzzer`, `faults`; `temperature`, `steam_watch` (is the steam valve open, V2.4.2), `pressure`, `pump`, `valve`; `load_cell`, `shown_weight` (the weight as the displays show it, V2.4.8), `ble_scale`, `scale`, `predict` (predicted weight, V2.3.0), `flow_lab` (its calibration: the pump test, test shots, predict.json), `tank` (the water left, counted from the pump, 2026-12-23); `opv_check`, `install_test` (the test for a new machine, V2.3.13); `shot`, `profile`, `control`, `machine_status`; `network`, `wifi_mode` (its own Wi-Fi, V2.2.0), `web_server`, `web_api`, `web_files`, `web_reply.h` (the shared JSON reply helpers, 2026-12-22); `memory_watch` (H7).

## Current status (be honest about this)

- Versions, what is flashed and what is tested: HANDOVER.md (status) and TESTING.md (test results). Together with TODO.md and DECISIONS.md they are the record; keep them current.
- Builds for the ESP32 with core 2.0.17 and the prototype's library versions (README.md). Flash 65% of the 1.9 MB app slot (V2.4.0's layout, Minimal SPIFFS). **A machine only ever updated over Wi-Fi still has 1.25 MB slots:** once the app is over 1,310,720 bytes it refuses the update (E9), so say in the release notes that it needs one USB flash.
- Host-side tests run in WSL on this PC (last run: `tests/test_results.txt`). How to run them from Windows: `wsl bash -lc "cd /mnt/c/.../GIT/Discreet_V2.0 && ARDUINOJSON=/mnt/c/.../libraries/discreet_libraries/ArduinoJson/src bash tests/run_all.sh"` (ArduinoJson 7.4.3, the firmware's own copy, since 2026-12-16).
- Do not say the firmware "works". Say what was tested and what was not.

## Rules for working here

1. **V2 is the reference now (decided 2026-12-02).** The prototype no longer is. `shot_vs_prototype` (V2's shot code against a copy of the prototype loop) currently shows **0 differences** and stays as a record of how V2 differs from version 1. A change that makes it differ is allowed only once Skorch has approved it. Then list it in DECISIONS.md ("Where behaviour differs from the prototype") and update the test to expect it. Never change the test to hide an unintended difference.
2. **Ask before changing behaviour.** Skorch makes the decisions (the decision log is DECISIONS.md). Do not add features, remove limits or faults, or change timings and defaults without asking. Tuning constants live in `config.h` (marked TUNE) and defaults and limits in `settings_table.h`.
3. **Never weaken safety.** Do not remove or relax: the heater over-temperature lock (E6, 170 C), the heater-not-heating check (E7), the pump cut on overpressure, the relay and heater being off at start-up, the heater and pump off during updates, no uploads during a shot, or the safe settings save. If a test fails, fix the cause. Do not loosen the test.
4. **Only the standard `/api/...` addresses.** The version 1 addresses (`web_legacy.cpp`) were removed on 2026-12-02, once Skorch had checked the updated touchscreen. Do not bring them back. Old settings key names must still be read: Skorch chose to keep them for builders upgrading from version 1.
5. **Naming standard.** Files `lower_snake_case`; types `PascalCase`; functions and variables `camelCase`; constants `kPascalCase`; units in names (`Ms`, `C`, `Bar`, `G`); one namespace per module; JSON names `camelCase`. Header comments say what a module does in plain English.
6. **Surgical changes.** Small, one-purpose edits. Explain what you changed and why in plain English. Show test results, not just claims.
7. **Do not use the 64-bit test host's results as proof for the ESP32 in memory-sensitive places** (JSON buffer sizes, stack sizes). The ESP32 is 32-bit. The device uses ArduinoJson 7.4.3, where the JSON capacity limits are not enforced; since 2026-12-16 the tests use the same 7.4.3, and since 2026-12-18 the code uses the version 7 style of call (`JsonDocument`, `doc["k"].to<JsonObject>()`), so ArduinoJson 6 no longer compiles it (0 warnings; Skorch, D-104 option A).
   A trap the tests don't see: a button's command runs in the middle of a pass of the main loop, when `millis()` is already a little past the `now` that pass goes
   by, so `now - then` wraps round to a huge number. Take the time from the next `update(nowMs)` instead, or compare signed (steam_watch, flow_lab, opv_check, 2026-12-27).
8. **The licence is non-commercial** (PolyForm Noncommercial 1.0.0, Skorch, 2026-12-23, from V2.4.0). Never call the project open source, and
   never add a library or code under the GPL: it could not be shared under these terms. New libraries go in THIRD_PARTY_LICENSES.md.
9. **No secrets in the repository.** `config.json` on the card holds the Wi-Fi password in plain text (a decision, see DECISIONS.md). `.gitignore` blocks every `config.json` except the two placeholder templates (`sdcard/` and `builds/sdcard_ready/`). Never put real credentials in those.

## How to run the tests

Needs Linux (or WSL), g++, node, and ArduinoJson 7.4.3, the firmware's own version (the workspace copy in `libraries/discreet_libraries/ArduinoJson` works from WSL; since 2026-12-16, before that 6.21.5):

```
ARDUINOJSON=/path/to/ArduinoJson/src bash tests/run_all.sh
```

Expect `34 suites passed, 0 failed` (`shown_weight` added 2026-12-28, `steaming` and an eighth whole-firmware run added 2026-12-27, `real_shots`, `tank` and a seventh whole-firmware start-up added 2026-12-23, `install_test` added 2026-12-22, `loop_guard` added 2026-12-18, `profiles` added 2026-12-03, `memory_watch` 2026-12-04, `wifi_mode` 2026-12-09, `predicted_weight` and `predict_calibration` (was flow_test_TEMPORARY) 2026-12-11, `opv_check` 2026-12-20). The test stand-ins are in `tests/env_modules`, `tests/env_storage` and `tests/env_web`.

## Branches and commits (Skorch, 2026-12-21)

- `main` = the last public release (what builders get). `dev` = all work in progress: commit
  here. When the dev work is finished and released, dev is merged into main. A short-lived
  branch only for an experiment that might be thrown away. On GitHub, main, dev and the `v*`
  tags cannot be deleted or force-pushed (rulesets), so history is never lost.
- Commit subjects: a flashed version is "V2.x.y: what it does" (screen "V1.x.y: ..."); anything
  else is "fix: / feat: / docs: / test: / chore: what it does". Every code change has a body
  saying why and how it was tested.

## Every version: changelog, commit, tag (Skorch, 2026-12-21)

Each flashed version gets an entry in CHANGELOG.md (what changed, why, tested, what was not
tested, web files changed, the screen version it needs), one commit named "V2.x.y: ..." and an
annotated tag `v2.x.y` on it, pushed with the branch. So any version can be found again to
track a bug down.

## Open items

- The to-do list is TODO.md. Keep it up to date as work is done.

## Quirks that are kept on purpose (do not "fix" without asking)

- The pressure reads 0 whenever the brew switch is off or the valve is released (`shot::pressureReadable`), whatever
  the boiler holds. The sensor is on the boiler side: pressure only leaves when the valve opens into an emptied
  group. Never tell anyone a reading of 0 means it is safe to open.
- (Changed 2026-12-03, Skorch's decisions: brew temperature buttons are ignored while
  steaming, the pump power shown is the real drive, and the screen's Pause button is gone.)
- The brew switch off detection counts 100 loop passes (plus a 10 ms minimum).
- The scale rules (2026-12-03) apply to both the load cell and the Bluetooth scale (DECISIONS.md, "Where behaviour differs from the prototype", item 2).
- A group flush with no portafilter stops with E1 after 4 s, unless flush mode is on (the screen's FLUSH button, 2026-12-03).

## Error code reference

The beep only says how serious it is (Skorch, 2026-12-23, `Beep` in types.h): 2 long = an error, 2 short = look at the screen (heads-ups, and whenever the pump waits for an answer), 1 short = just so you know. The code and what to do are on the screens.

Errors: two long beeps. E1 no pressure, E2 about 12 bar from the start of a shot: a blind basket left in, the solenoid or the sensor (later in a shot it is not an error, Skorch 2026-12-23), E3 no temperature reading, E4 no Wi-Fi (unused since V2.2.0: own network and H8 instead), E5 no SD card, E6 over-temperature, E7 heater not heating, E8 maximum shot time, E9 update failed, E10 problem with the scale (pump waits; the screen offers Continue). Errors beep once (since 2026-12-03).
Heads-ups: two short. H1 Bluetooth scale lost, H2 scale failed the zero check (unused since 2026-12-03), H3 scale reading not believable, H4 load cell not responding, H5 settings backup used, H6 settings reset to defaults, H7 memory low (V2.1.2, `memory_watch`: once per power-on when the lowest free memory is under 20 KB or any task has under 0.5 KB spare stack; the machine carries on), H8 running its own Wi-Fi "Discreet Coffee" (V2.2.0: couldn't join your Wi-Fi at start-up or lost it for 10 s; no beep when no Wi-Fi is set at all), H9 brew switch on at start-up (V2.3.17: the pump waits until it has been off once).
Good news: one short, but two for 5 to 8. 1 SD found, 2 Wi-Fi connected, 3 Bluetooth scale connected, 4 steam ready, 5 Maintenance: the pump is waiting for an answer (V2.3.13), 6 the water may be low: the pump is waiting (V2.4.0), 7 steaming finished, now flush, 8 the brew switch went on while steam is on, so the pump stays off, 9 steam switched off, nobody steamed for 10 minutes (7 to 9: V2.4.2).
