// The TEMPORARY flow test and test shot log (flow_lab.h, 2026-12-11): delete this test with the module.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <dimmable_light.h>
#include <WebServer.h>
#include <sys/stat.h>
#include <math.h>
#include <string>
#include <vector>
#include "config.h"
#include "faults.h"
#include "flow_lab.h"
#include "pins.h"
#include "predict.h"
#include "pressure.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "storage.h"
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); void fakeLoadCellReset(); void fakeBle(bool, float); int fakeLoadCellTares();
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)

static float g_cupG = 0;          // the real water in the cup
static double g_bar = 0.8;        // the pressure the sensor reads
// The OPV test: the real pressure climbs at g_rate bar/s while the pump runs, up to g_opvBar (the
// OPV opens there and holds it); the sensor reads it plus g_offset, and tops out at 12.
static bool g_sim = false; static double g_true = 0, g_rate = 1.0, g_opvBar = 12.0, g_offset = 0;
static void setBar(double bar) { analogValues()[pins::kPressureSensor] = (int)(bar / 12.0 * 4095); }
// One ms of the machine: the brew switch, the pressure, the load cell, and the loop's modules.
static void tick(bool brewOn) {
  fakeNow() += 1; const uint32_t now = fakeNow();
  pinInputs()[pins::kDimmerSync] = brewOn ? ((now % 10 != 9) ? 0 : 1) : 1;
  if (g_sim) { if (DimHistory::last() > 0) { g_true += g_rate / 1000.0; if (g_true > g_opvBar) g_true = g_opvBar; }
               g_bar = g_true + g_offset; if (g_bar > 12.0) g_bar = 12.0; if (g_bar < 0) g_bar = 0; }
  setBar(g_bar);
  if (DimHistory::last() > 0) g_cupG += 0.004f;            // 4 g/s while the pump runs
  if (now % 100 == 0) fakeLoadCellSample(g_cupG);
  scale::update(now); pressure::update(shot::pressureReadable(), now); shot::update(now); flow_lab::update(now);
}
static void run(long ms, bool brewOn) { for (long i = 0; i < ms; i++) tick(brewOn); }
static JsonDocument status(WebServer& s) { JsonDocument d; deserializeJson(d, s.request(HTTP_GET, "/api/flowtest").body); return d; }

int main() {
  char tmpl[] = "/tmp/flowlabXXXXXX"; fakeState().root = mkdtemp(tmpl);
  fakeState().mountOk = true; storage::begin();
  settings::load(); pump::begin(); pressure::begin(); shot::begin(); faults::begin();
  fakeLoadCellReset(); fakeBle(false, 0); fakeLoadCellSample(0); fakeNow() = 500000;
  WebServer server; flow_lab::begin(server);

  printf("Arming:\n");
  CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\",\"powers\":[300],\"seconds\":5}").code == 400, "a power over 255 is refused");
  CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\",\"powers\":[150],\"seconds\":31}").code == 400, "over 30 s is refused");
  CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\",\"powers\":[150,200,255],\"seconds\":10}").code == 200, "three powers, 10 s each");
  CHECK(status(server)["flow"]["armed"] == true, "armed");
  CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\",\"powers\":[120,300],\"seconds\":10}").code == 400 &&
        status(server)["flow"]["powers"][0] == 150 && status(server)["flow"]["powers"].size() == 3, "a refused arm leaves the armed sweep exactly as it was (MS-09)");

  printf("One brew-switch-on runs the whole sweep, weighed by the load cell (a jug):\n");
  { g_cupG = 0; run(100, false);
    std::vector<int> powersSeen; long firstPumpMs = -1, lastPumpMs = -1; int lastLevel = 0; std::vector<long> gaps; long offSince = -1;
    for (long ms = 0; ms < 75000; ms++) {
      tick(true);
      const int lv = DimHistory::last();
      if (lv > 0) { if (firstPumpMs < 0) firstPumpMs = ms; lastPumpMs = ms; if (powersSeen.empty() || powersSeen.back() != lv) powersSeen.push_back(lv);
                    if (offSince >= 0) { gaps.push_back(ms - offSince); offSince = -1; } }
      else if (lastLevel > 0) offSince = ms;
      lastLevel = lv;
    }
    CHECK(powersSeen.size() == 3 && powersSeen[0] == 150 && powersSeen[1] == 200 && powersSeen[2] == 255, "each power in turn, at exactly that power");
    CHECK(firstPumpMs >= 2900 && firstPumpMs <= 3100, "first pump after 1.5 s to settle and 1.5 s for the zero");
    CHECK(gaps.size() == 2 && gaps[0] >= 9990 && gaps[0] <= 10010 && gaps[1] >= 9990 && gaps[1] <= 10010, "10 s for the drips between powers");
    CHECK(lastPumpMs >= 52900 && lastPumpMs <= 53100 && !faults::isActive(FaultCode::kMaxShotTime), "the last power ends 53 s in: 3 s + 3 x 10 s pumping + 2 x 10 s drips");
    auto d = status(server); JsonArray r = d["flow"]["results"];
    CHECK(r.size() == 3 && r[0]["power"] == 150 && r[2]["power"] == 255, "three results");
    for (JsonObject o : r) { const float g = o["grams"]; const int pm = o["pumpMs"]; CHECK(pm >= 9990 && pm <= 10010 && g > 38.5f && g < 41.5f, "each about 10 s and 40 g (4 g/s), its own water only, not the jug's total"); }
    CHECK(d["flow"]["phase"] == "done" && d["flow"]["armed"] == false, "done, not armed any more");
    CHECK(DimHistory::last() == 0, "pump off at the end");
    { std::string f; FILE* fp = fopen((fakeState().root + "/flowtest.csv").c_str(), "r"); char b[4096]; size_t n = fp ? fread(b, 1, sizeof(b), fp) : 0; if (fp) fclose(fp); f.assign(b, n);
      int lines = 0; for (char c : f) if (c == '\n') lines++;
      CHECK(f.find("power,pumpSeconds,grams,gPerS,avgBar,maxBar,weighedBy") != std::string::npos && f.find("\n150,10.00,") != std::string::npos &&
            f.find("\n255,10.00,") != std::string::npos && lines == 5, "each result is on the card in flowtest.csv as it happens (a heading, the columns, 3 powers)"); }
    { bool pumped = false; for (long ms = 0; ms < 120000; ms++) { tick(true); if (DimHistory::last() > 0) pumped = true; }
      CHECK(!pumped && !faults::isActive(FaultCode::kMaxShotTime), "the brew switch left on 2 minutes after All done: pump held off, no E8 (bench 2026-12-18)"); }
    run(300, false); CHECK(!shot::brewSwitchOn(), "brew switch off"); }

  printf("A sweep longer than 90 s is not stopped by the shot limit:\n");
  { server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\",\"powers\":[120,140,160,180,200,220],\"seconds\":10}");
    g_cupG = 0; run(130000, true);
    auto d = status(server); CHECK(d["flow"]["results"].size() == 9 && !faults::isActive(FaultCode::kMaxShotTime), "all six powers done in about 2 minutes, no E8");
    run(300, false); }

  printf("Brew switch off part way, then on again: carries on from that power:\n");
  { server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"clear\"}");
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\",\"powers\":[150,200],\"seconds\":10}");
    g_cupG = 0; run(30000, true);                                   // 150 done, 200 pumping
    CHECK(DimHistory::last() == 200, "power 200 running");
    run(300, false); CHECK(DimHistory::last() == 0, "switch off stops the pump");
    auto d = status(server); CHECK(d["flow"]["results"].size() == 1 && d["flow"]["next"] == 1 && d["flow"]["armed"] == true, "150 kept, 200 dropped, still armed");
    g_cupG = 0; run(30000, true); run(300, false);
    d = status(server); CHECK(d["flow"]["results"].size() == 2 && d["flow"]["results"][1]["power"] == 200 && d["flow"]["armed"] == false, "200 done on the second go"); }

  printf("STOP mid-sweep, the pressure cut, and the jug limit:\n");
  { server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\",\"powers\":[255,255],\"seconds\":10}");
    g_cupG = 0; run(5000, true); CHECK(DimHistory::last() == 255, "pumping");
    g_bar = 11.0; run(200, true); CHECK(DimHistory::last() == 0, "cut above 10 bar");
    g_bar = 0.8; run(200, true); CHECK(DimHistory::last() == 255, "back on when the pressure falls");
    CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"stop\"}").code == 200, "STOP");
    run(50, true); CHECK(DimHistory::last() == 0 && status(server)["flow"]["armed"] == false, "STOP mid-sweep stops the pump at once");
    run(300, false);
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\",\"powers\":[255,255,255],\"seconds\":10}");
    g_cupG = 0; run(3500, true); g_cupG = 950; run(300, true);
    CHECK(DimHistory::last() == 0 && status(server)["flow"]["armed"] == false, "the jug past 900 g: sweep stopped");
    run(300, false); g_cupG = 0; }

  printf("Carrying on with water still in the jug: the jug limit still counts from the first zero (MS-02):\n");
  { server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\",\"powers\":[255,255,255],\"seconds\":10}");
    g_cupG = 0; run(5000, true); CHECK(DimHistory::last() == 255, "pumping");
    g_cupG = 600; run(300, false); CHECK(DimHistory::last() == 0 && status(server)["flow"]["armed"] == true, "switched off part way with 600 g in the jug: still armed");
    const int tares = fakeLoadCellTares(); run(3500, true);
    CHECK(DimHistory::last() == 255 && fakeLoadCellTares() == tares, "carrying on pumps again without zeroing the scale again");
    g_cupG = 950; run(300, true);
    CHECK(DimHistory::last() == 0 && status(server)["flow"]["armed"] == false, "950 g in the jug: stopped, although only 350 g went in since carrying on");
    run(300, false); g_cupG = 0; }

  printf("Once the sweep is over, the brew switch makes a normal shot again:\n");
  { run(500, true); CHECK(!shot::testRunning() && (shot::state() == ShotState::kHold || shot::state() == ShotState::kPreinfusion), "a normal shot"); run(300, false); }

  printf("No scale: the sweep does not pump:\n");
  { fakeLoadCellValid(false); scale::forgetLoadCell();
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\",\"powers\":[180],\"seconds\":3}");
    bool pumped = false; for (long i = 0; i < 10000; i++) { tick(true); if (DimHistory::last() > 0) pumped = true; }
    CHECK(!pumped, "no scale answering: the pump never runs");
    run(300, false);
    CHECK(status(server)["flow"]["armed"] == false, "and the sweep is no longer armed, so the next brew-switch-on is a normal shot (MS-07)");
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"stop\"}");
    fakeLoadCellValid(true); fakeLoadCellSample(0); }

  printf("Test shots: logged to the card:\n");
  { server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"log\",\"on\":true}");
    g_cupG = 0; g_bar = 9.0;
    run(20000, true); run(3500, false);
    auto d = status(server); JsonArray s = d["log"]["shots"];
    CHECK(s.size() == 1 && s[0]["file"] == 1, "one test shot, saved as shotlog_1.csv");
    struct stat st; CHECK(stat((fakeState().root + "/shotlog_1.csv").c_str(), &st) == 0 && st.st_size > 2000, "the file is on the card, with its rows");
    CHECK((float)s[0]["pumpedG"] > 0 && (float)s[0]["scaleG"] > 10, "water pumped and the scale's weight recorded");
    CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"cup\",\"shot\":0,\"grams\":36.2}").code == 200 && fabs((float)status(server)["log"]["shots"][0]["cupG"] - 36.2f) < 0.01, "a kitchen scale weight can be typed in");
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"log\",\"on\":false}");
    g_cupG = 0; run(20000, true); run(3500, false);
    CHECK(status(server)["log"]["shots"].size() == 1, "logging off: no more files"); }

  printf("OPV test:\n");
  { auto post = [&](const char* b) { return server.request(HTTP_POST, "/api/flowtest", {}, b).code; };
    auto opv = [&]() { JsonDocument all = status(server); JsonDocument o; o.set(all["opv"]); return o; };
    auto file = [&](int n) { std::string f; FILE* fp = fopen((fakeState().root + "/opvtest_" + std::to_string(n) + ".csv").c_str(), "r");
                             char b[65536]; size_t k = fp ? fread(b, 1, sizeof(b), fp) : 0; if (fp) fclose(fp); f.assign(b, k); return f; };
    CHECK(post("{\"action\":\"opv\",\"power\":300}") == 400, "a power over 255 is refused");
    CHECK(post("{\"action\":\"water\"}") == 409, "WATER SEEN before any run is refused");
    run(100, true); CHECK(post("{\"action\":\"opv\",\"power\":120}") == 409, "arming with the brew switch on is refused"); run(300, false);

    // A: the sensor reads 1 bar low. The OPV opens at a real 12 bar, so the reading stays at 11 till the 30 s limit.
    g_sim = true; g_true = 0; g_rate = 1.0; g_opvBar = 12.0; g_offset = -1.0;
    CHECK(post("{\"action\":\"opv\",\"power\":130}") == 200 && opv()["armed"] == true, "armed at power 130");
    long stopAt = -1; std::vector<int> seen; long switchAt = -1;
    for (long ms = 0; ms < 31000; ms++) { tick(true); const int lv = DimHistory::last();
      if (lv && (seen.empty() || seen.back() != lv)) { seen.push_back(lv); if (lv == 130) switchAt = ms; }
      if (ms == 20000) post("{\"action\":\"water\"}");
      if (lv == 0 && stopAt < 0 && ms > 100) stopAt = ms; }
    auto d = opv();
    CHECK(seen.size() == 2 && seen[0] == 190 && seen[1] == 130, "190 first, then the chosen 130 (Skorch)");
    CHECK(switchAt >= 10950 && switchAt <= 11100, "the switch to 130 comes when the reading reaches 10 bar");
    CHECK(stopAt >= 29950 && stopAt <= 30100 && std::string((const char*)d["why"]) == "30 s limit", "no flat stop any more: it pumps on to the 30 s limit");
    CHECK(fabs((float)d["stopBar"] - 11.0f) < 0.1f && d["topMs"] == -1, "it stopped at 11 bar, and the sensor never reached its top");
    CHECK(d["phase"] == "hold" && DimHistory::last() == 0, "readings carry on with the pump off");
    CHECK((int)d["waterMs"] >= 19950 && (int)d["waterMs"] <= 20100 && d["answer"] == 1, "WATER SEEN is timed");
    run(21000, true); d = opv();
    CHECK(d["phase"] == "done" && d["file"] == 1 && DimHistory::last() == 0 && !faults::isActive(FaultCode::kMaxShotTime), "done after 20 s, saved as opvtest_1.csv, no E8");
    { std::string f = file(1); int lines = 0; for (char c : f) if (c == '\n') lines++;
      CHECK(f.find("30 s limit") != std::string::npos && f.find("OPV opened: yes") != std::string::npos && f.find("seconds,pumpPower,pressureBar") != std::string::npos && lines > 600,
            "the file has the reason, the answer and 20 readings a second"); }
    { auto r = server.request(HTTP_GET, "/api/flowtest", {{"opvFrom", "100"}}); JsonDocument j; deserializeJson(j, r.body);
      CHECK(j["opv"]["rows"].size() == 40 && fabs((float)j["opv"]["rows"][0][0] - 5.0f) < 0.06f, "the page gets the readings 40 at a time, from where it asks"); }
    run(300, false);
    run(600, true); CHECK(!shot::testRunning(), "one run per ARM: the next brew-switch-on is a normal shot"); run(300, false);

    // B: an accurate sensor, the OPV higher than 12: past the top it pumps 10 s more, with no E2.
    g_true = 0; g_rate = 1.0; g_opvBar = 14.0; g_offset = 0; post("{\"action\":\"opv\",\"power\":130}");
    bool e2 = false; stopAt = -1;
    for (long ms = 0; ms < 45000; ms++) { tick(true); if (faults::isActive(FaultCode::kPressureSensor)) e2 = true; if (ms == 13000) post("{\"action\":\"water\"}");
                                          if (DimHistory::last() == 0 && stopAt < 0 && ms > 100) stopAt = ms; }
    d = opv(); const int top = d["topMs"], stop = d["stopMs"];
    CHECK(top > 11500 && top < 12200 && stop - top >= 9950 && stop - top <= 10100, "the sensor tops out, the pump goes on 10 s more (Skorch)");
    CHECK(std::string((const char*)d["why"]) == "10 s past the sensor top" && fabs((int)d["predict13Ms"] - 13000) < 150, "13 bar is still predicted (two beeps)");
    CHECK(fabs((float)d["riseBarPerS"] - 1.0f) < 0.05f && fabs((float)d["waterLineBar"] - 13.0f) < 0.15f, "the rise at 130 is fitted from 10 bar, and carried on past 12: 13 bar at WATER SEEN, 1 s after the top");
    CHECK(!e2 && d["phase"] == "done", "the reading pinned at its top for 30 s: no E2 during the test (Skorch)");
    run(300, false); d = opv();
    CHECK(d["phase"] == "done" && d["file"] == 2 && file(2).find("10 s past the sensor top") != std::string::npos, "saved as opvtest_2.csv");
    CHECK(post("{\"action\":\"nowater\"}") == 200 && file(2).find("OPV opened: no") != std::string::npos, "a late answer is saved into the same file");
    g_sim = false; g_bar = 12.0; run(8000, true);
    CHECK(faults::isActive(FaultCode::kPressureSensor), "E2 is back for the next normal shot");
    run(300, false); g_sim = true; faults::clear(FaultCode::kPressureSensor);

    // C: E2 comes back if the brew switch goes off part way.
    g_true = 0; g_rate = 1.0; g_opvBar = 14.0; post("{\"action\":\"opv\",\"power\":150}");
    run(14000, true); run(300, false);
    g_sim = false; g_bar = 12.0; run(8000, true);
    CHECK(faults::isActive(FaultCode::kPressureSensor), "switched off mid-test: E2 is back for the next normal shot");
    run(300, false); g_sim = true; faults::clear(FaultCode::kPressureSensor);

    // D: STOP mid-run, and the 30 s limit.
    g_true = 0; g_rate = 1.0; g_opvBar = 14.0; post("{\"action\":\"opv\",\"power\":120}");
    run(3000, true); CHECK(DimHistory::last() == 190, "pumping (the fast start)");
    CHECK(post("{\"action\":\"stop\"}") == 200, "STOP"); run(60, true);
    CHECK(DimHistory::last() == 0 && std::string((const char*)opv()["why"]) == "STOP pressed", "STOP stops the pump at once");
    run(300, false);
    g_true = 0; g_rate = 0.2; post("{\"action\":\"opv\",\"power\":120}");
    stopAt = -1; for (long ms = 0; ms < 32000; ms++) { tick(true); if (DimHistory::last() == 0 && stopAt < 0 && ms > 100) stopAt = ms; }
    CHECK(stopAt >= 29950 && stopAt <= 30100 && std::string((const char*)opv()["why"]) == "30 s limit", "a slow climb stops at 30 s");
    run(300, false);

    // E: one test at a time.
    post("{\"action\":\"opv\",\"power\":120}"); post("{\"action\":\"arm\",\"powers\":[150],\"seconds\":5}");
    CHECK(opv()["armed"] == false && status(server)["flow"]["armed"] == true, "arming the flow test disarms the OPV test");
    post("{\"action\":\"opv\",\"power\":120}");
    CHECK(opv()["armed"] == true && status(server)["flow"]["armed"] == false, "and the other way round");
    post("{\"action\":\"stop\"}"); CHECK(opv()["armed"] == false, "STOP disarms");
    g_sim = false; g_bar = 0.8; }

  CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"clear\"}").code == 200 && status(server)["flow"]["results"].size() == 0, "clear");
  CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"dance\"}").code == 400, "an unknown action is refused");

  if (system(("rm -rf " + fakeState().root).c_str()) != 0) printf("(could not delete the test card folder)\n");
  if (failures) { printf("%d flow test check(s) FAILED\n", failures); return 1; }
  printf("All flow test checks passed\n");
  return 0;
}
