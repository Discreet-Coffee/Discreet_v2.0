// The OPV check (opv_check.h, 2026-12-20): flush, let the pressure out, climb, stop 1 bar past the OPV.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <dimmable_light.h>
#include <WebServer.h>
#include <sys/stat.h>
#include <math.h>
#include <string>
#include <vector>
#include "buzzer.h"
#include "config.h"
#include "faults.h"
#include "opv_check.h"
#include "pins.h"
#include "pressure.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "storage.h"
#include "valve.h"
namespace settings { Settings& fakeActive(); }
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); void fakeLoadCellReset(); void fakeBle(bool, float);
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)

// The machine with a blind basket: the real pressure climbs while the pump runs (faster at higher
// power), up to the OPV, which holds it there. The valve relay lets it out (if g_dumpWorks). The
// sensor reads the real pressure plus g_offset, and tops out at 12.
static double g_true = 0, g_opvTrue = 12.0, g_offset = 0, g_rate150 = 1.0, g_cap150 = 99, g_dumpTo = 1.0;
static bool g_dumpWorks = true;
static double riseFor(int power) { return power >= 255 ? 6.0 : power >= 190 ? 5.0 : power >= 150 ? g_rate150 : 0.0; }
static void tick(bool brewOn) {
  fakeNow() += 1; const uint32_t now = fakeNow();
  pinInputs()[pins::kDimmerSync] = brewOn ? ((now % 10 != 9) ? 0 : 1) : 1;
  const int lv = DimHistory::last();
  if (valve::isReleased()) { if (g_dumpWorks && g_true > g_dumpTo) g_true = g_dumpTo; }
  else if (lv > 0) {
    const double cap = lv >= 190 ? g_opvTrue : (g_cap150 < g_opvTrue ? g_cap150 : g_opvTrue);
    if (g_true < cap) { g_true += riseFor(lv) / 1000.0; if (g_true > cap) g_true = cap; }
  }
  double bar = g_true + g_offset; if (bar > 12.0) bar = 12.0; if (bar < 0) bar = 0;
  analogValues()[pins::kPressureSensor] = (int)(bar / 12.0 * 4095);
  if (now % 100 == 0) fakeLoadCellSample(0);
  scale::update(now); pressure::update(shot::pressureReadable(), now); shot::update(now); opv_check::update(now);
}
static void run(long ms, bool brewOn) { for (long i = 0; i < ms; i++) tick(brewOn); }

int main() {
  char tmpl[] = "/tmp/opvcheckXXXXXX"; fakeState().root = mkdtemp(tmpl);
  fakeState().mountOk = true; storage::begin();
  settings::load(); valve::begin(); pump::begin(); pressure::begin(); shot::begin(); faults::begin();
  fakeLoadCellReset(); fakeBle(false, 0); fakeLoadCellSample(0); fakeNow() = 500000;
  WebServer server; opv_check::begin(server);
  auto post = [&](const char* b) { return server.request(HTTP_POST, "/api/opvcheck", {}, b).code; };
  auto get = [&]() { JsonDocument d; deserializeJson(d, server.request(HTTP_GET, "/api/opvcheck").body); return d; };
  auto file = [&](int n) { std::string f; FILE* fp = fopen((fakeState().root + "/opvtest_" + std::to_string(n) + ".csv").c_str(), "r");
                           char b[65536]; size_t k = fp ? fread(b, 1, sizeof(b), fp) : 0; if (fp) fclose(fp); f.assign(b, k); return f; };
  // Runs one check with the brew switch on for ms; records the powers in order and the valve time.
  struct Trace { std::vector<int> powers; long flushMs = 0, releasedMs = 0, stopAt = -1; bool e2 = false; };
  auto runCheck = [&](long ms) {
    Trace tr; int lastLv = -1; bool sawPump = false;
    for (long i = 0; i < ms; i++) {
      tick(true); const int lv = DimHistory::last();
      if (lv != lastLv && lv > 0) tr.powers.push_back(lv);
      if (lv == 255) tr.flushMs++;
      if (valve::isReleased()) tr.releasedMs++;
      if (lv > 0) sawPump = true;
      if (lv == 0 && sawPump && tr.stopAt < 0 && get()["stopMs"].as<int>() >= 0) tr.stopAt = i;
      if (faults::isActive(FaultCode::kPressureSensor)) tr.e2 = true;
      lastLv = lv;
    }
    return tr;
  };

  run(200, false);                                       // started with the brew switch off (V2.3.17)
  printf("Starting:\n");
  CHECK(post("{\"action\":\"start\",\"opvBar\":20}") == 400, "an OPV over 12 bar is refused");
  CHECK(post("{\"action\":\"start\",\"opvBar\":12.5}") == 400, "12.5 bar is refused (12 is the highest fitted)");
  CHECK(post("{\"action\":\"water\"}") == 409, "WATER is refused with no check climbing");
  CHECK(post("{\"action\":\"answer\",\"water\":true}") == 409, "no answer before a check has run");
  run(100, true); CHECK(post("{\"action\":\"start\",\"opvBar\":12}") == 409, "not with the brew switch on"); run(300, false);

  printf("Known 12 bar OPV, the sensor right: flush, let out, 190 to 10 bar, 150, stop at the predicted 13 bar:\n");
  { g_true = 0; g_opvTrue = 14.0; g_offset = 0;
    CHECK(post("{\"action\":\"start\",\"opvBar\":12,\"known\":true}") == 200 && get()["armed"] == true, "armed");
    Trace tr = runCheck(40000);
    auto d = get();
    CHECK(tr.powers.size() == 3 && tr.powers[0] == 255 && tr.powers[1] == 190 && tr.powers[2] == 150, "255 (flush), then 190, then 150");
    CHECK(tr.flushMs >= 4990 && tr.flushMs <= 5010, "the flush is 5 s flat out");
    CHECK(tr.releasedMs >= 1490 && tr.releasedMs <= 1510 && !valve::isReleased(), "the valve relay lets the pressure out for 1.5 s, then closes");
    CHECK(d["result"] == "target" && d["predicted"] == true && fabs((float)d["targetBar"] - 13.0f) < 0.01f, "it reached 13 bar, predicted past the sensor's top");
    CHECK(fabs((float)d["lineSlope"] - 1.0f) < 0.05f, "the rise at 150 is fitted: 1 bar/s");
    const int top = d["topMs"], stop = d["stopMs"];
    CHECK(top > 0 && stop - top >= 900 && stop - top <= 1150, "the pump stopped about 1 s past the sensor's top (13 bar at 1 bar/s)");
    CHECK(!tr.e2, "no E2 with the reading at its top");
    CHECK(d["phase"] == "done" && d["file"] == 1, "20 s of readings after, then saved as opvtest_1.csv");
    CHECK(post("{\"action\":\"answer\",\"water\":true}") == 200 && get()["answer"] == 1 && file(1).find("water seen: yes") != std::string::npos,
          "the answer is saved into the file");
    run(300, false);
    run(3000, true); CHECK(!shot::testRunning(), "one run per START: the next brew-switch-on is a normal shot"); run(300, false); }

  printf("Going 2 bar past (a second run after no water):\n");
  // START, and the brew switch not turned on (Skorch, 2026-12-23)
  { post("{\"action\":\"reset\"}"); CHECK(post("{\"action\":\"start\",\"opvBar\":12}") == 200, "START"); run(9500, false); CHECK(get()["armed"] == true && get()["forgotten"] == false, "9.5 s: still waiting"); buzzer::silence(); run(700, false);
    auto d = get(); CHECK(d["armed"] == false && d["forgotten"] == true && std::string(d["message"] | "").find("Brew switch not turned on") == 0 && buzzer::isBusy(), "10 s: it beeps, forgets the test and says so");
    run(1000, true); CHECK(!shot::testRunning(), "the next brew switch on is a normal shot"); run(300, false); buzzer::silence();
    CHECK(post("{\"action\":\"start\",\"opvBar\":12}") == 200 && get()["forgotten"] == false, "START again clears it"); post("{\"action\":\"stop\"}");
    settings::fakeActive().pidOnly = true; CHECK(post("{\"action\":\"start\",\"opvBar\":12}") == 409, "PID only: refused, it cannot control the pump"); settings::fakeActive().pidOnly = false; post("{\"action\":\"reset\"}"); }
  { CHECK(post("{\"action\":\"start\",\"opvBar\":12,\"aboveBar\":3}") == 400, "3 bar past is refused");
    CHECK(post("{\"action\":\"start\",\"opvBar\":15,\"aboveBar\":2}") == 400, "past 14 bar is refused");
    g_true = 0; g_opvTrue = 16.0; g_offset = 0;
    CHECK(post("{\"action\":\"start\",\"opvBar\":12,\"known\":true,\"aboveBar\":2}") == 200, "12 bar, 2 past");
    runCheck(40000); auto d = get();
    const int top = d["topMs"], stop = d["stopMs"];
    CHECK(d["result"] == "target" && fabs((float)d["targetBar"] - 14.0f) < 0.01f && d["aboveBar"] == 2.0 && stop - top >= 1900 && stop - top <= 2150,
          "it stops at the predicted 14 bar, about 2 s past the top at 1 bar/s");
    run(300, false);
    post("{\"action\":\"start\",\"opvBar\":12}"); CHECK(get()["aboveBar"] == 1.0, "a start without it is 1 bar past again"); post("{\"action\":\"stop\"}"); }

  printf("A 9 bar OPV: 190 to 7 bar, then 150, stop on the reading at 10 bar:\n");
  { g_true = 0; g_opvTrue = 11.0; g_offset = 0;
    post("{\"action\":\"start\",\"opvBar\":9,\"known\":true}");
    Trace tr = runCheck(30000); auto d = get();
    CHECK(d["result"] == "target" && d["predicted"] == false && (float)d["stopBar"] >= 10.0f && (float)d["stopBar"] < 10.2f, "stopped at 10 bar on the reading");
    CHECK(tr.powers.size() == 3 && tr.powers[1] == 190 && tr.powers[2] == 150, "190, then 150");
    CHECK((int)d["climbMs"] > 0 && d["known"] == true, "150 from 7 bar");
    run(300, false); }

  // "Not sure": runs until the reading passes `bar` (true pressure), plus extraMs, then taps WATER.
  auto tapAfter = [&](double bar, long extraMs) {
    long i = 0; while (get()["phase"] != "climb" && i < 20000) { run(50, true); i += 50; }
    while (g_true < bar && i++ < 60000) tick(true);
    run(extraMs, true);
    return post("{\"action\":\"water\"}");
  };

  printf("Not sure, a 9 bar OPV: 190 to 8 bar, the pressure levels at 9, WATER tapped:\n");
  { g_true = 0; g_opvTrue = 9.0; g_offset = 0;
    CHECK(post("{\"action\":\"start\",\"opvBar\":12,\"known\":true}") == 200, "a known start first...");
    run(2000, true); CHECK(post("{\"action\":\"water\"}") == 409, "...takes no WATER tap"); post("{\"action\":\"stop\"}"); run(300, false);
    g_true = 0;
    CHECK(post("{\"action\":\"start\",\"known\":false}") == 200, "a Not sure start needs no OPV");
    CHECK(get()["targetBar"] == 14.0, "the cap is 14 bar");
    run(2000, true); CHECK(post("{\"action\":\"water\"}") == 409, "no tap during the flush");
    CHECK(tapAfter(9.0, 2000) == 200, "WATER tapped 2 s after it levelled at 9");
    auto d = get();
    CHECK(d["result"] == "water" && d["answer"] == 1 && (int)d["tapMs"] > 0, "result water, answered yes");
    CHECK(fabs((float)d["foundBar"] - 9.0f) < 0.15f, "the OPV opens at about 9 bar");
    CHECK(DimHistory::last() == 0, "the pump stopped at the tap");
    run(21000, true); CHECK(file(get()["file"].as<int>()).find("WATER tapped") != std::string::npos, "the file says when WATER was tapped");
    run(300, false); }

  printf("Not sure, a 12 bar OPV, the reading at its top: the line gives the pressure 0.5 s before the tap:\n");
  { g_true = 0; g_opvTrue = 12.0; g_offset = 0;
    post("{\"action\":\"start\",\"known\":false}");
    CHECK(tapAfter(12.0, 600) == 200, "WATER tapped 0.6 s after 12 bar");
    auto d = get();
    CHECK(fabs((float)d["foundBar"] - 12.1f) < 0.2f, "about 12.1 bar (12 plus 0.1 s at 1 bar/s)");
    run(300, false); }

  printf("Not sure, no water: it stops 6 s after the sensor tops out:\n");
  { g_true = 0; g_opvTrue = 16.0; g_offset = 0;
    post("{\"action\":\"start\",\"known\":false}"); Trace tr = runCheck(40000); auto d = get();
    const int top = d["topMs"], stop = d["stopMs"];
    CHECK(d["result"] == "target" && d["answer"] == 0 && stop - top >= 5990 && stop - top <= 6100, "stopped 6 s past the top, nothing tapped");
    CHECK(tr.powers.size() == 3 && tr.powers[1] == 190 && tr.powers[2] == 150 && (int)d["climbMs"] > 0, "190, then 150 from 3 bar");
    run(300, false); }

  printf("RESET part way through a climb, the brew switch still on:\n");
  { g_true = 0; g_opvTrue = 12.0; g_offset = 0;
    post("{\"action\":\"start\",\"known\":false}"); run(9000, true);
    CHECK(get()["phase"] == "climb" && DimHistory::last() > 0, "climbing");
    CHECK(post("{\"action\":\"reset\"}") == 200, "RESET");
    auto d = get();
    CHECK(d["phase"] == "idle" && d["result"] == "" && d["rowCount"] == 0 && d["answer"] == 0 && d["armed"] == false, "back to the start");
    run(100, true); CHECK(DimHistory::last() == 0, "the pump is off");
    Trace tr = runCheck(70000);
    CHECK(tr.powers.empty() && !faults::isActive(FaultCode::kMaxShotTime), "it stays off with the brew switch on, and no E8");
    run(300, false);
    CHECK(post("{\"action\":\"start\",\"opvBar\":12}") == 200, "a new START after the brew switch goes off");
    CHECK(post("{\"action\":\"reset\"}") == 200 && get()["armed"] == false, "RESET before the brew switch also disarms");
    run(3000, true); CHECK(!shot::testRunning(), "so that brew-switch-on is a normal shot"); run(300, false); }


  printf("The sensor reads 1 bar high: it reaches 12 early, and 13 is reached on the line before the OPV opens:\n");
  { g_true = 0; g_opvTrue = 12.0; g_offset = 1.0;
    post("{\"action\":\"start\",\"opvBar\":12}"); runCheck(40000); auto d = get();
    CHECK(d["result"] == "target", "it still stops (the user then says no water)");
    post("{\"action\":\"answer\",\"water\":false}"); CHECK(get()["answer"] == 2, "no water");
    run(300, false); }

  printf("A version 1 board (no valve relay): the pressure does not drop, so it stops and says so:\n");
  { g_true = 0; g_opvTrue = 12.0; g_offset = 0; g_dumpWorks = false;
    post("{\"action\":\"start\",\"opvBar\":12}"); Trace tr = runCheck(12000); auto d = get();
    CHECK(d["result"] == "noDrop" && tr.powers.size() == 1, "no climb after the flush: noDrop");
    g_dumpWorks = true; run(300, false); }

  printf("150 cannot climb past 10 bar: it stops after 30 s:\n");
  { g_true = 0; g_opvTrue = 12.0; g_cap150 = 10.2;
    post("{\"action\":\"start\",\"opvBar\":12}"); Trace tr = runCheck(45000); auto d = get();
    CHECK(d["result"] == "notReached" && (int)d["stopMs"] - (int)d["climbMs"] >= 27000, "notReached after 30 s of climbing");
    g_cap150 = 99; run(300, false); }

  printf("Brew switch off part way, and STOP:\n");
  { g_true = 0; post("{\"action\":\"start\",\"opvBar\":12}"); run(9000, true); run(300, false);
    auto d = get(); CHECK(d["result"] == "stopped" && d["phase"] == "done" && DimHistory::last() == 0 && !valve::isReleased(), "stopped, pump off, valve closed, saved");
    g_true = 12.0; run(6000, true);
    CHECK(faults::isActive(FaultCode::kPressureSensor), "E2 is back for the next normal shot"); run(300, false); faults::clear(FaultCode::kPressureSensor);
    g_true = 0; post("{\"action\":\"start\",\"opvBar\":12}"); run(2000, true);
    CHECK(DimHistory::last() == 255, "flushing");
    CHECK(post("{\"action\":\"stop\"}") == 200, "STOP"); run(60, true);
    CHECK(DimHistory::last() == 0 && get()["result"] == "stopped", "STOP stops the pump at once");
    run(300, false); }

  CHECK(post("{\"action\":\"dance\"}") == 400, "an unknown action is refused");
  if (system(("rm -rf " + fakeState().root).c_str()) != 0) printf("(could not delete the test card folder)\n");
  if (failures) { printf("%d OPV check(s) FAILED\n", failures); return 1; }
  printf("All OPV checks passed\n");
  return 0;
}
