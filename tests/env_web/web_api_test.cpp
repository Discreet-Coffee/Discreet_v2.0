#include <Arduino.h>
#include <ArduinoJson.h>
#include <dimmable_light.h>
#include <PID_v1.h>
#include <max6675.h>
#include <WebServer.h>
#include <vector>
#include "ble_scale.h"
#include "config.h"
#include "faults.h"
#include "pins.h"
#include "pressure.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "temperature.h"
#include "web_api.h"
#include "web_legacy.h"
namespace settings { Settings& fakeActive(); LiveSettings& fakeLive(); }
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); void fakeLoadCellReset(); void fakeBle(bool, float);
std::vector<AlertEvent>& fakeAlertEvents();
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)

// ---- the prototype's data feed code, copied as it was, driven by the same numbers ----
static String oldGetValues(double setpoint, double offset, int preinftime, int bloomtime, double currentPressure, int pumppower, int pressuresetpoint, int actime, double input,
                           double Kp, double Ki, double Kd, double steamSetpoint, bool scaleConnected, float scaleWeight, bool loadCellValid, float loadCellWeight, double targetWeight, double weightOffset, int PrePressureSetpoint) {
  String brewTemp;
  StaticJsonDocument<1024> doc;        // 512 on the 32 bit ESP32; this computer's pointers are twice the size, so it needs more room for the same values
  doc["setpoint"] = int(setpoint - offset); doc["preinftime"] = preinftime; doc["bloomtime"] = bloomtime; doc["pressure"] = currentPressure; doc["pumppower"] = pumppower;
  doc["pressuresetpoint"] = int(pressuresetpoint); doc["actime"] = actime; doc["temp"] = input - offset; doc["Kp"] = Kp; doc["Ki"] = Ki; doc["Kd"] = Kd;
  doc["brewTemp"] = brewTemp; doc["steamSetpoint"] = steamSetpoint;
  if (scaleConnected) { doc["weight"] = scaleWeight; doc["scaleOn"] = true; } else if (loadCellValid) { doc["weight"] = loadCellWeight; doc["scaleOn"] = true; } else { doc["weight"] = 0; doc["scaleOn"] = false; }
  doc["targetweight"] = targetWeight; doc["weightoffset"] = weightOffset; doc["prepressure"] = PrePressureSetpoint;
  String response; serializeJson(doc, response); return response; }
static String oldTemp(double input, double offset, double setpoint, double currentPressure) { StaticJsonDocument<128> doc; doc["temp"] = input - offset; doc["setpoint"] = setpoint - offset; doc["pressure"] = currentPressure; String r; serializeJson(doc, r); return r; }
static String oldPressure(double p) { char t[24]; snprintf(t, sizeof t, "%.2f", p); return t; }

int main() {
  settings::load(); temperature::begin(); pump::begin(); pressure::begin(); shot::begin(); faults::begin();
  srand(4242); uint32_t T = 9000000;

  printf("Old data feed against the new one (random machine states):\n");
  { long same = 0, diff = 0; bool shown = false;
    for (int i = 0; i < 4000; i++) {
      Settings& a = settings::fakeActive(); LiveSettings& l = settings::fakeLive();
      float kps[] = {75, 48, 0.1f, 3.5f, 199.9f, 500}; a.pidKp = kps[rand() % 6]; a.pidKi = (rand() % 2000) / 10.0f; a.pidKd = (float)(rand() % 200);
      a.tempOffsetC = (float)(rand() % 16); a.steamTempC = (float)(120 + rand() % 31); a.brewTempC = (float)(10 + rand() % 87); a.targetWeightG = (float)(rand() % 101); a.weightOffsetG = (float)(rand() % 21);
      l.preinfusionS = rand() % 21; l.bloomS = rand() % 21; l.extractionPressureBar = 3 + rand() % 11; l.preinfusionPressureBar = 1 + rand() % 9;
      temperature::begin(); ThermoFake::value() = 20.0 + (rand() % 14000) / 100.0; PidFake::forced() = 0; T += 300; fakeNow() = T; temperature::update(T);
      if (rand() % 3 == 0) temperature::steam(true); if (rand() % 3 == 0) temperature::adjustBrewTarget((rand() % 40) - 20);
      pump::startAt(3 + rand() % 11); if (rand() % 2) pump::boost();
      analogValues()[pins::kPressureSensor] = rand() % 4096; pressure::begin(); pressure::update(true, T + 100); pressure::update(true, T + 200);
      int kind = rand() % 3; float w = (rand() % 6000) / 100.0f - 5.0f; fakeLoadCellReset(); fakeBle(false, 0);
      if (kind == 0) fakeBle(true, w); else if (kind == 1) { fakeLoadCellSample(w); } else fakeLoadCellValid(false);
      double off = a.tempOffsetC; double input = temperature::sensorC(); double setpoint = temperature::targetSensorC();
      float scaleWeight = (kind == 0) ? w : 0; float lcW = (kind == 1) ? w : 0;
      String oldJ = oldGetValues(setpoint, off, l.preinfusionS, l.bloomS, pressure::bar(), pump::power(), l.extractionPressureBar, (int)shot::shotSeconds(), input, a.pidKp, a.pidKi, a.pidKd, a.steamTempC + off,
                                 kind == 0, scaleWeight, kind == 1, lcW, a.targetWeightG, a.weightOffsetG, l.preinfusionPressureBar);
      String newJ = web_legacy::valuesJson();
      if (oldJ == newJ) same++; else { diff++; if (!shown) { shown = true; printf("first difference:\n  old %s\n  new %s\n", oldJ.c_str(), newJ.c_str()); } }
      CHECK(web_legacy::tempJson() == oldTemp(input, off, setpoint, pressure::bar()), "/temp identical");
      CHECK(web_legacy::pressureText() == oldPressure(pressure::bar()), "/pressure identical");
      fakeLoadCellValid(true);
    }
    CHECK(diff == 0, "/getValues identical to the prototype's"); printf("  %ld states compared, %ld differences\n", same + diff, diff); }
  settings::load(); fakeLoadCellReset(); fakeBle(false, 0);

  WebServer server; web_legacy::registerRoutes(server); web_api::registerRoutes(server);
  printf("Old addresses (touchscreen):\n");
  { auto r = server.request(HTTP_GET, "/getValues"); DynamicJsonDocument d(1024); CHECK(r.code == 200 && r.type == "application/json" && !deserializeJson(d, r.body) && d.containsKey("targetweight") && d.containsKey("prepressure") && d.containsKey("scaleOn"), "/getValues answers with the old names");
    auto a = server.request(HTTP_GET, "/adjust", {{"var", "targetweight"}, {"val", "-6"}}); CHECK(a.code == 200 && a.body == "OK" && settings::active().targetWeightG == 30, "/adjust?var=targetweight&val=-6 -> 30");
    server.request(HTTP_GET, "/adjust", {{"var", "preinftime"}, {"val", "2"}}); CHECK(settings::live().preinfusionS == 10, "/adjust preinftime");
    server.request(HTTP_GET, "/adjust", {{"var", "steam"}, {"val", "0"}}); CHECK(temperature::steamMode(), "/adjust steam"); server.request(HTTP_GET, "/adjust", {{"var", "stopsteam"}}); CHECK(!temperature::steamMode(), "/adjust stopsteam");
    a = server.request(HTTP_GET, "/adjust", {{"var", "nonsense"}, {"val", "5"}}); CHECK(a.code == 200 && a.body == "OK", "unknown variable: still answers OK, does nothing");
    a = server.request(HTTP_POST, "/adjust", {{"var", "bloomtime"}, {"val", "1"}}); CHECK(a.code == 200 && settings::live().bloomS == 1, "/adjust answers any method");
    a = server.request(HTTP_GET, "/adjust", {{"var", "bloomtime"}, {"val", "abc"}}); CHECK(a.code == 200 && settings::live().bloomS == 1, "a non-numeric val counts as 0");
    CHECK(server.request(HTTP_GET, "/getConfig").code == 500 || server.request(HTTP_GET, "/getConfig").code == 200, "/getConfig answers"); }

  printf("Standard interface:\n");
  { auto r = server.request(HTTP_GET, "/api/status"); DynamicJsonDocument d(2048);
    CHECK(r.code == 200 && !deserializeJson(d, r.body), "status is valid JSON");
    const char* keys[] = {"temperatureC", "targetTempC", "heaterOn", "steaming", "pressureBar", "pumpPower", "shotState", "shotSeconds", "brewSwitchOn", "valveReleased", "scaleOn", "scaleSource", "scaleTrust", "weightG", "settings", "live"};
    for (auto k : keys) CHECK(d.containsKey(k), k);
    CHECK(!d.containsKey("fault") && !d.containsKey("faultName"), "fault codes are not in the data feed (decision on item 11)");
    CHECK(d["shotState"] == "idle" && d["settings"]["targetWeightG"] == 30 && d["live"]["preinfusionS"] == 10, "values come through under the standard names");
    auto a = server.request(HTTP_POST, "/api/adjust", {}, "{\"parameter\":\"weightOffsetG\",\"delta\":2}"); CHECK(a.code == 200 && a.body == "{\"ok\":true}" && settings::active().weightOffsetG == 3, "POST /api/adjust");
    a = server.request(HTTP_POST, "/api/adjust", {}, "{\"parameter\":\"targetweight\",\"delta\":2}"); CHECK(a.code == 400, "old names are not accepted on the new interface");
    a = server.request(HTTP_POST, "/api/adjust", {}, "{\"parameter\":\"bloomS\"}"); CHECK(a.code == 400, "missing delta refused");
    a = server.request(HTTP_POST, "/api/adjust", {}, "[1]"); CHECK(a.code == 400, "not an object refused");
    a = server.request(HTTP_POST, "/api/adjust", {}, "garbage"); CHECK(a.code == 400, "not JSON refused");
    a = server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"steamOn\"}"); CHECK(a.code == 200 && temperature::steamMode(), "POST /api/command steamOn");
    a = server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"steamOff\"}"); CHECK(a.code == 200 && !temperature::steamMode(), "steamOff");
    a = server.request(HTTP_POST, "/api/command", {}, "{\"command\":\"explode\"}"); CHECK(a.code == 400, "unknown command refused");
    CHECK(!server.hasRoute("/api/adjust", HTTP_GET), "changes need POST: GET /api/adjust has no route");
    a = server.request(HTTP_GET, "/api/config"); CHECK(a.code == 500 || a.code == 200, "config route answers");
    a = server.request(HTTP_POST, "/api/calibrate", {}, "{\"knownWeightG\":100}"); fakeLoadCellValid(true); CHECK(a.code == 202 || a.code == 409, "calibrate answers 202 started or 409 with a reason");
    a = server.request(HTTP_POST, "/api/calibrate", {}, "{\"knownWeightG\":\"heavy\"}"); CHECK(a.code == 400, "calibrate needs a number");
    a = server.request(HTTP_GET, "/api/limits"); DynamicJsonDocument lim(6144); CHECK(a.code == 200 && !deserializeJson(lim, a.body) && lim["settings"].size() == 10 && lim["live"].size() == 4, "limits: 10 saved and 4 live settings");
    CHECK(lim["settings"][0]["key"] == "pidKp" && lim["settings"][0]["default"] == 75 && lim["settings"][0]["min"] == 0 && lim["settings"][0]["max"] == 500, "Kp default, min and max come from the table");
    CHECK(lim["settings"][9]["key"] == "loadCellFactor" && lim["settings"][9]["allowZero"] == false && lim["wifi"]["ssidMaxLength"] == 32 && lim["wifi"]["passwordMaxLength"] == 63, "load cell factor may not be zero; Wi-Fi length limits");
    a = server.request(HTTP_GET, "/api/calibration"); DynamicJsonDocument c(512); CHECK(a.code == 200 && !deserializeJson(c, a.body) && c.containsKey("state") && c.containsKey("message") && c.containsKey("factor"), "calibration status");

    printf("Scale shown between shots follows the scales:\n");
    { DynamicJsonDocument st(4096);
      fakeBle(true, 12.5f); fakeLoadCellValid(true);
      deserializeJson(st, web_api::statusJson()); CHECK(st["scaleSource"] == "bluetooth", "Bluetooth scale connected: bluetooth (it wins over the load cell, as in a shot)");
      fakeBle(false, 0); st.clear();
      deserializeJson(st, web_api::statusJson()); CHECK(st["scaleSource"] == "loadCell", "Bluetooth scale disconnected: load cell, without pulling a shot");
      fakeLoadCellValid(false); st.clear();
      deserializeJson(st, web_api::statusJson()); CHECK(st["scaleSource"] == "none", "neither: none");
      fakeLoadCellValid(true); }

    printf("Alerts (/api/alerts):\n");
    faults::begin(); fakeAlertEvents().clear();
    a = server.request(HTTP_GET, "/api/alerts"); DynamicJsonDocument al(8192);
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
    CHECK(!server.hasRoute("/api/alerts", HTTP_POST), "alerts are read only");
    faults::begin(); fakeAlertEvents().clear(); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All web API checks passed\n", failures); return failures ? 1 : 0;
}
