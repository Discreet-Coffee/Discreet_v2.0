# Building, testing and flashing (the maintainer's setup)

Builders only need the README (flash a release from the browser, or build in the Arduino IDE).
This page is the exact recipe used to make each version, so any tagged version can be rebuilt
on a new PC: `git checkout v2.3.11`, then the steps below.

## Folder layout

The scripts expect this layout (the "workspace"); nothing in it is shared with the screen:

```
<workspace>/
  GIT/Discreet_V2.0/               this repository
  .arduino-cli/                    ESP32 core 2.0.17, kept apart from the Arduino IDE's own core
  libraries/discreet_libraries/    the libraries, at the versions in README.md
```

## One-off setup (Windows, Git Bash)

1. Install the Arduino IDE (its arduino-cli is used: `AppData/Local/Programs/Arduino IDE/.../arduino-cli.exe`).
2. Make `<workspace>/.arduino-cli/arduino-cli.yaml`:
   ```
   board_manager:
     additional_urls:
       - https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   directories:
     data: <workspace>/.arduino-cli/data
     downloads: <workspace>/.arduino-cli/staging
     user: <workspace>/.arduino-cli/user
   ```
   and `<workspace>/.arduino-cli/short.yaml` (the same, through drive X:):
   ```
   directories:
     data: X:/data
     downloads: X:/staging
     user: X:/user
   ```
3. `arduino-cli --config-file <workspace>/.arduino-cli/arduino-cli.yaml core install esp32:esp32@2.0.17`
   (2.0.17 only: the dimmer library fails on 3.x).
4. Put the libraries from README.md (exact versions) in `<workspace>/libraries/discreet_libraries/`.
5. For the tests: WSL (Ubuntu) with `g++` and `node` 18 or later.

Core 2.0.x fails on long Windows paths, so the build script maps drive X: to `.arduino-cli` and
Y: to the libraries (`subst`; gone after a restart, the script makes them again). This also keeps
personal folder names out of the .bin file; the script refuses a .bin that contains one.

## Every build

| What | Command (from this repository) | Result |
|---|---|---|
| Firmware | `bash tools/build_firmware.sh` (Git Bash) | `builds/Discreet_V2_app.bin`, `builds/Discreet_V2_full_flash_at_0x0.bin`, web pages copied to `builds/sdcard_ready/` |
| All tests (about 10 min) | `wsl bash -l /mnt/c/<path>/tools/run_tests_wsl.sh` | `tests/test_results.txt`, last line `== 28 suites passed, 0 failed ==` |
| One test suite | `wsl bash -l /mnt/c/<path>/tools/run_one_suite_wsl.sh web_api` | its failing checks |
| Watch a shot live | `bash tools/watch_machine.sh out.csv 900 <machine address>` | a line per poll: state, pump, pressure, weight, logging, restarts |

## Flashing over Wi-Fi

The machine must be idle (`/api/status`: `shotState` "idle", `brewSwitchOn` false). Use espota
from Waveshare's esp32-XIP 3.1.1 package (the 2.0.17 one did not get through):

```
espota.exe -i <machine address> -I <this PC's address> -a <update password, config.h kOtaPassword> -f builds/Discreet_V2_app.bin -r
```

Find the addresses with `arp -a`. "No response" is usually a Windows firewall pop-up on the PC:
accept it and try again. Upload changed web pages separately:
`curl -F "upload=@app.js;filename=app.js" http://<machine>/api/files/upload` (never `config.json`).
After a flash, learning (LOG SHOTS) and the other settings are kept on the card.

## Every flashed version

See CLAUDE.md, "Every version": a CHANGELOG.md entry, a "V2.x.y: ..." commit and a `v2.x.y` tag.
