#!/bin/bash
# Builds the firmware files for sharing, into builds/:
#   Discreet_V2_full_flash_at_0x0.bin  everything in one file, for a first install over USB
#                                       (web flasher or esptool, written at address 0x0)
#   Discreet_V2_app.bin                 the program only, for updates (Wi-Fi update, or USB at 0x10000)
#
# Uses ESP32 core 2.0.17 (the dimmer library fails on newer cores), installed in
# .arduino-cli/ so the Arduino IDE's own core is untouched. Core 2.0.x fails on long
# Windows paths, so the build runs on drive X: (mapped to .arduino-cli) and the
# libraries are read through drive Y: (mapped to discreet_libraries/; the screen
# project's libraries are in screen_libraries/ and are never used here). This also keeps personal
# folder names out of the .bin file. Both mappings disappear on restart; the script
# makes them again.
#
# Run from Git Bash:  bash build_release.sh
set -e
WS="$(cd "$(dirname "$0")" && pwd)"
CLI="/c/Users/$USERNAME/AppData/Local/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
[ -d /x/data ] || powershell -NoProfile -Command "subst X: '$(cygpath -w "$WS/.arduino-cli")'"
if [ ! -d /y/PID ]; then   # Y: missing, or left pointing somewhere else: map it again
  powershell -NoProfile -Command "subst Y: /D 2>\$null; subst Y: '$(cygpath -w "$WS/discreet_libraries")'"
fi
T=/x/data/packages/esp32
E=$T/tools/esptool_py/4.5.1/esptool.exe

SKETCH=Discreet_V2.0   # the sketch folder, and the .ino inside it, share this name
mkdir -p "/x/s/$SKETCH" /x/b "$WS/builds"
cp -f "$WS/$SKETCH"/*.ino "$WS/$SKETCH"/*.cpp "$WS/$SKETCH"/*.h "/x/s/$SKETCH/"

"$CLI" --config-file X:/short.yaml compile --clean --fqbn esp32:esp32:esp32 \
  --libraries Y:/ --build-path X:/b "X:/s/$SKETCH"

cp "/x/b/$SKETCH.ino.bin" "$WS/builds/Discreet_V2_app.bin"
"$E" --chip esp32 merge_bin -o "$WS/builds/Discreet_V2_full_flash_at_0x0.bin" \
  --flash_mode dio --flash_freq 80m --flash_size 4MB \
  0x1000 "/x/b/$SKETCH.ino.bootloader.bin" \
  0x8000 "/x/b/$SKETCH.ino.partitions.bin" \
  0xe000 "$T/hardware/esp32/2.0.17/tools/partitions/boot_app0.bin" \
  0x10000 "/x/b/$SKETCH.ino.bin"

if grep -aq "Users" "$WS/builds/Discreet_V2_full_flash_at_0x0.bin"; then
  echo "WARNING: a personal folder path is inside the .bin file"; exit 1
fi
echo "Done: builds/Discreet_V2_full_flash_at_0x0.bin and builds/Discreet_V2_app.bin"
