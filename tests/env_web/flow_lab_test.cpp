// Calibrating predicted weight (flow_lab.h, 2026-12-11; kept for good 2026-12-20): the pump test, the test shot log, the fits and predict.json.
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
namespace settings { Settings& fakeActive(); }
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); void fakeLoadCellReset(); void fakeBle(bool, float); int fakeLoadCellTares();
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)

static float g_cupG = 0;          // the real water in the cup
static double g_bar = 0.8;        // the pressure the sensor reads
static void setBar(double bar) { analogValues()[pins::kPressureSensor] = (int)(bar / 12.0 * 4095); }
// One ms of the machine: the brew switch, the pressure, the load cell, and the loop's modules.
static void tick(bool brewOn) {
  fakeNow() += 1; const uint32_t now = fakeNow();
  pinInputs()[pins::kDimmerSync] = brewOn ? ((now % 10 != 9) ? 0 : 1) : 1;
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

  printf("Calibrating (2026-12-20): START uses the built-in list:\n");
  { server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"clear\"}");
    CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\"}").code == 200, "START with no list");
    auto d = status(server);
    CHECK(d["flow"]["powers"].size() == sizeof(config::kFlowTestPowers) && d["flow"]["powers"][0] == 100 && d["flow"]["powers"][11] == 255 && d["flow"]["seconds"] == 10,
          "Skorch's 12 powers, 10 s each");
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"stop\"}"); }

  printf("SAVE PUMP TEST: the averages per power become the flow table, kept in predict.json:\n");
  { g_bar = 0.8; g_cupG = 0;
    CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"saveFlow\"}").code == 409, "nothing measured yet: refused");
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"arm\",\"powers\":[150,180,200,255],\"seconds\":3}");
    run(60000, true); run(300, false);
    auto d = status(server);
    CHECK(d["flowFit"]["ok"] == true && d["flowFit"]["table"].size() == 4, "4 powers measured: a table is offered");
    CHECK(fabs((float)d["flowFit"]["table"][2]["gPerS"] - 4.0f) < 0.2f, "about 4 g/s (the fake pump's flow)");
    CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"saveFlow\"}").code == 200, "saved");
    CHECK(!predict::usingBuiltIn() && predict::calibration().rowCount == 4 && predict::calibration().rows[0].power == 150, "now in use");
    struct stat st; CHECK(stat((fakeState().root + "/predict.json").c_str(), &st) == 0, "predict.json is on the card");
    predict::useBuiltIn();
    WebServer again; flow_lab::begin(again);                     // as at the next start-up
    CHECK(!predict::usingBuiltIn() && predict::calibration().rowCount == 4 && fabs(predict::openFlowGPerS(200) - (float)d["flowFit"]["table"][2]["gPerS"]) < 0.01,
          "read back at start-up: an update or a restart keeps it");
    FILE* fp = fopen((fakeState().root + "/predict.json").c_str(), "w"); fputs("{\"flow\":[[200,1],[100,2]]}", fp); fclose(fp);
    predict::useBuiltIn(); WebServer bad; flow_lab::begin(bad);
    CHECK(predict::usingBuiltIn(), "a broken predict.json is not used: the built-in numbers");
    flow_lab::begin(server);                                     // the page's server again (the two above are gone)
  }

  printf("SAVE SHOT FIT: logged shots with their cup weights:\n");
  { server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"clear\"}");
    settings::fakeActive().targetWeightG = 100;                  // no weight stop: shots of different lengths
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"log\",\"on\":true}");
    g_bar = 9.0;
    const long lengths[] = {12000, 18000, 24000, 30000};
    for (int i = 0; i < 4; i++) { g_cupG = 0; run(lengths[i], true); run(3500, false); }
    auto d = status(server); JsonArray s = d["log"]["shots"];
    CHECK(s.size() == 4 && (float)s[3]["highS"] > (float)s[0]["highS"] + 15, "4 shots, each with its time above 7 bar");
    // the cups as if 5 g + 0.5 g/s above 7 bar was held back: the fit must find exactly that
    for (int i = 0; i < 4; i++) {
      const float cup = (float)s[i]["pumpedG"] - 5.0f - 0.5f * (float)s[i]["highS"];
      char body[80]; snprintf(body, sizeof(body), "{\"action\":\"cup\",\"shot\":%d,\"grams\":%.2f}", i, cup);
      server.request(HTTP_POST, "/api/flowtest", {}, body);
    }
    d = status(server);
    CHECK(d["shotFit"]["ok"] == true && d["shotFit"]["shots"] == 4, "4 shots with a cup weight: a fit is offered");
    CHECK(fabs((float)d["shotFit"]["retainG"] - 5.0f) < 0.3f && fabs((float)d["shotFit"]["highLossGPerS"] - 0.5f) < 0.03f && (float)d["shotFit"]["rmsFitG"] < 0.2f,
          "it finds 5 g + 0.5 g/s");
    settings::fakeActive().predictTrimG = 3.0f;
    CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"saveShots\"}").code == 200, "saved");
    CHECK(fabs(predict::calibration().retainG - 5.0f) < 0.3f && fabs(predict::calibration().highLossGPerS - 0.5f) < 0.03f, "now in use");
    CHECK(settings::active().predictTrimG == 0, "the trim goes back to 0: the fit holds what it had learnt");
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"clear\"}");
    CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"saveShots\"}").code == 409, "no shots: refused");
    settings::fakeActive().targetWeightG = 36; }

  printf("The cup-weight answer is kept with the last logged shot:\n");
  { g_bar = 9.0; g_cupG = 0; run(20000, true); run(3500, false);
    flow_lab::noteCupG(35.5f);
    CHECK(fabs((float)status(server)["log"]["shots"][0]["cupG"] - 35.5f) < 0.01, "kept");
    flow_lab::noteCupG(40.0f);
    CHECK(fabs((float)status(server)["log"]["shots"][0]["cupG"] - 35.5f) < 0.01, "a second answer does not overwrite it");
    g_cupG = 0; run(20000, true); run(1000, false); flow_lab::noteCupG(37.0f); run(2500, false);
    CHECK(fabs((float)status(server)["log"]["shots"][1]["cupG"] - 37.0f) < 0.01, "answered before the log was finished: still kept with that shot");
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"log\",\"on\":false}"); g_bar = 0.8; }

  printf("LOG SHOTS stays on, and the shots are kept through a restart (Skorch, 2026-12-21):\n");
  { server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"clear\"}");
    settings::fakeActive().predictTune = false;
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"log\",\"on\":true}");
    CHECK(settings::active().logShots, "LOG SHOTS is a saved setting");
    CHECK(!settings::active().predictTune, "with the load cell answering, the cup question stays off");
    g_bar = 9.0; g_cupG = 0; run(20000, true); run(3500, false);
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"cup\",\"shot\":0,\"grams\":34.5}");
    const int firstFile = status(server)["log"]["shots"][0]["file"];
    struct stat st; CHECK(stat((fakeState().root + "/shots.json").c_str(), &st) == 0, "the list is in shots.json on the card");
    { WebServer again; flow_lab::begin(again); }                // as at the next start-up
    flow_lab::begin(server);
    auto d = status(server); JsonArray s = d["log"]["shots"];
    CHECK(d["log"]["on"] == true && s.size() == 1 && fabs((float)s[0]["cupG"] - 34.5f) < 0.01 && (float)s[0]["pumpedG"] > 0,
          "after a restart: still on, the shot and its cup weight are back");
    g_cupG = 0; run(20000, true); run(3500, false);
    CHECK((int)status(server)["log"]["shots"][1]["file"] == firstFile + 1, "the next shot's file follows on");
    printf("No scale: LOG SHOTS turns the cup question on, and it is asked after each logged shot:\n");
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"log\",\"on\":false}");
    fakeLoadCellValid(false); scale::forgetLoadCell();
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"log\",\"on\":true}");
    CHECK(settings::active().logShots && settings::active().predictTune, "no scale: ask the cup weight is switched on too");
    run(20000, true); run(3500, false);
    CHECK(shot::tuneAskPending(), "after the shot, the cup weight is asked (predicted weight off)");
    flow_lab::noteCupG(33.0f); shot::clearTuneAsk();
    d = status(server); s = d["log"]["shots"];
    CHECK(s.size() == 3 && fabs((float)s[2]["cupG"] - 33.0f) < 0.01 && (float)s[2]["scaleG"] < 0, "the answer is that shot's cup weight");
    server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"log\",\"on\":false}");
    settings::fakeActive().predictTune = false;
    fakeLoadCellValid(true); fakeLoadCellSample(0); g_bar = 0.8; }

  printf("BUILT-IN: back to Skorch's numbers:\n");
  { CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"builtIn\"}").code == 200 && predict::usingBuiltIn(), "built-in numbers");
    struct stat st; CHECK(stat((fakeState().root + "/predict.json").c_str(), &st) != 0, "predict.json deleted");
    CHECK(status(server)["model"]["builtIn"] == true, "the page says so"); }

  CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"clear\"}").code == 200 && status(server)["flow"]["results"].size() == 0, "clear");
  CHECK(server.request(HTTP_POST, "/api/flowtest", {}, "{\"action\":\"dance\"}").code == 400, "an unknown action is refused");

  if (system(("rm -rf " + fakeState().root).c_str()) != 0) printf("(could not delete the test card folder)\n");
  if (failures) { printf("%d flow test check(s) FAILED\n", failures); return 1; }
  printf("All flow test checks passed\n");
  return 0;
}
