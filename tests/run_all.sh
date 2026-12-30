#!/bin/bash
# Runs every host-side test: the firmware modules compiled on a computer against stand-ins for the
# Arduino hardware libraries. Needs g++, node, and ArduinoJson 7.4.3, the firmware's own version (set
# ARDUINOJSON to its src folder). Since 2026-12-16; version 6 no longer compiles the code (2026-12-18):
#   ARDUINOJSON=/path/to/ArduinoJson/src ./run_all.sh
HERE="$(cd "$(dirname "$0")" && pwd)"; D="$HERE/../Discreet_V2.0"; M="$HERE/env_modules"; S="$HERE/env_storage"; W="$HERE/env_web"
AJ="${ARDUINOJSON:?set ARDUINOJSON to the ArduinoJson src folder}"; OUT="${TMPDIR:-/tmp}/discreet_tests"; mkdir -p "$OUT"; export ASAN_OPTIONS=detect_leaks=0
CXX="g++ -std=gnu++11 -g -O1 -Wno-misleading-indentation -Wno-unused-variable -Wno-unused-but-set-variable -fsanitize=address,undefined -fno-sanitize-recover=undefined"
pass=0; fail=0
# a suite passes only if it says so AND printed no FAIL line (one was hidden from V2.3.13 to V2.3.15)
suite() { name="$1"; shift; if "$@" > "$OUT/$name.log" 2>&1 && ! grep -q "FAIL" "$OUT/$name.log"; then pass=$((pass+1)); echo "PASS  $name: $(tail -n1 "$OUT/$name.log")"; else fail=$((fail+1)); echo "FAIL  $name"; grep "FAIL" "$OUT/$name.log" | head -5; tail -n5 "$OUT/$name.log"; fi; }
b() { out="$1"; shift; $CXX "$@" -o "$OUT/$out" 2>"$OUT/$out.build" || { fail=$((fail+1)); echo "BUILD FAILED $out"; head -5 "$OUT/$out.build"; return 1; }; }
echo "== building and running =="
b buzzer -I$M -I$D $M/buzzer_test.cpp $D/buzzer.cpp && suite buzzer "$OUT/buzzer"
b faults -I$M -I$D $M/faults_test.cpp $D/faults.cpp $D/buzzer.cpp && suite faults "$OUT/faults"
b hw -I$M -I$D $M/hw_test.cpp $D/valve.cpp $D/pump.cpp $D/pressure.cpp $D/faults.cpp $D/buzzer.cpp && suite valve_pump_pressure "$OUT/hw"
b temperature -I$M -I$D $M/temperature_test.cpp $D/temperature.cpp $D/pressure.cpp $D/steam_watch.cpp $D/faults.cpp $D/buzzer.cpp $M/settings_fake.cpp $M/profile_fake.cpp && suite temperature "$OUT/temperature"
b steam_watch -I$M -I$D $M/steam_watch_test.cpp $D/steam_watch.cpp $D/temperature.cpp $D/pressure.cpp $D/faults.cpp $D/buzzer.cpp $M/settings_fake.cpp $M/profile_fake.cpp && suite steaming "$OUT/steam_watch" "$HERE/data"
b loop_guard -I$M -I$D $M/loop_guard_test.cpp $D/loop_guard.cpp $D/temperature.cpp $D/pressure.cpp $D/steam_watch.cpp $D/pump.cpp $D/faults.cpp $D/buzzer.cpp $M/settings_fake.cpp $M/profile_fake.cpp && suite loop_guard "$OUT/loop_guard"
b scale -I$M -I$D $M/scale_test.cpp $D/scale.cpp $D/predict.cpp $M/fakes_scale.cpp $M/settings_fake.cpp && suite scale "$OUT/scale"
b predict -I$M -I$D $M/predict_test.cpp $D/predict.cpp $D/scale.cpp $M/fakes_scale.cpp $M/settings_fake.cpp && suite predicted_weight "$OUT/predict"
b real_shots -I$M -I$D $M/real_shots_test.cpp $D/predict.cpp $M/settings_fake.cpp && suite real_shots "$OUT/real_shots" "$HERE/data"
b load_cell -I$M -I$D $M/load_cell_test.cpp $D/load_cell.cpp $D/shown_weight.cpp $M/settings_fake.cpp && suite load_cell "$OUT/load_cell"
b shown_weight -I$M -I$D $M/shown_weight_test.cpp $D/shown_weight.cpp && suite shown_weight "$OUT/shown_weight" "$HERE/data"
b shot_diff -I$M -I$D $M/shot_diff_test.cpp $D/shot.cpp $D/scale.cpp $D/predict.cpp $D/pump.cpp $D/pressure.cpp $D/valve.cpp $M/fakes_scale.cpp $M/settings_fake.cpp $M/profile_fake.cpp && suite shot_vs_prototype "$OUT/shot_diff"
b shot -I$M -I$D $M/shot_test.cpp $D/shot.cpp $D/scale.cpp $D/predict.cpp $D/pump.cpp $D/pressure.cpp $D/valve.cpp $M/fakes_scale.cpp $M/settings_fake.cpp $M/profile_fake.cpp && suite shot_new_features "$OUT/shot"
b control -I$M -I$D $M/control_test.cpp $D/control.cpp $D/wifi_mode.cpp $D/pump.cpp $D/temperature.cpp $D/steam_watch.cpp $D/scale.cpp $D/predict.cpp $D/shot.cpp $D/valve.cpp $D/pressure.cpp $M/fakes_scale.cpp $M/settings_fake.cpp $M/profile_fake.cpp && suite control "$OUT/control"
b storage -I$S -I$D $S/storage_test.cpp $D/storage.cpp && suite storage_power_cut "$OUT/storage"
b settings -I$S -I$AJ -I$D $S/settings_test.cpp $D/settings.cpp $D/storage.cpp && suite settings "$OUT/settings"
b web_files -I$W -I$M -I$AJ -I$D $W/web_files_test.cpp $D/web_files.cpp $D/storage.cpp && suite web_files "$OUT/web_files"
b memory_watch -I$M -I$D $M/memory_watch_test.cpp $D/memory_watch.cpp $M/fakes_scale.cpp $M/settings_fake.cpp && suite memory_watch "$OUT/memory_watch"
b wifi_mode -I$M -I$D $M/wifi_mode_test.cpp $D/wifi_mode.cpp && suite wifi_mode "$OUT/wifi_mode"
b profile -I$W -I$AJ -I$D $W/profile_test.cpp $D/profile.cpp $D/storage.cpp $D/settings.cpp && suite profiles "$OUT/profile"
b web_api -I$W -I$M -I$AJ -I$D $W/web_api_test.cpp $D/web_api.cpp $D/tank.cpp $D/flow_lab.cpp $D/profile.cpp $D/buzzer.cpp $D/storage.cpp $D/control.cpp $D/wifi_mode.cpp $D/machine_status.cpp $D/memory_watch.cpp $D/temperature.cpp $D/steam_watch.cpp $D/pressure.cpp $D/pump.cpp $D/shot.cpp $D/valve.cpp $D/scale.cpp $D/predict.cpp $M/fakes_scale.cpp $M/settings_fake.cpp && suite web_api "$OUT/web_api"
b flow_lab -I$W -I$M -I$AJ -I$D $W/flow_lab_test.cpp $D/flow_lab.cpp $D/predict.cpp $D/buzzer.cpp $D/storage.cpp $D/pressure.cpp $D/pump.cpp $D/shot.cpp $D/valve.cpp $D/scale.cpp $M/fakes_scale.cpp $M/settings_fake.cpp $M/profile_fake.cpp && suite predict_calibration "$OUT/flow_lab"
b tank -I$W -I$M -I$AJ -I$D $W/tank_test.cpp $D/tank.cpp $D/storage.cpp $D/pressure.cpp $D/pump.cpp $D/shot.cpp $D/valve.cpp $D/scale.cpp $D/predict.cpp $M/fakes_scale.cpp $M/settings_fake.cpp $M/profile_fake.cpp && suite tank "$OUT/tank"
b opv_check -I$W -I$M -I$AJ -I$D $W/opv_check_test.cpp $D/opv_check.cpp $D/buzzer.cpp $D/storage.cpp $D/pressure.cpp $D/pump.cpp $D/shot.cpp $D/valve.cpp $D/scale.cpp $D/predict.cpp $M/fakes_scale.cpp $M/settings_fake.cpp $M/profile_fake.cpp && suite opv_check "$OUT/opv_check"
b install_test -I$W -I$M -I$AJ -I$D $W/install_test_test.cpp $D/install_test.cpp $D/temperature.cpp $D/steam_watch.cpp $D/settings.cpp $D/profile.cpp $D/buzzer.cpp $D/storage.cpp $D/pressure.cpp $D/pump.cpp $D/shot.cpp $D/valve.cpp $D/scale.cpp $D/predict.cpp $M/fakes_scale.cpp && suite install_test "$OUT/install_test"
b smoke -I$W -I$M -I$AJ -I$D $W/smoke_test.cpp $D/buzzer.cpp $D/faults.cpp $D/load_cell.cpp $D/shown_weight.cpp $D/ble_scale.cpp $D/network.cpp $D/pressure.cpp $D/pump.cpp $D/scale.cpp $D/settings.cpp $D/shot.cpp $D/storage.cpp $D/temperature.cpp $D/steam_watch.cpp $D/valve.cpp $D/web_server.cpp $D/web_api.cpp $D/web_files.cpp $D/control.cpp $D/wifi_mode.cpp $D/machine_status.cpp $D/memory_watch.cpp $D/profile.cpp $D/predict.cpp $D/flow_lab.cpp $D/opv_check.cpp $D/install_test.cpp $D/loop_guard.cpp $D/tank.cpp
for n in 1 2 3 4 5 6 7 8; do suite "whole_firmware_scenario_$n" "$OUT/smoke" $n; done
b dump_json -I$W -I$M -I$AJ -I$D $W/dump_json.cpp $D/web_api.cpp $D/tank.cpp $D/flow_lab.cpp $D/profile.cpp $D/buzzer.cpp $D/storage.cpp $D/control.cpp $D/wifi_mode.cpp $D/machine_status.cpp $D/memory_watch.cpp $D/temperature.cpp $D/steam_watch.cpp $D/pressure.cpp $D/pump.cpp $D/shot.cpp $D/valve.cpp $D/scale.cpp $D/predict.cpp $M/fakes_scale.cpp $M/settings_fake.cpp && { (cd "$OUT" && ./dump_json && cp status.json limits.json "$W/") || { fail=$((fail+1)); echo "FAIL  dump_json"; }; }
suite web_page_scripts bash -c "cd '$W' && node js_test.js"
echo "== $pass suites passed, $fail failed =="; [ $fail -eq 0 ]
