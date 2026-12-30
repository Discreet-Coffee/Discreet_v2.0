// The new install test (install_test.h, V2.4.0): pressure with cold water, the valve, then the heater.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <PID_v1.h>
#include <dimmable_light.h>
#include <max6675.h>
#include <WebServer.h>
#include <sys/stat.h>
#include <math.h>
#include <string>
#include <vector>
#include "config.h"
#include "faults.h"
#include "install_test.h"
#include "pins.h"
#include "pressure.h"
#include "profile.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "storage.h"
#include "temperature.h"
#include "valve.h"
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); void fakeLoadCellReset(); void fakeBle(bool, float);
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)

// The machine. Pressure is on the boiler side: it climbs while the pump runs against the blind basket, up to
// the OPV (and up to what that power can push), and leaves only when the valve opens into an emptied group.
static double g_bar = 0, g_opv = 12, g_leakPerS = 0, g_capPerPower = 0;      // cap: bar per unit of pump power (0 = none)
static double g_leftAfterClick = 0.02;                                        // of the pressure (12 bar to 0 on Skorch's machine)
static bool g_relayWorks = true, g_groupEmpty = false, g_dry = false;
static bool g_pumpStuck = false;                                              // the dimmer is shorted: full power, whatever it is told
static double g_coast = 0;                                                    // bar it still climbs once the pump is stopped
static int g_lastLv = 0;
// The boiler: the element has some lag, so it overshoots, and it cools slowly.
static double g_c = 25, g_element = 0, g_heatPerS = 1.0, g_lagS = 4;
static bool g_ssrStuck = false, g_heaterDead = false, g_noThermo = false;
static uint32_t g_dt = 1;

static void tick(bool brewOn) {
  fakeNow() += g_dt; const uint32_t now = fakeNow(); const double dt = g_dt / 1000.0;
  pinInputs()[pins::kDimmerSync] = brewOn ? ((now % 10 != 9) ? 0 : 1) : 1;
  const int lv = brewOn ? (g_pumpStuck ? 255 : DimHistory::last()) : 0;
  if (brewOn && lv == 0 && g_lastLv > 0) g_bar += g_coast;
  g_lastLv = lv;
  const bool valveOpen = brewOn && !(valve::isReleased() && g_relayWorks);
  if (!valveOpen) g_groupEmpty = true;
  else {
    if (g_groupEmpty) { g_bar *= g_leftAfterClick; g_groupEmpty = false; }
    if (lv > 0 && !g_dry) {
      double cap = g_opv; if (g_capPerPower > 0 && lv * g_capPerPower < cap) cap = lv * g_capPerPower;
      if (g_bar < cap) g_bar += (lv - 100) / 50.0 * dt;
    }
    g_bar -= g_leakPerS * dt; if (g_bar < 0) g_bar = 0;
  }
  analogValues()[pins::kPressureSensor] = (int)((g_bar > 12 ? 12 : g_bar) / 12.0 * 4095);
  const bool heat = g_ssrStuck || (pinLevels()[pins::kHeaterSsr] == HIGH && !g_heaterDead);
  g_element += ((heat ? g_heatPerS : 0) - g_element) * dt / g_lagS;
  g_c += g_element * dt - (g_c - 25) * dt / 2400.0;
  ThermoFake::value() = g_noThermo ? NAN : g_c + 8;                          // the sensor reads 8 C over (tempOffsetC)
  valve::setFitted(settings::active().valveRelay);                           // as loop() does
  if (now % 100 == 0) fakeLoadCellSample(0);
  scale::update(now); pressure::update(shot::pressureReadable(), now); temperature::update(now); shot::update(now); install_test::update(now);
}
static void run(long ms, bool brewOn) { for (long i = 0; i < ms; i += g_dt) tick(brewOn); }

int main() {
  char tmpl[] = "/tmp/installXXXXXX"; fakeState().root = mkdtemp(tmpl);
  fakeState().mountOk = true; storage::begin();
  settings::load(); profile::begin(); valve::begin(); temperature::begin(); pump::begin(); pressure::begin(); shot::begin(); faults::begin();
  fakeLoadCellReset(); fakeLoadCellValid(false); fakeBle(false, 0); fakeNow() = 500000;
  PidFake::gain() = 100;            // heater on until about 1.3 C under the target (the stand-in PID has no I or D)
  WebServer server; install_test::begin(server);
  auto post = [&](const char* a) { return server.request(HTTP_POST, "/api/installtest", {}, std::string("{\"action\":\"") + a + "\"}").code; };
  auto get = [&]() { JsonDocument d; deserializeJson(d, server.request(HTTP_GET, "/api/installtest").body); return d; };
  auto phase = [&]() { return std::string(get()["phase"].as<const char*>()); };
  auto file = [&](const char* n) { std::string f; FILE* fp = fopen((fakeState().root + n).c_str(), "r"); static char b[65536];
                                   size_t k = fp ? fread(b, 1, sizeof(b), fp) : 0; if (fp) fclose(fp); f.assign(b, k); return f; };
  auto cool = [&]() { g_c = 25; g_element = 0; g_bar = 0; g_opv = 12; g_leakPerS = 0; g_capPerPower = 0; g_relayWorks = true; g_leftAfterClick = 0.02; g_dry = false; g_groupEmpty = false;
                      g_ssrStuck = g_heaterDead = g_noThermo = g_pumpStuck = false; g_coast = 0; g_dt = 1; faults::begin(); run(1500, false); post("reset"); };
  auto relay = [&](bool on) { settings::setValveRelay(on); };
  // The brew switch on until the pump part is over (or ms).
  auto held = [&](int i) { return get()["held"][i].as<double>(); };              // the pressure after the hold (0 = not passed)
  struct Trace { std::vector<double> holds; int clicks = 0; int maxPower = 0; double maxBar = 0; bool e2 = false; bool heated = false; };
  auto pumpPart = [&](long ms) {
    Trace t; bool wasReleased = false; std::string last;
    for (long i = 0; i < ms; i++) {
      tick(true);
      if (valve::isReleased() && !wasReleased) t.clicks++;
      wasReleased = valve::isReleased();
      if (DimHistory::last() > t.maxPower) t.maxPower = DimHistory::last();
      if (g_bar > t.maxBar) t.maxBar = g_bar;
      if (faults::isActive(FaultCode::kPressureSensor)) t.e2 = true;
      if (temperature::targetDisplayC() > 31) t.heated = true;
      if (i % 20 == 0) { const std::string p = phase(); if (p == "hold" && last != "hold") t.holds.push_back(pressure::bar());
        last = p; if (p == "switchOff" || p == "failed" || p == "stopped") break; }
    }
    return t;
  };
  // The brew switch off, and the heater part to its end (watched), in 5 ms steps.
  auto heatPart = [&](long maxMs) { g_dt = 5; for (long i = 0; i < maxMs; i += 5) { tick(false); if (i % 2000 == 0 && phase() != "heat" && i > 200) break; } g_dt = 1; };

  printf("A new machine starts in Maintenance:\n");
  CHECK(std::string(profile::activeName()) == "Maintenance" && fabs(temperature::targetDisplayC() - 30) < 0.01, "no settings file: Maintenance, 30 C");
  CHECK(settings::active().brewTempC == 90 && !settings::active().valveRelay, "Classic is still 90 C, and the relay starts as not fitted");

  run(200, false);                                       // started with the brew switch off (V2.3.17)
  printf("Refused:\n");
  run(300, true); CHECK(post("start") == 409, "not with the brew switch on"); run(300, false);
  g_c = 60; run(500, false); CHECK(post("start") == 409 && phase() == "idle", "not with a hot boiler"); g_c = 25; g_element = 0; run(500, false);
  g_noThermo = true; run(2000, false); CHECK(post("start") == 409, "not with no temperature reading"); cool(); run(6000, false);
  CHECK(post("jump") == 400, "an unknown action");

  printf("Everything right, relay fitted:\n");
  { cool(); relay(true); profile::select(""); temperature::useBrewDefault();
    g_c = 25; CHECK(post("start") == 200 && phase() == "armed" && std::string(profile::activeName()) == "Maintenance" && fabs(temperature::targetDisplayC() - 30) < 0.01,
          "START selects Maintenance, so the boiler is at 30 C from the first moment");
    CHECK(post("start") == 409, "not twice");
    run(3000, false); CHECK(DimHistory::last() == 0 && phase() == "armed", "nothing moves before the brew switch");
    Trace t = pumpPart(200000);
    CHECK(t.holds.size() == 8, "it holds at 3, 4, 5, 6, 7, 8, 9 and 10 bar");
    bool near = t.holds.size() == 8; for (size_t i = 0; near && i < 8; i++) near = t.holds[i] >= 3.0 + i - 0.05 && t.holds[i] <= 3.4 + i;
    CHECK(near, "each hold is at its pressure");
    bool passes = get()["held"].size() == 8 && get()["bars"].size() == 8; for (int i = 0; i < 8; i++) passes = passes && fabs(held(i) - t.holds[i]) < 0.1;
    CHECK(passes, "every step has its own result: the pressure it held (Skorch, 2026-12-24)");
    CHECK(t.maxPower == 150, "150 was enough, so the power never went up");
    CHECK(t.maxBar < 11 && !t.e2, "never far past 10 bar, and no E2");
    CHECK(t.clicks == 1, "one click of the valve is enough");
    CHECK(!t.heated, "the heater stays at 30 C through the whole pressure part");
    auto d = get(); CHECK(d["pressure"] == "ok" && d["valve"] == "ok" && phase() == "switchOff" && std::string(d["message"].as<const char*>()).find("brew switch off") != std::string::npos,
          "pressure and valve passed; it asks for the brew switch off");
    run(5000, true); CHECK(phase() == "switchOff" && DimHistory::last() == 0 && !valve::isReleased(), "it waits, pump off, valve normal");
    CHECK(temperature::targetDisplayC() < 31, "no heating while the brew switch is on");
    heatPart(3600000); d = get();
    CHECK(d["phase"] == "passed" && d["heater"] == "ok" && std::string(d["message"].as<const char*>()) == "All tests passed", "all tests passed");
    bool all = true; for (int i = 0; i < 4; i++) all = all && d["temps"][i]["seconds"].as<int>() > 0 && !d["temps"][i]["skipped"].as<bool>(); CHECK(all, "all four temperatures were done");
    CHECK(fabs(temperature::targetDisplayC() - 30) < 0.01 && std::string(profile::activeName()) == "Maintenance", "afterwards back to 30 C, still in Maintenance");
    CHECK(d["graph"] == "temperature" && d["rowCount"].as<int>() > 10 && d["rows"].size() <= 40, "the temperature graph has rows, 40 at a time at most");
    const std::string p = file("/installtest_pressure.csv"), h = file("/installtest_temperature.csv");
    CHECK(p.find("# 3 bar: held at 3.") != std::string::npos && p.find("# 10 bar: held at 10.") != std::string::npos && p.find("not passed") == std::string::npos, "the file has each step too");
    CHECK(p.find("seconds,pressureBar,pumpPower") != std::string::npos && h.find("# 90 C:") != std::string::npos && h.find("passed") != std::string::npos, "both files are on the card");
    CHECK(post("reset") == 200 && phase() == "idle" && get()["rowCount"] == 0 && held(0) == 0 && held(7) == 0, "reset clears it"); }

  printf("Each pressure step passes only once it has held (Skorch, 2026-12-24):\n");
  { cool(); relay(false); post("start"); long i = 0;
    for (; i < 60000 && !(phase() == "hold" && get()["step"] == 1); i++) tick(true);
    CHECK(held(0) > 2.9 && held(1) == 0, "holding at 4 bar: 3 bar has passed, 4 bar has not yet");
    run(1800, true); CHECK(held(1) == 0 && phase() == "hold", "nor after 1.8 s of the hold"); run(400, true); CHECK(held(1) > 3.9 && phase() == "climb", "after 2 s it has, and only then does it climb on");
    post("stop"); run(500, false); }
  { cool(); relay(false); g_coast = 0.6; post("start"); pumpPart(200000);
    CHECK(get()["pressure"] == "ok" && held(0) > 3.5 && held(0) < 3.8, "going 0.6 bar over and staying there passes, and the result shows it"); post("stop"); run(500, false); }
  { cool(); relay(true); g_pumpStuck = true; post("start"); Trace t = pumpPart(200000); auto d = get();
    CHECK(phase() == "failed" && d["pressure"] == "failed" && held(0) == 0 && std::string(d["message"].as<const char*>()).find("kept climbing") != std::string::npos, "a pump that does not stop fails at the first step, and it says so");
    CHECK(t.maxBar < 5, "within about 1 bar, long before the 11.5 bar cut"); g_pumpStuck = false; run(500, false); }

  printf("No relay:\n");
  { cool(); relay(false); CHECK(post("start") == 200, "it can still run");
    Trace t = pumpPart(200000); auto d = get();
    CHECK(t.clicks == 0 && d["valve"] == "skipped" && d["pressure"] == "ok" && phase() == "switchOff", "no clicks: the valve is skipped, the rest is the same");
    run(300, false); CHECK(phase() == "heat", "the brew switch off starts the heater part"); post("stop");
    CHECK(phase() == "stopped" && fabs(temperature::targetDisplayC() - 30) < 0.01, "STOP while heating: back to 30 C"); }

  printf("A relay that does nothing:\n");
  { cool(); relay(true); g_relayWorks = false; post("start"); Trace t = pumpPart(200000); auto d = get();
    CHECK(t.clicks == 3 && d["valve"] == "failed" && phase() == "failed" && !valve::isReleased(), "three clicks, then it fails and says the pressure would not go");
    run(3000, true); CHECK(DimHistory::last() == 0, "the pump stays off with the brew switch still on"); run(500, false);
    CHECK(phase() == "failed" && temperature::targetDisplayC() < 31, "and the heater part never starts"); }

  printf("A valve that lets the pressure go slowly:\n");
  { cool(); relay(true); g_leftAfterClick = 0.25; post("start"); Trace t = pumpPart(200000);
    CHECK(t.clicks == 2 && get()["valve"] == "ok", "a second click only because pressure was left"); post("stop"); run(500, false); }

  printf("A 9 bar OPV:\n");
  { cool(); relay(true); g_opv = 9.3; post("start"); Trace t = pumpPart(300000); auto d = get();
    CHECK(d["pressure"] == "warning" && std::string(d["warning"].as<const char*>()).find("9 bar OPV") != std::string::npos, "it says you probably have a 9 bar OPV");
    CHECK(t.maxPower == 190 && t.holds.size() == 7, "after trying up to 190 power");
    CHECK(held(6) > 8.9 && held(7) == 0, "3 to 9 bar passed, 10 did not");
    CHECK(d["valve"] == "ok" && phase() == "switchOff", "and carries on to the valve");
    heatPart(3600000); d = get(); CHECK(d["phase"] == "passed" && std::string(d["message"].as<const char*>()).find("something to check") != std::string::npos, "the end says there is something to check"); }

  printf("A tired pump: more power, a little at a time:\n");
  { cool(); relay(true); g_capPerPower = 0.0605; post("start"); Trace t = pumpPart(300000);      // 150 pushes 9.1 bar, 165 pushes 10
    CHECK(get()["pressure"] == "ok" && t.maxPower >= 165 && t.maxPower <= 175, "10 bar reached with the power raised in steps of 5"); post("stop"); run(500, false); }

  printf("Not enough pressure:\n");
  { cool(); relay(true); g_opv = 6.4; post("start"); pumpPart(300000); auto d = get();
    CHECK(phase() == "failed" && d["pressure"] == "failed" && std::string(d["message"].as<const char*>()).find("6.4 bar") != std::string::npos, "stuck at 6.4 bar: it fails and says so"); run(500, false); }
  { cool(); g_dry = true; post("start"); pumpPart(100000); CHECK(phase() == "failed" && std::string(get()["message"].as<const char*>()).find("No pressure") != std::string::npos, "a dry pump: No pressure, inside 15 s or so"); run(500, false); }
  { cool(); g_leakPerS = 0.8; post("start"); pumpPart(200000); CHECK(phase() == "failed" && std::string(get()["message"].as<const char*>()).find("leaking") != std::string::npos && held(0) == 0, "a leak is found at the first hold, which does not pass"); run(500, false); }

  printf("Far too much pressure at once: the test's own cut (E2 is switched off while it runs):\n");
  { cool(); relay(true); post("start"); run(2000, true); CHECK(phase() == "climb" && DimHistory::last() == 150, "climbing"); g_bar = 11.7; run(120, true);
    CHECK(phase() == "failed" && DimHistory::last() == 0 && std::string(get()["message"].as<const char*>()).find("past 11.5 bar") != std::string::npos, "past 11.5 bar: the pump is off within 0.1 s, and it says why");
    run(5000, true); CHECK(DimHistory::last() == 0, "and stays off"); run(500, false); }

  printf("Stopping the pump part:\n");
  { cool(); relay(true); post("start"); run(2000, true); CHECK(DimHistory::last() == 150, "climbing"); run(400, false);
    CHECK(phase() == "stopped" && DimHistory::last() == 0, "the brew switch off too soon stops it, with no heating"); run(3000, false); CHECK(temperature::targetDisplayC() < 31 && phase() == "stopped", "still 30 C"); }
  { cool(); post("start"); run(4000, true); post("stop"); CHECK(phase() == "stopped" && DimHistory::last() == 0, "STOP: the pump is off at once"); run(3000, true); CHECK(DimHistory::last() == 0, "and stays off"); run(400, false); }
  { cool(); post("start"); run(9500, false); CHECK(phase() == "armed", "9.5 s with no brew switch: still waiting"); run(700, false); CHECK(phase() == "stopped" && std::string(get()["message"].as<const char*>()).find("Brew switch not turned on") == 0, "10 s: the test is reset, and it says so (Skorch, 2026-12-23)"); }

  printf("The machine restarts in the middle (V2.3.14):\n");
  // As a restart leaves it: what the card holds, the test's memory gone, and the brew switch still on.
  auto msg = [&]() { return std::string(get()["message"].as<const char*>()); };
  auto restart = [&](const std::string& place, install_test::Restart why, bool brewOn) {
    post("stop"); run(500, false); post("reset"); g_bar = 0;
    FILE* f = fopen((fakeState().root + "/installtest.run").c_str(), "w"); fputs(place.c_str(), f); fclose(f);
    install_test::afterRestart(why); run(3000, brewOn); };
  { cool(); relay(true); post("start"); CHECK(msg().find("Test started") == 0, "START says so, and what to do next");
    CHECK(file("/installtest.run").empty(), "nothing kept before the brew switch goes on");
    run(1000, true); CHECK(file("/installtest.run") == "000", "its place is on the card while the pressure is tested");
    ::remove((fakeState().root + "/installtest_pressure.csv").c_str());
    for (long i = 0; i < 200000 && !valve::isReleased(); i++) tick(true);
    CHECK(file("/installtest.run") == "110" && file("/installtest_pressure.csv").find("seconds,pressureBar") != std::string::npos, "both the place and the pressures are saved before the first click");
    const std::string atClick = file("/installtest.run");
    pumpPart(60000); CHECK(file("/installtest.run") == "211", "then waiting for the brew switch");
    run(300, false); CHECK(file("/installtest.run") == "311", "then the heater"); post("stop"); CHECK(file("/installtest.run").empty(), "gone once the test is over");
    restart(atClick, install_test::Restart::kPowerDipped, true); auto d = get();
    CHECK(d["phase"] == "failed" && d["pressure"] == "ok" && d["valve"] == "failed" && msg().find("valve clicked") != std::string::npos, "a power dip on a click: it says so, and the pressures still count");
    CHECK(!shot::maintenanceAsk() && DimHistory::last() == 0 && shot::brewSwitchOn(), "the brew switch still on: no Maintenance question, and no pump");
    CHECK(file("/installtest.run").empty() && temperature::targetDisplayC() < 31, "said once, at 30 C");
    run(500, false); run(500, true); CHECK(shot::maintenanceAsk(), "the next brew switch on is a normal one"); run(500, false);
    CHECK(post("start") == 200, "and the test can be run again"); }
  { restart("311", install_test::Restart::kPowerDipped, false); auto d = get(); CHECK(d["heater"] == "failed" && d["valve"] == "ok" && msg().find("heater test") != std::string::npos, "a dip while heating");
    run(300, true); CHECK(shot::maintenanceAsk(), "the brew switch was off, so nothing is held back"); run(500, false); }
  { restart("000", install_test::Restart::kOther, true); CHECK(phase() == "failed" && msg().find("Discord") != std::string::npos, "any other restart"); run(500, false); }
  { restart("110", install_test::Restart::kSwitchedOn, true); CHECK(phase() == "stopped" && !shot::maintenanceAsk() && DimHistory::last() == 0, "switched off at the wall: stopped, not failed, and no pump"); run(500, false); }
  { restart("9x", install_test::Restart::kPowerDipped, false); CHECK(phase() == "idle", "a damaged file is ignored"); }

  printf("The heater:\n");
  auto toHeat = [&]() { cool(); relay(false); post("start"); pumpPart(200000); run(300, false); };
  { toHeat(); CHECK(phase() == "heat" && fabs(temperature::targetDisplayC() - 40) < 0.01, "it starts at 40 C");
    settings::saveFromJson("{\"brewTempC\":95}", 16); temperature::steam(true); temperature::adjustBrewTarget(5); run(1000, false);
    CHECK(fabs(temperature::targetDisplayC() - 40) < 0.01 && !temperature::steamMode(), "a save, Steam and the +/- buttons do not move the test's target");
    profile::select(""); temperature::useBrewDefault(); run(500, false); CHECK(fabs(temperature::targetDisplayC() - 40) < 0.01, "nor does choosing a profile");
    run(3000, true); CHECK(DimHistory::last() == 0 && phase() == "heat", "the brew switch does nothing while it heats"); run(400, false);
    post("stop"); CHECK(fabs(temperature::targetDisplayC() - 30) < 0.01 && std::string(profile::activeName()) == "Maintenance", "and after STOP it is 30 C, not Classic's 95"); settings::saveFromJson("{\"brewTempC\":90}", 16); }
  { toHeat(); g_heatPerS = 1.5; g_lagS = 6; heatPart(3600000); auto d = get(); CHECK(d["phase"] == "passed" && d["temps"][0]["overC"].as<double>() > 2, "a boiler that overshoots 40 C but falls back still passes"); g_heatPerS = 1.0; g_lagS = 4; }
  // Every step: on the way down from its peak, with the heater off, and with no waiting for a steady temperature (Skorch, 2026-12-23).
  { toHeat(); g_heatPerS = 1.5; g_lagS = 6; g_dt = 5; int step = 0; double peak = 0; bool right = true, off = true; long t = 0;
    for (; t < 3600000; t += 5) { const bool wasOff = pinLevels()[pins::kHeaterSsr] == LOW; tick(false);
      if (t % 250) { if (g_c > peak) peak = g_c; continue; }
      auto d = get(); const bool over = d["phase"] == "passed"; const int now = over ? 4 : d["step"].as<int>();
      if (now != step) { const double goal[] = {40, 60, 80, 90}; right = right && now == step + 1 && peak >= goal[step] && g_c <= peak - 0.3; off = off && wasOff; step = now; peak = g_c; }
      if (d["phase"] != "heat") break;
      if (g_c > peak) peak = g_c; }
    g_dt = 1; CHECK(step == 4 && right && off, "40, 60, 80 and 90 C each pass coming down from their peak, heater off");
    printf("  (heater part %ld s)\n", t / 1000); CHECK(t < 300000, "so the heater part takes under 5 minutes, even in a boiler that cools this slowly"); g_heatPerS = 1.0; g_lagS = 4; }
  { toHeat(); g_heatPerS = 1.5; g_lagS = 15; heatPart(3600000); auto d = get(); double o = 0; for (int i = 0; i < 4; i++) o = fmax(o, d["temps"][i]["overC"].as<double>());
    printf("  (a slow element: up to %.1f C over)\n", o); CHECK(d["phase"] == "passed" && o > 10 && o <= 15, "going 10 to 15 C over still passes"); g_heatPerS = 1.0; g_lagS = 4; }
  { toHeat(); g_heatPerS = 0.3; g_lagS = 1; heatPart(3600000); auto d = get(); CHECK(d["phase"] == "passed" && d["temps"][2]["overC"].as<double>() < 1, "a calm boiler that hardly peaks passes by staying close"); g_heatPerS = 1.0; g_lagS = 4; }
  { toHeat(); g_ssrStuck = true; heatPart(3600000); CHECK(phase() == "failed" && std::string(get()["message"].as<const char*>()).find("stuck on") != std::string::npos && g_c < 70, "a stuck heater relay is caught 20 C past the target"); }
  { toHeat(); g_heaterDead = true; heatPart(3600000); CHECK(phase() == "failed" && std::string(get()["message"].as<const char*>()).find("E7") != std::string::npos, "a dead heater: E7"); }
  { toHeat(); run(3000, false); g_noThermo = true; run(2000, false); CHECK(phase() == "failed" && std::string(get()["message"].as<const char*>()).find("E3") != std::string::npos, "the thermocouple comes off: E3"); }
  { toHeat(); PidFake::gain() = 6; heatPart(3600000); CHECK(phase() == "failed" && std::string(get()["message"].as<const char*>()).find("PID") != std::string::npos,      // too weak to get there
          "bad PID values: it says it did not get there and to check them"); PidFake::gain() = 100; }
  { toHeat(); g_heatPerS = 0.1; g_dt = 5; for (long i = 0; i < 301000; i += 5) tick(false); g_dt = 1; g_heatPerS = 1.0; CHECK(phase() == "stopped" && temperature::targetDisplayC() < 31, "nobody watching for 5 minutes: stopped, 30 C"); }

  printf(failures ? "%d CHECK(S) FAILED\n" : "All new install test checks passed\n", failures); return failures ? 1 : 0;
}
