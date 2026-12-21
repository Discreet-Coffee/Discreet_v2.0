# Overnight cleanup, 21-22 Dec 2026 (branch `cleanup-overnight`)

Skorch asked for a tidy-only pass on this repository overnight: behaviour stays exactly the same, and settings,
timings, pins, temperatures and profiles are left alone. Nothing was merged into dev or main, and nothing was
flashed or uploaded to the machine.

- **To keep the cleanup:** merge `cleanup-overnight` into `dev`, or cherry-pick single commits. Then build and flash
  as normal.
- **To drop it:** delete the branch.

The screen and the website were not touched.

## How each step was checked

- **The tests.** All 27 host test suites were run after every group of changes and compared line by line with a run
  from before the cleanup. They were identical every time, apart from the one new page check in the last commit.
- **The API output.** The tests print the `/api/status` and `/api/limits` replies. Each time they matched the saved
  copies; only the build time differs.
- **`shot_vs_prototype`** still shows 0 differences.
- **The ESP32 build.** After every group the firmware was built for the ESP32 (core 2.0.17, the real libraries).
  The build date was fixed, so one build can be compared with the next. Each build compiled with no new warnings.
- **Not tested:**
  - Nothing was run on the machine itself.
  - The web page changes were checked by the page-script tests and by grep, not looked at in a browser.
  - The change to `tools/build_firmware.sh` runs only when a release is built, so it has not run yet.

## What changed (one commit each, oldest first)

1. **One shared set of web reply helpers** (`web_reply.h`). `web_api`, `flow_lab` and `opv_check` each had their
   own copy of "send JSON", "send an error", "send ok" and "read the request body". Every reply is still the same,
   word for word. Saves 1,340 bytes of flash.
2. **Dead firmware code and small repeats removed.** Saves 328 bytes.
   - `faults::update()`, which has been empty since errors stopped repeating (2026-12-03), and the unused
     `kErrorRepeatMs`.
   - In `shot.cpp`, a variable that was set but never read (`s_brewOnMs`).
   - In `flow_lab`, a line whose result was always overwritten.
   - An unused include in `load_cell.cpp`.
   - In `wifi_mode`, the five lines for going back to the home Wi-Fi were written twice. They are now one function,
     `goHome()`.
   - Two identical "write text to a file" helpers are now one, `storage::writeString()`.
   - The predict/shots temp and backup file names are named constants in `config.h`. The text of each name is the
     same.
   - In `web_api`, the Wi-Fi key names now use the settings constants.
   - In the `.ino`, the module list in the header was brought up to date, and `restartReason()` is now called once
     instead of twice.
3. **Unused CSS and two dead lines in the web pages.**
   - About 70 lines of `base.css` and `global.css` that no element on the Config page can match. These are the only
     pages that load those two files.
   - In `app.css`, the unused `.btns3`.
   - In `calibrate_page.js`, the unused `sign()`.
   - In `app.js`, a banner line that the next line overwrote straight away.
4. **The release card folder no longer keeps removed files.**
   - `builds/sdcard_ready` still held `Theme-Gold.css`, `themes.html` and `themes_page.js`, although themes were
     dropped on 2026-12-11. The next release would have shipped them (REVIEW_REPORT item 14).
   - They are removed, and the build script now empties that folder before copying `sdcard/` into it.
5. **Web routes are plain functions instead of lambdas.** The same handlers are called; it saves 664 bytes of
   flash.
6. **One check for refused file names.**
   - `web_files` wrote the "safe name, and not the settings file on the own network" test (S3) twice. It is now
     one function, `refusedName()`.
   - Both uses work exactly as before.
7. **Bug fix (your call): "Last restart" now shows on the web page.**
   - Since V2.3.12 the page was meant to show "Last restart: ..." under the version on the Tuning/PID/Advanced
     tabs. It never did, because the page didn't copy `lastRestart` out of the status.
   - One line in `app.js` fixes it, plus a page check. That check was confirmed to fail without the fix.
   - This is the only commit that changes something you can see. If you would rather not have it, drop that
     commit.
   - Until it is flashed and uploaded, "Last restart" is only in `/api/status` and on the screen.

**Flash used:** 1,258,425 bytes before, 1,256,097 bytes after (2,328 bytes less). RAM is the same.

## Things I was not sure about

- **The changed binary.** Commits 1 and 5 change the compiled code, not just the source. The tests show every reply
  is the same, but the binary is not byte-for-byte the old one. It is worth one normal check on the machine after
  flashing: load the web page, change a setting, pull a shot.
- **The build script (commit 4).** It deletes everything in `builds/sdcard_ready` before copying, including that
  folder's `config.json` template. That template is copied straight back from `sdcard/config.json`, and the two
  are the same file (same git hash).
- **Not done:** merging the 21 copies of the test `CHECK` macro into one shared header. It only touches the tests
  and the gain is small.

## Suggestions for you

These were not done because each one changes behaviour or loop timing, or touches settings, temperature, the pump
or a safety check.

1. **Any settings save drops the machine out of steam mode.** This is the most valuable one.
   - Where: `temperature.cpp`, around line 153. Every save resets the brew target and turns steam off.
   - Saves that have nothing to do with temperature trigger it:
     - choosing a profile;
     - new Wi-Fi details from the screen.
   - The web page works around it by greying out Profiles while steaming. In `web_api` there is also a
     `useBrewDefault()` after a profile select, which the save overwrites in the same pass anyway.
   - Fix: reset the target only when the brew temperature, the offset or the profile really changed.
2. **The tests could run in about half the time.**
   - `tests/run_all.sh` compiles the same source files about 176 times, but only 73 different combinations exist.
     Each one could be compiled once and reused, and the builds could run in parallel.
   - `tools/run_one_suite_wsl.sh` reads the first lines of `run_all.sh`, so the two must be changed together.
3. **About 11 KB of RAM is held for good:**
   - `web_api` keeps its own 6 KB profile text buffer and a 940-byte profile copy, though `profile.cpp` already has
     both;
   - `flow_lab`'s 4 KB `loadShots()` buffer is used only at start-up.

   RAM isn't short today (about 230 KB free), so this can wait.
4. **Replies are built in a way that wastes memory.**
   - When the JSON reply is written into a String, the String grows 31 bytes at a time. The status reply is resized
     about 43 times, 4 or more times a second.
   - A small custom writer would build the same bytes faster.
   - It shortens the loop pass that serves each request, which is why it is not done tonight.
5. **The OPV check turns E2 back on in two places.** `opv_check::update()` does it every loop pass, and the check's
   own end step also does it. It is belt and braces on E2, so keep it unless you want it simplified.
6. **E2 is checked separately in each of the three shot paths.**
   - Where: `shot.cpp` (`runFlush`, `runTest`, `update`).
   - One check before choosing the path would be tidier.
   - It is not identical in a same-pass tie, so it needs your OK.
7. **Three different "outputs off" routines:**
   - an update starting: heater off and pump paused;
   - an upload starting: heater only;
   - the loop guard: both off at once.

   One shared `allOff()` would be clearer, but uploads would then also stop the pump. That is harmless, because
   uploads are refused during a shot, but it is still a change.
8. **`settings.cpp` setters.**
   - The five one-setting setters repeat the same four lines.
   - `isSwitch()` is a hand-kept list that `settings_table.h` could supply.
   - `toJson`'s `legacyKeys` option is now used only by a test. Old key names are still read, as you decided.
9. **The shot's start and end reset the same ten flags in two lists** (`shot.cpp`, `startShot`/`endShot`). One
   `clearRunState()` would stop a future flag being missed. It is left alone because it is the shot code.
10. **Repeated status fields.** `/api/status` has some values twice, for example `predictAsk.targetG` and
    `predictedG`, and `weightOn` at the top and in settings. Check what the screen reads before removing any.
11. **Error messages repeat their limits.** Some messages write the limit as a number ("30 g", "1 to 16", "80 to
    255") instead of taking it from `config.h`. There are also two different "biggest cup weight" limits (500 g in
    `flow_lab`, twice the profile maximum in `web_api`).
12. **The calibrate and OPV pages each copy `api.js`'s request code.** Merging them would change the wording of one
    rare error, shown when an older machine replies with plain text instead of JSON.
13. **The home page asks for the status twice.** The Wi-Fi pop-up code polls `/api/status` every 3 s, although
    `app.js` already polls it 4 times a second. Sharing that reply would make the pop-up appear sooner.

## Possible bugs the reviewers noticed

These were not fixed, apart from item 7 above.

- **`profile::select` when the card write fails.** The new profile is already in use, but the brew target keeps
  the old profile's temperature, because the web handler then skips `useBrewDefault()`.
- **In `tools/watch_machine.sh`, `g()` takes the first match it finds.** Once a shot has been logged,
  `scaleG`/`pumpedG`/`predictedG` come from the oldest logged shot, not from `live`. It also polls `/api/flowtest`,
  the largest reply, every 0.5 s during shots.
- **Learning has two slightly different tests for "is this a real shot?".**
  - One is in `flow_lab` (line 797), the other in `shot.cpp` (line 166).
  - They disagree only if flush mode is switched on while the load cell is holding.
