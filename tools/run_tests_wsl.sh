#!/bin/bash
# Runs all the host tests (about 10 minutes) in WSL, with the workspace's ArduinoJson 7.4.3.
# From PowerShell:  wsl bash -l /mnt/c/<path to this repo>/tools/run_tests_wsl.sh
# From WSL:         bash tools/run_tests_wsl.sh
# Result in tests/test_results.txt; the last line must be "== 28 suites passed, 0 failed ==".
REPO="$(cd "$(dirname "$0")/.." && pwd)"
export ARDUINOJSON="${ARDUINOJSON:-$REPO/../../libraries/discreet_libraries/ArduinoJson/src}"
cd "$REPO" && bash tests/run_all.sh > tests/test_results.txt 2>&1
tail -n 1 tests/test_results.txt
