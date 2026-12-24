#!/bin/bash
# Builds the Discreet V2 firmware files for sharing, into GIT/Discreet_V2.0/builds/:
#   Discreet_V2_full_flash_at_0x0.bin  everything in one file, for a first install over USB
#                                       (web flasher or esptool, written at address 0x0)
#   Discreet_V2_app.bin                 the program only, for updates (Wi-Fi update, or USB at 0x10000)
# It also copies the web pages from sdcard/ into builds/sdcard_ready/ (emptied first), so that
# folder never falls behind and never keeps a removed file.
#
# Expects the workspace layout in BUILDING.md: this repo in <workspace>/GIT/Discreet_V2.0, the
# toolchain in <workspace>/.arduino-cli and the libraries in <workspace>/libraries/discreet_libraries.
# The chip's layout is "Minimal SPIFFS (1.9MB APP with OTA)" since V2.4.0: 1.9 MB for the program, not 1.25.
# Only the full flash file can put it on a chip; the app file is the same either way.
# Uses ESP32 core 2.0.17 (the dimmer library fails on newer cores), installed in
# .arduino-cli/ so the Arduino IDE's own core is untouched. Core 2.0.x fails on long
# Windows paths, so the build runs on drive X: (mapped to .arduino-cli) and the
# libraries are read through drive Y: (mapped to libraries/discreet_libraries; the
# screen's libraries are never used here). This also keeps personal folder names out
# of the .bin file. Both mappings disappear on restart; the script makes them again.
#
# Run from Git Bash, in the repo:  bash tools/build_firmware.sh
set -e
REPO="$(cd "$(dirname "$0")/.." && pwd)"        # this repository
WS="$(cd "$REPO/../.." && pwd)"                 # the workspace folder around it
SKETCH=Discreet_V2.0                            # the sketch folder and its .ino share this name
CLI="/c/Users/$USERNAME/AppData/Local/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"

[ -d /x/data ] || powershell -NoProfile -Command "subst X: '$(cygpath -w "$WS/.arduino-cli")'"
if [ ! -d /y/PID ]; then   # Y: missing, or left pointing somewhere else: map it again
  powershell -NoProfile -Command "subst Y: /D 2>\$null; subst Y: '$(cygpath -w "$WS/libraries/discreet_libraries")'"
fi
T=/x/data/packages/esp32
E=$T/tools/esptool_py/4.5.1/esptool.exe

mkdir -p "/x/s/$SKETCH" /x/b "$REPO/builds/sdcard_ready"
# a fresh copy of the sketch: old source files first, so a deleted file is never built again
rm -f "/x/s/$SKETCH"/*.ino "/x/s/$SKETCH"/*.cpp "/x/s/$SKETCH"/*.h
cp -f "$REPO/$SKETCH"/*.ino "$REPO/$SKETCH"/*.cpp "$REPO/$SKETCH"/*.h "/x/s/$SKETCH/"

"$CLI" --config-file X:/short.yaml compile --clean --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs \
  --libraries Y:/ --build-path X:/b "X:/s/$SKETCH"

cp "/x/b/$SKETCH.ino.bin" "$REPO/builds/Discreet_V2_app.bin"
"$E" --chip esp32 merge_bin -o "$REPO/builds/Discreet_V2_full_flash_at_0x0.bin" \
  --flash_mode dio --flash_freq 80m --flash_size 4MB \
  0x1000 "/x/b/$SKETCH.ino.bootloader.bin" \
  0x8000 "/x/b/$SKETCH.ino.partitions.bin" \
  0xe000 "$T/hardware/esp32/2.0.17/tools/partitions/boot_app0.bin" \
  0x10000 "/x/b/$SKETCH.ino.bin"
rm -rf "$REPO/builds/sdcard_ready"/*         # emptied first, so a file removed from sdcard/ is not shipped
cp -rf "$REPO/sdcard"/* "$REPO/builds/sdcard_ready/"   # -r: the profiles folder

if grep -aq "Users" "$REPO/builds/Discreet_V2_full_flash_at_0x0.bin"; then
  echo "WARNING: a personal folder path is inside the .bin file"; exit 1
fi
echo "Done: builds/Discreet_V2_full_flash_at_0x0.bin, builds/Discreet_V2_app.bin, builds/sdcard_ready/"
