#include <Arduino.h>
#include <ArduinoJson.h>
#include <dimmable_light.h>
#include <PID_v1.h>
#include <max6675.h>
#include <WebServer.h>
#include <math.h>
#include <vector>
#include "ble_scale.h"
#include "config.h"
#include "faults.h"
#include "pins.h"
#include "profile.h"
#include "storage.h"
#include "pressure.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "tank.h"
#include "temperature.h"
#include "web_api.h"
#include "predict.h"
#include "control.h"
#include "wifi_mode.h"
namespace settings { Settings& fakeActive(); LiveSettings& fakeLive(); }
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); void fakeLoadCellReset(); void fakeBle(bool, float);
std::vector<AlertEvent>& fakeAlertEvents();
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)

int main() {
  settings::load(); temperature::begin(); pump::begin(); pressure::begin(); shot::begin(); faults::begin();
  pinInputs()[pins::kDimmerSync] = 1; for (int i = 0; i < 200; i++) { fakeNow()++; shot::update(fakeNow()); }   // started with the brew switch off (V2.3.17)

  WebServer server; web_api::registerRoutes(server);
  printf("Old (version 1) addresses are gone (removed 2026-12-02):\n");
  { const char* old[] = {"/getValues", "/temp", "/pressure", "/adjust", "/getConfig", "/saveConfig"};
    for (auto path : old) CHECK(!server.hasRoute(path, HTTP_GET) && !server.hasRoute(path, HTTP_POST), path); }
  { auto a = server.request(HTTP_POST, "/api/adjust", {}, "{\"parameter\":\"targetWeightG\",\"delta\":-6}"); CHECK(a.code == 200 && settings::active().targetWeightG == 30, "/api/adjust targetWeightG -6 -> 30");
    a = server.request(HTTP_POST, "/api/adjust", {}, "{\"parameter\":\"preinfusionS\",\"delta\":2}"); CHECK(a.code == 200 && settings::live().preinfusionS == 10, "/api/adjust preinfusionS +2 -> 10"); }

  printf("Standard interface:\n");
  { auto r = server.request(HTTP_GET, "/api/status"); JsonDocument d;
    CHECK(r.code == 200 && !deserializeJson(d, r.body), "status is valid JSON");
    const char* keys[] = {"temperatureC", "targetTempC", "heaterOn", "steaming", "pressureBar", "pumpPower", "shotState", "shotSeconds", "brewSwitchOn", "valveReleased", "scaleOn", "scaleSource", "scaleTrust", "weightG", "settings", "live"};
    for (auto k : keys) CHECK(!d[k].isNull(), k);
    CHECK(d["firmware"] == config::kFirmwareVersion && strncmp(d["firmware"].as<const char*>(), "V2.", 3) == 0, "firmware version from config.h");
    CHECK(d["memory"]["freeBytes"] == 150000 && d["memory"]["lowestFreeBytes"] == 120000 && d["memory"]["loopStackSpareBytes"] == 1500 && d["memory"]["scaleStackSpareBytes"] == 3000 && d["memory"]["loadCellStackSpareBytes"] == 2000, "memory readings: free, lowest, and the spare stack of the loop and both scale tasks");
    CHECK(d["fault"].isNull() && d["faultName"].isNull(), "fault codes are not in the data feed (decision on item 11)");
    CHECK(d["shotState"] == "idle" && d["settings"]["targetWeightG"] == 30 && d["live"]["preinfusionS"] == 10, "values come through under the standard names");
    auto a = server.request(HTTP_POST, "/api/adjust", {}, "{\"parameter\":\"weightOffsetG\",\"delta\":2}"); CHECK(a.code == 200 && a.body == "{\"ok\":true}" && settings::active().weightOffsetG == 3, "POST /api/adjust");
    a = server.request(HTTP_POST, "/api/adjust", {}, "{\"parameter\":\"targetweight\",\"delta\":2}"); CHECK(a.code == 400, "old names are not accepted on the new interface");
    a = server.request(HTTP_POST, "/api/adjust", {}, "{\"parameter\":\"bloomS\"}"); CHECK(a.code == 400, "missing delta refused");
    // (the settings stand-in adds without clamping; the real clamp is in settings_test)
    { const int before = settings::live().bloomS;
      a = server.request(HTTP_POST, "/api/adjust", {}, "{\"parameter\":\"bloomS\",\"delta\":2147483647}");
      CHECK(a.code == 200 && settings::live().bloomS == before + 1000, "a huge delta arrives capped at 1000, wider than any range, so it cannot overflow on the way (MN-10)");
      a = server.request(HTTP_POST, "/api/adjust", {}, "{\"parameter\":\"bloomS\",\"delta\":-2147483647}");
      CHECK(a.code == 200 && settings::live().bloomS == before, "and a huge negative one at -1000"); }
    a = server.request(HTTP_POST, "/api/adjust", {}, "[1]"); CHECK(a.code == 400, "not an object refused");
    a = server.request(HTTP_POST, "/api/adjust", {}, "garbage"); CHECK(a.code == 400, "not JSON refused");
    CHECK(d["steaming"] == false && d["steam"]["state"] == "off" && d["steam"]["pumpHeld"] == false && d["steam"]["boilerBar"].is<float>(), "brewing: steam off, and the pressure in the boiler");
    a = server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"steamOn\"}"); CHECK(a.code == 200 && temperature::steamMode(), "POST /api/command steamOn");
    { analogValues()[pins::kPressureSensor] = 683; JsonDocument st; deserializeJson(st, server.request(HTTP_GET, "/api/status").body); analogValues()[pins::kPressureSensor] = 0;   // 683 of 4095: 2.0 bar
      CHECK(st["steaming"] == true && st["steam"]["state"] == "heating" && st["targetTempC"] == 135 && st["steam"]["boilerBar"] == 2.0 && st["pressureBar"] == 0, "steaming: how far it is, and the pressure in the boiler (the one on the dial stays 0)"); }
    a = server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"steamOff\"}"); CHECK(a.code == 200 && !temperature::steamMode(), "steamOff");
    a = server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"explode\"}"); CHECK(a.code == 400, "unknown command refused");
    CHECK(!server.hasRoute("/api/adjust", HTTP_GET), "changes need POST: GET /api/adjust has no route");
    a = server.request(HTTP_GET, "/api/config"); CHECK(a.code == 500 || a.code == 200, "config route answers");
    a = server.request(HTTP_POST, "/api/wifi", {}, "{\"ssid\":\"MyNet\",\"password\":\"secret123\"}");
    CHECK(a.code == 200 && a.body.find("\"tryId\":1") != String::npos && wifi_mode::tryState() == wifi_mode::TryState::kTrying, "POST /api/wifi saves and starts a try (tryId 1)");
    CHECK(server.request(HTTP_POST, "/api/wifi", {}, "{\"ssid\":\"\",\"password\":\"secret123\"}").code == 400, "/api/wifi: an empty name is refused");
    CHECK(server.request(HTTP_POST, "/api/wifi", {}, "{\"ssid\":\"MyNet\",\"password\":\"short\"}").code == 400, "/api/wifi: a password under 8 characters is refused");
    CHECK(server.request(HTTP_POST, "/api/wifi", {}, "{\"ssid\":\"OpenNet\",\"password\":\"\"}").code == 200, "/api/wifi: no password (an open network) is allowed");
    a = server.request(HTTP_POST, "/api/calibrate", {}, "{\"knownWeightG\":100}"); fakeLoadCellValid(true); CHECK(a.code == 202 || a.code == 409, "calibrate answers 202 started or 409 with a reason");
    a = server.request(HTTP_POST, "/api/calibrate", {}, "{\"knownWeightG\":\"heavy\"}"); CHECK(a.code == 400, "calibrate needs a number");
    a = server.request(HTTP_GET, "/api/limits"); JsonDocument lim; CHECK(a.code == 200 && !deserializeJson(lim, a.body) && lim["settings"].size() == 19 && lim["live"].size() == 4, "limits: 19 saved (valveRelayHigh V2.4.8, valveRelay and tankLitres V2.4.0, weightOn, predictTrimG and predictTune 2026-12-11, predictOn 2026-12-20, logShots and predictLearned 2026-12-21) and 4 live settings");
    CHECK(lim["settings"][0]["key"] == "pidKp" && lim["settings"][0]["default"] == 75 && lim["settings"][0]["min"] == 0 && lim["settings"][0]["max"] == 500, "Kp default, min and max come from the table");
    CHECK(lim["settings"][9]["key"] == "loadCellFactor" && lim["settings"][9]["allowZero"] == false && lim["wifi"]["ssidMaxLength"] == 32 && lim["wifi"]["passwordMaxLength"] == 63, "load cell factor may not be zero; Wi-Fi length limits");
    a = server.request(HTTP_GET, "/api/calibration"); JsonDocument c; CHECK(a.code == 200 && !deserializeJson(c, a.body) && !c["state"].isNull() && !c["message"].isNull() && !c["factor"].isNull(), "calibration status");

    printf("Scale shown between shots follows the scales:\n");
    { JsonDocument st;
      fakeBle(true, 12.5f); fakeLoadCellValid(true);
      deserializeJson(st, web_api::statusJson()); CHECK(st["scaleSource"] == "bluetooth", "Bluetooth scale connected: bluetooth (it wins over the load cell, as in a shot)");
      fakeBle(false, 0); st.clear();
      deserializeJson(st, web_api::statusJson()); CHECK(st["scaleSource"] == "loadCell", "Bluetooth scale disconnected: load cell, without pulling a shot");
      fakeLoadCellValid(false); scale::forgetLoadCell(); st.clear();
      deserializeJson(st, web_api::statusJson()); CHECK(st["scaleSource"] == "none", "neither: none");
      CHECK(st["scaleOn"] == false && st["scaleWaiting"] == false && st["flushMode"] == false && st["scaleCheck"].is<const char*>(), "status has scaleWaiting, flushMode and scaleCheck");
      shot::setFlushMode(true); st.clear(); deserializeJson(st, web_api::statusJson()); CHECK(st["flushMode"] == true, "flush mode shows in the status"); shot::setFlushMode(false);
      // predicted weight (2026-12-11)
      CHECK(st["weightOn"] == true && st["settings"]["weightOn"] == true && st["predictReady"].is<bool>() && st["predictedG"].is<float>() && st["pumpedG"].is<float>(), "status has weightOn, predictReady, predictedG and pumpedG");
      predict::overrideReadyForTests(true); st.clear(); deserializeJson(st, web_api::statusJson());
      CHECK(st["scaleSource"] == "predict" && st["scaleOn"] == true, "no scale, predicted weight set up: source predict, and a weight to show");
      control::run(control::Command::kWeightOff); st.clear(); deserializeJson(st, web_api::statusJson());
      CHECK(st["weightOn"] == false && st["scaleSource"] == "none" && st["scaleOn"] == false, "weightOff command: weighing off, nothing to show");
      control::run(control::Command::kWeightOn); st.clear(); deserializeJson(st, web_api::statusJson());
      CHECK(st["weightOn"] == true && st["scaleSource"] == "predict", "weightOn command: back on");
      control::Command cmd; CHECK(control::parseCommand("weightOn", &cmd) && cmd == control::Command::kWeightOn && control::parseCommand("weightOff", &cmd), "weightOn and weightOff are known commands");
      predict::overrideReadyForTests(false);
      fakeLoadCellValid(true); }

    printf("Alerts (/api/alerts):\n");
    faults::begin(); fakeAlertEvents().clear();
    a = server.request(HTTP_GET, "/api/alerts"); JsonDocument al;
    CHECK(a.code == 200 && !deserializeJson(al, a.body) && al["lastId"] == 0 && al["active"].size() == 0 && al["events"].size() == 0, "nothing to report: lastId 0, empty lists");
    fakeNow() = 101000;
    fakeAlertEvents().push_back({41, 96000, BeepKind::kGoodNews, 2});
    fakeAlertEvents().push_back({42, 98000, BeepKind::kHeadsUp, 1});
    fakeAlertEvents().push_back({43, 100000, BeepKind::kError, 3});
    faults::raise(FaultCode::kNoTemperature);
    a = server.request(HTTP_GET, "/api/alerts"); al.clear();
    CHECK(a.code == 200 && a.type == "application/json" && !deserializeJson(al, a.body), "valid JSON");
    CHECK(al["lastId"] == 43 && al["events"].size() == 3, "lastId and three events");
    CHECK(al["events"][0]["id"] == 41 && al["events"][0]["kind"] == "goodNews" && al["events"][0]["number"] == 2 && al["events"][0]["code"] == "" && al["events"][0]["agoS"] == 5, "good news: no code letter, 5 s ago");
    CHECK(al["events"][1]["kind"] == "headsUp" && al["events"][1]["code"] == "H1" && al["events"][1]["title"] == "heads-up" && al["events"][1]["advice"] == "heads-up advice", "heads-up H1 with title and advice");
    CHECK(al["events"][2]["kind"] == "error" && al["events"][2]["code"] == "E3" && al["events"][2]["agoS"] == 1, "error E3, oldest first order kept");
    CHECK(al["active"].size() == 1 && al["active"][0]["id"] == 43 && al["active"][0]["code"] == "E3" && al["active"][0]["number"] == 3 && al["active"][0]["title"] == "fault" && al["active"][0]["advice"] == "fault advice"
          && al["active"][0]["forS"] == 100 && al["active"][0]["latched"] == false, "the active error with its title, advice and how long it has been on");
    fakeAlertEvents().push_back({44, 100500, BeepKind::kHeadsUp, 7});
    fakeAlertEvents().push_back({45, 100800, BeepKind::kHeadsUp, 8});
    a = server.request(HTTP_GET, "/api/alerts"); al.clear(); deserializeJson(al, a.body);
    CHECK(al["events"].size() == 5 && al["events"][3]["code"] == "H7" && al["events"][4]["code"] == "H8",
          "heads-ups H7 (memory low) and H8 (own Wi-Fi) carry their codes (MN-20)");
    CHECK(!server.hasRoute("/api/alerts", HTTP_POST), "alerts are read only");
    faults::begin(); fakeAlertEvents().clear(); }

  printf("Pressure profiles (/api/profiles, /api/profile):\n");
  { char tmpl[] = "/tmp/wapiXXXXXX"; fakeState().root = mkdtemp(tmpl); storage::begin();
    WebServer ps; web_api::registerRoutes(ps);
    const String example = "{\"name\":\"Bloom 10 to 7\",\"temperatureC\":93,\"stopAtWeightG\":30,\"atWeight\":\"rampDown\",\"steps\":[{\"pressureBar\":3,\"seconds\":8},{\"pump\":\"off\",\"seconds\":5},{\"pressureBar\":10,\"seconds\":5,\"transition\":\"ramp\"}]}";
    auto r = ps.request(HTTP_GET, "/api/profiles"); JsonDocument d;
    CHECK(r.code == 200 && !deserializeJson(d, r.body) && d["selected"] == "" && d["profiles"].size() == 1 && d["profiles"][0] == "Maintenance" && d["builtIn"][0] == "Maintenance", "no profiles yet, only the built-in Maintenance; Classic selected");
    r = ps.request(HTTP_POST, "/api/profile", {}, example); CHECK(r.code == 200 && r.body.find("\"name\":\"Bloom 10 to 7\"") != String::npos, "POST /api/profile saves it");
    r = ps.request(HTTP_POST, "/api/profile", {}, "{\"name\":\"Bad\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":20,\"seconds\":5}]}");
    CHECK(r.code == 400 && r.body.find("step 1") != String::npos, "a bad profile: 400 with the reason");
    r = ps.request(HTTP_GET, "/api/profiles"); d.clear(); deserializeJson(d, r.body); CHECK(d["profiles"].size() == 2 && d["profiles"][1] == "Bloom 10 to 7", "listed");
    for (const char* n : {"Turbo Shot", "apple", "Spring Lever"}) ps.request(HTTP_POST, "/api/profile", {}, String("{\"name\":\"") + n + "\",\"temperatureC\":90,\"steps\":[{\"pressureBar\":6,\"seconds\":5}]}");
    r = ps.request(HTTP_GET, "/api/profiles"); d.clear(); deserializeJson(d, r.body);
    CHECK(d["profiles"].size() == 5 && d["profiles"][0] == "Maintenance" && d["profiles"][1] == "apple" && d["profiles"][2] == "Bloom 10 to 7" && d["profiles"][3] == "Spring Lever" && d["profiles"][4] == "Turbo Shot", "Maintenance first, then alphabetical (V2.4.0)");
    CHECK(ps.request(HTTP_DELETE, "/api/profile", {{"name", "Maintenance"}}).code == 400 && ps.request(HTTP_POST, "/api/profile", {}, "{\"name\":\"Maintenance\",\"temperatureC\":90,\"steps\":[{\"pressureBar\":6,\"seconds\":5}]}").code == 400, "Maintenance cannot be deleted or replaced");
    r = ps.request(HTTP_GET, "/api/profile", {{"name", "Maintenance"}}); d.clear(); deserializeJson(d, r.body); CHECK(r.code == 200 && d["temperatureC"] == 30 && d["steps"][0]["pressureBar"] == 11, "it can be read");
    { ps.request(HTTP_POST, "/api/profiles/select", {}, "{\"name\":\"Maintenance\"}"); CHECK(temperature::targetDisplayC() == 30, "selected: 30 C");
      pinInputs()[pins::kDimmerSync] = 0; shot::update(fakeNow()); r = ps.request(HTTP_GET, "/api/status"); d.clear(); deserializeJson(d, r.body); CHECK(d["maintenanceAsk"] == true, "a shot in Maintenance: the status asks");
      ps.request(HTTP_POST, "/api/command", {}, "{\"command\":\"maintenanceCancel\"}"); r = ps.request(HTTP_GET, "/api/status"); d.clear(); deserializeJson(d, r.body); CHECK(d["maintenanceAsk"] == false && d["shotState"] == "aborted", "cancel over the web");
      ps.request(HTTP_POST, "/api/command", {}, "{\"command\":\"valveRelayOn\"}"); CHECK(!settings::active().valveRelay, "the relay setting is not changed during a shot");
      ps.request(HTTP_POST, "/api/command", {}, "{\"command\":\"valveRelayHigh\"}"); CHECK(!settings::active().valveRelayHigh, "nor which way its jumper is");
      pinInputs()[pins::kDimmerSync] = 1; for (int i = 0; i < 200; i++) { fakeNow()++; shot::update(fakeNow()); }
      ps.request(HTTP_POST, "/api/command", {}, "{\"command\":\"valveRelayOn\"}"); r = ps.request(HTTP_GET, "/api/status"); d.clear(); deserializeJson(d, r.body); CHECK(settings::active().valveRelay && d["settings"]["valveRelay"] == true, "valveRelayOn, and the status shows it");
      ps.request(HTTP_POST, "/api/command", {}, "{\"command\":\"valveRelayOff\"}"); CHECK(!settings::active().valveRelay, "valveRelayOff");
      ps.request(HTTP_POST, "/api/command", {}, "{\"command\":\"valveRelayHigh\"}"); r = ps.request(HTTP_GET, "/api/status"); d.clear(); deserializeJson(d, r.body); CHECK(settings::active().valveRelayHigh && d["settings"]["valveRelayHigh"] == true, "valveRelayHigh (V2.4.8), and the status shows it");
      ps.request(HTTP_POST, "/api/command", {}, "{\"command\":\"valveRelayLow\"}"); CHECK(!settings::active().valveRelayHigh, "valveRelayLow");
      CHECK(fabs(d["loadCellNoiseG"].as<double>() - 0.05) < 0.001, "the status says how noisy the load cell is, to a hundredth of a gram"); }
    r = ps.request(HTTP_GET, "/api/profile", {{"name", "Bloom 10 to 7"}}); d.clear();
    CHECK(r.code == 200 && !deserializeJson(d, r.body) && d["steps"].size() == 3 && d["atWeight"] == "rampDown", "GET /api/profile?name= reads it back");
    CHECK(ps.request(HTTP_GET, "/api/profile", {{"name", "Nope"}}).code == 404, "a missing one: 404");
    { const std::string was = profile::activeName(); const profile::Profile* a = profile::active(); const float wasC = a ? a->temperatureC : 0;       // they share one buffer (V2.3.16)
      r = ps.request(HTTP_GET, "/api/profile", {{"name", "apple"}}); d.clear(); deserializeJson(d, r.body); CHECK(r.code == 200 && std::string(d["name"].as<const char*>()) == "apple" && d["steps"][0]["pressureBar"] == 6, "another profile can be read");
      CHECK(was == profile::activeName() && (!profile::active() || profile::active()->temperatureC == wasC), "and the one in use is untouched"); }
    r = ps.request(HTTP_POST, "/api/profiles/select", {}, "{\"name\":\"Bloom 10 to 7\"}"); CHECK(r.code == 200 && std::string(profile::activeName()) == "Bloom 10 to 7", "selected");
    r = ps.request(HTTP_GET, "/api/status"); d.clear(); deserializeJson(d, r.body);
    CHECK(d["profile"]["name"] == "Bloom 10 to 7" && d["profile"]["step"] == 0 && d["targetTempC"] == 93, "the status shows it, and the brew target is its 93 C");
    CHECK(ps.request(HTTP_POST, "/api/profiles/select", {}, "{\"name\":\"Nope\"}").code == 404 && std::string(profile::activeName()) == "Bloom 10 to 7", "selecting a missing one: 404, the choice stays");
    // a shot starts: no changes allowed
    pinInputs()[pins::kDimmerSync] = 0; shot::update(fakeNow());
    CHECK(ps.request(HTTP_POST, "/api/profiles/select", {}, "{\"name\":\"\"}").code == 409 && ps.request(HTTP_POST, "/api/profile", {}, example).code == 409
          && ps.request(HTTP_DELETE, "/api/profile", {{"name", "Bloom 10 to 7"}}).code == 409, "during a shot: select, save and delete answer 409");
    pinInputs()[pins::kDimmerSync] = 1; for (int i = 0; i < 200; i++) { fakeNow()++; shot::update(fakeNow()); }
    CHECK(!shot::brewSwitchOn(), "(shot over)");
    r = ps.request(HTTP_DELETE, "/api/profile", {{"name", "Bloom 10 to 7"}}); CHECK(r.code == 200 && std::string(profile::activeName()) == "", "deleting the selected profile: Classic");
    CHECK(ps.request(HTTP_DELETE, "/api/profile", {{"name", "Bloom 10 to 7"}}).code == 404, "deleting again: 404");
    system(("rm -rf " + fakeState().root).c_str()); }

  printf("Predicted weight learning (/api/predict, Skorch 2026-12-21):\n");
  { WebServer ts; web_api::registerRoutes(ts);
    CHECK(ts.request(HTTP_POST, "/api/predict", {}, "{\"cupG\":40}").code == 409, "nothing waiting: 409");
    CHECK(ts.request(HTTP_POST, "/api/predict", {}, "{\"skip\":true}").code == 409, "nothing to skip: 409");
    predict::overrideReadyForTests(true); fakeLoadCellValid(false); scale::forgetLoadCell(); fakeBle(false, 0);
    settings::fakeActive().logShots = true; settings::fakeActive().predictTrimG = 0; settings::fakeActive().targetWeightG = 36;
    // learning: a predicted shot at 9 bar is NOT stopped by the prediction; the brew switch ends it
    pinInputs()[pins::kDimmerSync] = 0; analogValues()[pins::kPressureSensor] = (int)(6.0 / 12.0 * 4095);
    bool reached = false;
    for (long i = 0; i < 45000 && !reached; i++) { fakeNow()++; pinInputs()[pins::kDimmerSync] = (fakeNow() % 10 != 9) ? 0 : 1;
      scale::update(fakeNow()); pressure::update(shot::pressureReadable(), fakeNow()); shot::update(fakeNow()); reached = shot::state() == ShotState::kWeightReached; }
    CHECK(!reached && scale::source() == ScaleSource::kPredict && predict::weightG() > 40, "learning: the shot ran past its 36 g on predicted weight, not stopped");
    CHECK(!shot::tuneAskPending(), "not asked while the brew switch is still on");
    pinInputs()[pins::kDimmerSync] = 1; for (int i = 0; i < 300; i++) { fakeNow()++; shot::update(fakeNow()); }
    JsonDocument st; deserializeJson(st, web_api::statusJson());
    CHECK(st["predictAsk"]["pending"] == true && fabs((double)st["predictAsk"]["predictedG"] - predict::weightG()) < 0.05, "brew switch off: the status asks, with the weight it predicted");
    CHECK(st["predictAsk"]["learning"] == true && st["predictAsk"]["need"] == 5 && st["predictAsk"]["report"]["pending"] == false, "and says learning is on, 5 shots needed, no scale report");
    CHECK(ts.request(HTTP_POST, "/api/predict", {}, "{\"cupG\":200}").code == 400 && shot::tuneAskPending(), "more than 30 g off: refused, still asking");
    char five[40]; snprintf(five, sizeof(five), "{\"cupG\":%.2f}", shot::tuneAskTargetG() + 5.0);
    auto a = ts.request(HTTP_POST, "/api/predict", {}, five);
    JsonDocument rep; deserializeJson(rep, a.body);
    CHECK(a.code == 200 && fabs((double)rep["offG"] - 5.0) < 0.06 && rep["need"] == 5 && settings::active().predictTrimG == 0, "answered: says it was 5 g off; no trim any more");
    CHECK(!shot::tuneAskPending() && ts.request(HTTP_POST, "/api/predict", {}, "{\"cupG\":41}").code == 409, "answered: not asked again");
    // under 5 s of pumping: not asked
    pinInputs()[pins::kDimmerSync] = 0;
    for (long i = 0; i < 3000; i++) { fakeNow()++; pinInputs()[pins::kDimmerSync] = (fakeNow() % 10 != 9) ? 0 : 1; scale::update(fakeNow()); shot::update(fakeNow()); }
    pinInputs()[pins::kDimmerSync] = 1; for (int i = 0; i < 300; i++) { fakeNow()++; shot::update(fakeNow()); }
    CHECK(!shot::tuneAskPending(), "a 3 s shot: not asked");
    // learning off: predicted weight stops the shot, and nothing is asked
    settings::fakeActive().logShots = false;
    pinInputs()[pins::kDimmerSync] = 0; reached = false;
    for (long i = 0; i < 89000 && !reached; i++) { fakeNow()++; pinInputs()[pins::kDimmerSync] = (fakeNow() % 10 != 9) ? 0 : 1;
      scale::update(fakeNow()); pressure::update(shot::pressureReadable(), fakeNow()); shot::update(fakeNow()); reached = shot::state() == ShotState::kWeightReached; }
    CHECK(reached && predict::weightG() >= 36.0 && predict::weightG() < 37.6, "learning off: the shot stops at its 36 g on predicted weight");
    pinInputs()[pins::kDimmerSync] = 1; for (int i = 0; i < 300; i++) { fakeNow()++; shot::update(fakeNow()); }
    CHECK(!shot::tuneAskPending(), "learning off: never asks");
    predict::overrideReadyForTests(false); fakeLoadCellValid(true); settings::fakeActive().predictTrimG = 0; }

  // MN-05 (V2.4.1): any website open in a browser at home could press the machine's buttons
  printf("Requests sent by other websites:\n");
  // the water tank (tank.h, 2026-12-23)
  { WebServer tk; web_api::registerRoutes(tk);
    auto post = [&](const char* body) { return tk.request(HTTP_POST, "/api/tank", {}, body); };
    auto water = [&]() { JsonDocument s; deserializeJson(s, tk.request(HTTP_GET, "/api/status").body); return s; };
    settings::fakeActive().tankLitres = 2.1f; settings::fakeActive().pidOnly = false;
    storage::end(); CHECK(!storage::isMounted() && post("{\"action\":\"refilled\"}").code == 500 && fabs(tank::leftG() - 2100) < 0.1, "no card: it says it could not be saved, and counts from full all the same");
    char card[] = "/tmp/tankapiXXXXXX"; const std::string oldRoot = fakeState().root; fakeState().root = mkdtemp(card); fakeState().mountOk = true; storage::begin();
    { auto s = water(); CHECK(s["tank"]["on"] == true && fabs((float)s["tank"]["leftL"] - 2.1f) < 0.001 && s["tank"]["low"] == false && s["tank"]["ask"] == false && fabs((float)s["settings"]["tankLitres"] - 2.1f) < 0.001, "the tank is in the status, and its size with the settings"); }
    { auto a = post("{\"action\":\"left\",\"part\":0.1}"); auto s = water(); CHECK(a.code == 200 && fabs((float)s["tank"]["leftL"] - 0.21f) < 0.001 && s["tank"]["low"] == true, "a tenth is left: 0.21 l, low"); }
    CHECK(post("{\"action\":\"left\",\"part\":1}").code == 400 && post("{\"action\":\"left\",\"part\":-1}").code == 400 && post("{\"action\":\"left\"}").code == 400 && post("{\"action\":\"drain\"}").code == 400 && post("{}").code == 400, "a part outside 0 to 1, none at all, or an unknown action: refused");
    CHECK(fabs(tank::leftG() - 210) < 1, "and nothing changed");
    // a shot with the tank low: it asks, and each answer does what it says
    const bool wasOn = settings::active().weightOn; settings::fakeActive().weightOn = false; tk.request(HTTP_POST, "/api/profiles/select", {}, "{\"name\":\"\"}"); shot::setWaterCheck(tank::mustAsk);
    auto sw = [&](bool on, int ms) { for (int i = 0; i < ms; i++) { fakeNow() += 1; pinInputs()[pins::kDimmerSync] = on ? ((fakeNow() % 10 != 9) ? 0 : 1) : 1; shot::update(fakeNow()); } };
    sw(false, 300); fakeNow() += 60000; sw(true, 100); CHECK(water()["tank"]["ask"] == true && water()["shotState"] == "hold", "tank low, brew switch on: the status asks");
    CHECK(post("{\"action\":\"cancel\"}").code == 200, "cancel"); sw(true, 100); CHECK(water()["tank"]["ask"] == false && water()["shotState"] == "aborted", "the shot is off"); sw(false, 300);
    fakeNow() += 60000; sw(true, 100); CHECK(post("{\"action\":\"continue\"}").code == 200, "continue"); sw(true, 100); CHECK(water()["tank"]["ask"] == false && water()["shotState"] == "preinfusion" && tank::low() && water()["tank"]["remindIn"] == 1, "the shot runs, the tank still counts as low, and the next one asks"); sw(false, 300); tank::putOff(0);
    CHECK(post("{\"action\":\"continue\",\"shots\":0}").code == 400 && post("{\"action\":\"continue\",\"shots\":21}").code == 400 && tank::remindIn() == 0, "a reminder in no shots, or in 21: refused");
    fakeNow() += 60000; sw(true, 100); CHECK(post("{\"action\":\"continue\",\"shots\":3}").code == 200, "not empty yet, remind me in 3"); sw(true, 100); CHECK(water()["shotState"] == "preinfusion" && water()["tank"]["remindIn"] == 3 && water()["tank"]["low"] == true, "the shot runs, and the status says when it asks again"); sw(false, 300); tank::putOff(0);
    fakeNow() += 60000; sw(true, 100); sw(false, 5000); CHECK(water()["tank"]["ask"] == true && water()["brewSwitchOn"] == false && water()["shotState"] == "idle", "the brew switch goes off with no answer: the question stays");
    CHECK(post("{\"action\":\"left\",\"part\":0}").code == 200 && water()["tank"]["ask"] == false && tank::leftG() < 0.5f, "it's empty: the question is answered"); sw(true, 100); CHECK(water()["tank"]["ask"] == true && water()["shotState"] == "hold", "and a shot straight after that still asks: it has not been filled");
    CHECK(post("{\"action\":\"left\",\"part\":0}").code == 200, "it's empty, with a shot waiting"); sw(true, 100); CHECK(water()["tank"]["ask"] == false && water()["shotState"] == "aborted", "the shot is off"); sw(false, 300);
    fakeNow() += 60000; sw(true, 100); CHECK(post("{\"action\":\"refilled\"}").code == 200, "refilled, with a shot waiting"); sw(true, 100); CHECK(water()["tank"]["ask"] == false && water()["shotState"] == "preinfusion" && tank::leftG() > 2090, "the count is full, and the shot starts"); sw(false, 300); tank::tellLeft(0.1f);
    fakeNow() += 60000; sw(true, 100); CHECK(post("{\"action\":\"left\",\"part\":0.05}").code == 200, "hardly any left"); sw(true, 100); CHECK(water()["tank"]["ask"] == true, "still low: it goes on asking");
    CHECK(post("{\"action\":\"left\",\"part\":0.5}").code == 200, "half is left"); sw(true, 100); CHECK(water()["shotState"] == "preinfusion" && fabs(tank::leftG() - 1050) < 1, "half is plenty: the shot starts"); sw(false, 300);
    CHECK(post("{\"action\":\"refilled\"}").code == 200 && fabs(tank::leftG() - 2100) < 0.1, "refilled: full");
    settings::fakeActive().tankLitres = 0; CHECK(post("{\"action\":\"refilled\"}").code == 409 && water()["tank"]["on"] == false, "no tank size: nothing to refill"); settings::fakeActive().tankLitres = 2.1f;
    shot::setWaterCheck(nullptr); settings::fakeActive().weightOn = wasOn;
    storage::end(); if (system((std::string("rm -rf ") + card).c_str()) != 0) printf("(could not delete the test card folder)\n"); fakeState().root = oldRoot; }

  { web_api::registerRoutes(server);                 // the handlers answer on the last server registered: this one again
    const char* keep[] = {"Origin"}; server.collectHeaders(keep, 1);
    const std::map<String, String> bad = {{"Host", "discreet.local"}, {"Origin", "https://bad.example"}};
    const int bloom = settings::live().bloomS; temperature::steam(false);
    server.testHeaders(bad);
    auto r = server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"steamOn\"}"); CHECK(r.code == 403 && !temperature::steamMode(), "another website can't turn steam on");
    r = server.request(HTTP_POST, "/api/adjust", {}, "{\"parameter\":\"bloomS\",\"delta\":1}"); CHECK(r.code == 403 && settings::live().bloomS == bloom, "or change a setting");
    CHECK(server.request(HTTP_POST, "/api/config", {}, "{\"brewTempC\":20}").code == 403 && server.request(HTTP_POST, "/api/wifi", {}, "{\"ssid\":\"x\"}").code == 403, "or save the settings or the Wi-Fi");
    CHECK(server.request(HTTP_POST, "/api/profile", {}, "{}").code == 403 && server.request(HTTP_DELETE, "/api/profile", {{"name", "x"}}).code == 403 && server.request(HTTP_POST, "/api/profiles/select", {}, "{\"name\":\"\"}").code == 403, "or touch the profiles");
    CHECK(server.request(HTTP_GET, "/api/status").code == 200, "reading is not affected");
    server.testHeaders({{"Host", "discreet.local"}, {"Origin", "null"}}); CHECK(server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"steamOn\"}").code == 403, "a page that hides where it came from is refused too");
    server.testHeaders({{"Host", "discreet.local"}, {"Origin", "http://discreet.local.bad.example"}}); CHECK(server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"steamOn\"}").code == 403, "a name that only starts the same is refused");
    server.testHeaders({{"Host", "192.168.4.1"}, {"Origin", "http://192.168.4.1"}}); CHECK(server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"steamOff\"}").code == 200, "the machine's own page works, on its own network too");
    server.testHeaders({{"Host", "Discreet.local"}, {"Origin", "http://discreet.local"}}); CHECK(server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"steamOff\"}").code == 200, "capital letters don't matter");
    server.testHeaders({{"Host", "192.168.1.22"}}); CHECK(server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"steamOff\"}").code == 200, "the touchscreen and curl send no Origin: as before");
    server.testHeaders({}); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All web API checks passed\n", failures); return failures ? 1 : 0;
}
