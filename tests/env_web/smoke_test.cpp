// Whole-firmware smoke test: the real setup() and loop() running on fake hardware.
#include <Arduino.h>
#include <dimmable_light.h>
#include <PID_v1.h>
#include <max6675.h>
#include <HX711.h>
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <vector>
#include "Discreet_V2.0.ino"
#include "ble_scale.h"
#include "load_cell.h"
#include "pins.h"
#include "pretend_boiler.h"
#include "settings.h"
#include "control.h"
#include "loop_guard.h"
#include "web_api.h"
#include "wifi_mode.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
static void put(const char* path, const String& s) { FILE* f = fopen((fakeState().root + path).c_str(), "w"); if (f) { fwrite(s.data(), 1, s.size(), f); fclose(f); } }
static bool has(const char* path) { struct stat st; return stat((fakeState().root + path).c_str(), &st) == 0; }
static void wipe() { system(("rm -rf " + fakeState().root + " && mkdir -p " + fakeState().root).c_str()); }
// decode the buzzer pin into beeps: 'l' long (>=500 ms) or 's' short; groups separated by a quiet gap over 600 ms
static String decode(size_t from) {
  String out; bool on = false; uint32_t t0 = 0, lastOff = 0; bool first = true;
  for (size_t i = from; i < edges().size(); i++) { Edge e = edges()[i];
    if (e.level == 1) { if (!first && e.t - lastOff > 600) out += " "; on = true; t0 = e.t; first = false; }
    else if (on) { out += (e.t - t0 >= 500) ? 'l' : 's'; on = false; lastOff = e.t; } }
  return out; }
static bool headsUpSeen(uint8_t n) { AlertEvent ev[16]; const uint8_t k = faults::recentEvents(ev, 16); for (uint8_t i = 0; i < k; i++) if (ev[i].kind == BeepKind::kHeadsUp && ev[i].number == n) return true; return false; }
static void runLoop(uint32_t ms, double temp = 93.0) { uint32_t end = fakeNow() + ms; while (fakeNow() < end) { fakeNow() += 1; ThermoFake::value() = temp; if (fakeNow() % 100 == 0) load_cell::step(fakeNow()); loop(); } }
static void bootScenario() { wifiApOn() = false; edges().clear(); pinLevels().clear(); pinSeen().clear(); pinModes().clear(); pinDrivenAt().clear(); pinInputs().clear(); pinInputs()[pins::kDimmerSync] = 1; fakeNow() = 100000; fakeState().mountOk = true; wifiUp() = true; HxFake::ready() = true; HxFake::units() = 0; ThermoFake::value() = 93; PidFake::forced() = 0; }

int main(int argc, char** argv) {
  const int only = argc > 1 ? atoi(argv[1]) : 0; int idx = 0;
  char tmpl[] = "/tmp/smokeXXXXXX"; fakeState().root = mkdtemp(tmpl);
  const char* legacy = "{\"ssid\":\"MyNet\",\"password\":\"pw123456\",\"Kp\":80,\"Ki\":6,\"Kd\":55,\"setpoint\":93,\"targetWeight\":36,\"weightOffset\":1,\"offset\":8,\"steamSetpoint\":135,\"PIDonly\":false}";

  idx++; if (only == 0 || only == idx) {
  printf("Boot with a prototype config file, card and Wi-Fi fine:\n");
  { wipe(); put("/config.json", legacy); bootScenario(); setup(); runLoop(8000);
    CHECK(WebServer::collected().size() == 1 && WebServer::collected()[0] == "Origin", "the web server is asked to keep the Origin header, or other websites could not be told apart (web_reply.h)");
    CHECK(pinLevels()[pins::kValveRelay] == HIGH, "valve relay is off after boot");
    CHECK(settings::active().pidKp == 80 && settings::active().tempOffsetC == 8 && std::string(settings::active().wifiSsid) == "MyNet", "settings read from the old config file");
    String beeps = decode(0); printf("  [debug] beeps='%s' fault=%d edges=%zu\n", beeps.c_str(), (int)faults::current(), edges().size()); CHECK(beeps == "s", "a normal start, card and Wi-Fi fine: one short beep, and nothing else");
    CHECK(faults::current() == FaultCode::kNone, "no errors");
    CHECK(temperature::targetDisplayC() == 93, "heater target = saved brew temp");
    CHECK(has("/config.json"), "the settings file is still there");
    PidFake::forced() = 255; runLoop(1000); CHECK(pinLevels()[pins::kHeaterSsr] == HIGH, "heater on before the update");
    pump::runAt(200); ArduinoOTA.fireStart();
    CHECK(pinLevels()[pins::kHeaterSsr] == LOW && DimHistory::last() == 0, "a Wi-Fi update starting switches the heater and the pump off");
    const size_t e9 = edges().size(); ArduinoOTA.fireError(); CHECK(faults::isActive(FaultCode::kUpdateFailed), "it breaks off part way: E9");
    runLoop(3000); CHECK(decode(e9) == "ll" && pinLevels()[pins::kHeaterSsr] == HIGH, "two long beeps, and the old firmware carries on heating");
    { const int looked = ArduinoOTA.handled; runLoop(10); CHECK(ArduinoOTA.handled == looked + 10, "every pass of the loop looks for an update"); }
    printf("What setup() connects, seen from outside:\n");
    { WebServer web; web_files::registerRoutes(web); CHECK(pinLevels()[pins::kHeaterSsr] == HIGH, "heating"); auto r = web.upload("/api/files/upload", "a.js", "1");
      CHECK(r.code == 303 && pinLevels()[pins::kHeaterSsr] == LOW, "a file arriving switches the heater off: the loop stops until it is in"); runLoop(300); CHECK(pinLevels()[pins::kHeaterSsr] == HIGH, "and the loop takes the heater back");
      pinInputs()[pins::kDimmerSync] = 0; runLoop(50); CHECK(shot::brewSwitchOn(), "brew switch on"); r = web.upload("/api/files/upload", "b.js", "1"); CHECK(r.dropped && !has("/b.js"), "during a shot an upload is refused"); pinInputs()[pins::kDimmerSync] = 1; runLoop(300); }
    { runLoop(5000); CHECK(!loop_guard::check(fakeNow() + 900) && pinLevels()[pins::kHeaterSsr] == HIGH, "the loop guard is on, and hears from the loop"); pump::runAt(200);
      CHECK(loop_guard::check(fakeNow() + 1100) && pinLevels()[pins::kHeaterSsr] == LOW && DimHistory::last() == 200, "over a second with no pass of the loop: heater off, pump still on"); pump::stop(); }
    PidFake::forced() = 0; }
  printf("The first moments of a start, before the Wi-Fi (cut off as the settings are read):\n");
  { wipe(); put("/config.tmp", legacy); bootScenario(); pinModes().clear(); fakeState().ops = 0; fakeState().cutAt = 0; bool cut = false; try { setup(); } catch (const PowerCut&) { cut = true; } fakeState().cutAt = -1;
    CHECK(cut, "(cut off at the first thing written to the card)"); CHECK(pinModes()[pins::kHeaterSsr] == OUTPUT && pinLevels()[pins::kHeaterSsr] == LOW, "the heater is driven off already, not left floating for the 10 s the Wi-Fi can take");
    CHECK(pinModes()[pins::kValveRelay] == INPUT && !pinLevels().count(pins::kValveRelay), "and the valve relay's pin is still left alone"); }
  }
  idx++; if (only == 0 || only == idx) {
  printf("Boot without a card:\n");
  { wipe(); bootScenario(); fakeState().mountOk = false; setup(); runLoop(10000);
    String beeps = decode(0); CHECK(beeps.find("ll") == 0, "E5 sounds first: two long");
    CHECK(faults::isActive(FaultCode::kNoSdCard) && settings::active().pidKp == 75, "E5 active, built-in defaults in use");
    CHECK(beeps.find("ss") == String::npos, "no extra heads-up for the missing card"); }
  }
  idx++; if (only == 0 || only == idx) {
  printf("Boot when it can't join your Wi-Fi (V2.2.0: its own network):\n");
  { wipe(); put("/config.json", legacy); bootScenario(); wifiUp() = false; setup(); runLoop(10000);
    CHECK(!faults::isActive(FaultCode::kNoWifi) && decode(0).find("ll ssss") == String::npos, "no E4 any more");
    CHECK(wifiApOn() && wifi_mode::mode() == wifi_mode::Mode::kOwn && wifi_mode::ownReason() == wifi_mode::OwnReason::kCantJoin, "its own network Discreet Coffee is on");
    CHECK(web_api::statusJson().find("\"homeName\":\"MyNet\"") != String::npos && web_api::statusJson().find("pw123456") == String::npos, "the status names the Wi-Fi it is trying, never the password");
    CHECK(headsUpSeen(8) && decode(0).find("ss") != String::npos, "heads-up H8: two short");
    const int b0 = wifiBegins(); runLoop(61000); CHECK(wifiBegins() == b0 + 1, "tries your Wi-Fi again after a minute");
    wifiUp() = true; runLoop(2000);
    CHECK(wifiApOn() && wifi_mode::homeBack() && web_api::statusJson().find("\"homeBack\":true") != String::npos, "your Wi-Fi back: own network still on, and /api/status asks");
    control::Command c; CHECK(control::parseCommand("wifiUseHome", &c), "wifiUseHome is a command"); control::run(c); runLoop(100);
    CHECK(!wifiApOn() && wifi_mode::mode() == wifi_mode::Mode::kHome && web_api::statusJson().find("\"mode\":\"home\"") != String::npos, "SWITCH BACK: own network closed, on your Wi-Fi");
    wifiUp() = false; runLoop(11000); CHECK(wifiApOn() && wifi_mode::ownReason() == wifi_mode::OwnReason::kDropped, "your Wi-Fi drops for 10 s: own network on again");
    // new details from the screen (V2.2.1): saved, tried at once, own network closes once joined
    const char* nw = "{\"wifiSsid\":\"NewNet\",\"wifiPassword\":\"newpass123\"}"; settings::saveFromJson(nw, strlen(nw)); const int b1 = wifiBegins();
    wifi_mode::tryNew(); runLoop(500); CHECK(wifiBegins() == b1 + 1 && wifiApOn(), "the new Wi-Fi is tried straight away, own network still on");
    wifiUp() = true; runLoop(3000); CHECK(wifi_mode::tryState() == wifi_mode::TryState::kJoined && wifiApOn(), "joined; own network kept a little longer for the screen");
    runLoop(16000); CHECK(!wifiApOn() && wifi_mode::mode() == wifi_mode::Mode::kHome && std::string(settings::active().wifiSsid) == "NewNet", "then closed: on the new Wi-Fi, saved in the settings");
    // S3 (Skorch, 2026-12-18): on the own network /api/config sends the home Wi-Fi password blank,
    // and a blank one saved from there keeps it. On the home Wi-Fi nothing changes.
    { WebServer web; web_api::registerRoutes(web);
      fakeSoftApIp() = IPAddress(192, 168, 4, 1); fakeRequestLocalIp() = IPAddress(192, 168, 1, 22);
      auto r = web.request(HTTP_GET, "/api/config");
      CHECK(r.code == 200 && r.body.find("\"wifiPassword\":\"newpass123\"") != String::npos && r.body.find("Hidden") == String::npos, "home Wi-Fi: /api/config sends the password as before");
      fakeRequestLocalIp() = IPAddress(192, 168, 4, 1);
      r = web.request(HTTP_GET, "/api/config");
      CHECK(r.code == 200 && r.body.find("newpass123") == String::npos && r.body.find("\"wifiPassword\":\"\"") != String::npos && r.body.find("\"wifiPasswordHidden\":true") != String::npos && r.body.find("\"wifiSsid\":\"NewNet\"") != String::npos, "own network: the password is sent blank (the name still shows)");
      r = web.request(HTTP_POST, "/api/config", {}, "{\"wifiSsid\":\"NewNet\",\"wifiPassword\":\"\",\"pidKp\":81}");
      CHECK(r.code == 200 && std::string(settings::active().wifiPassword) == "newpass123" && settings::active().pidKp == 81, "own network: saving with it blank keeps the password, the rest saves");
      r = web.request(HTTP_POST, "/api/config", {}, "{\"password\":\"\"}");
      CHECK(std::string(settings::active().wifiPassword) == "newpass123", "also under the old key name");
      r = web.request(HTTP_POST, "/api/config", {}, "{\"wifiPassword\":\"typednew99\"}");
      CHECK(std::string(settings::active().wifiPassword) == "typednew99", "own network: a password typed in is saved (setting up Wi-Fi still works)");
      fakeRequestLocalIp() = IPAddress(192, 168, 1, 22);
      r = web.request(HTTP_POST, "/api/config", {}, "{\"wifiPassword\":\"\"}");
      CHECK(std::string(settings::active().wifiPassword).empty(), "home Wi-Fi: a blank password is saved blank, as before");
      fakeSoftApIp() = IPAddress(); }
  }
  }
  idx++; if (only == 0 || only == idx) {
  printf("Boot with a damaged settings file:\n");
  { wipe(); put("/config.json", String(legacy).substr(0, 50)); put("/config.bak", legacy); bootScenario(); setup(); runLoop(15000);
    CHECK(settings::active().pidKp == 80 && has("/config.json"), "settings recovered from the backup, config.json rebuilt");
    CHECK(headsUpSeen(5) && decode(0).find("ss") != String::npos, "heads-up H5: two short"); }
  { wipe(); put("/config.json", "garbage"); bootScenario(); setup(); runLoop(15000);
    CHECK(settings::active().pidKp == 75 && headsUpSeen(6) && decode(0).find("ss") != String::npos, "nothing readable: defaults, and heads-up H6");
    CHECK(wifiApOn() && wifi_mode::ownReason() == wifi_mode::OwnReason::kNotSet && !headsUpSeen(8), "no Wi-Fi set: its own network, with no H8"); }
  }
  idx++; if (only == 0 || only == idx) {
  // The valve relay is a setting (V2.3.13), off in settings files from before it: once as not fitted, once as fitted, and once
  // with its jumper on H (V2.4.8).
  struct Way { bool fitted, high; };
  for (const Way way : {Way{false, false}, Way{true, false}, Way{true, true}}) { const bool relay = way.fitted; const int on = way.high ? HIGH : LOW, off = way.high ? LOW : HIGH;
  printf("A whole shot with the load cell, the valve relay %s:\n", !relay ? "not fitted" : way.high ? "fitted, its jumper on H" : "fitted");
  { std::string file(legacy); if (way.high) file.insert(1, "\"valveRelayHigh\":true,"); wipe(); put("/config.json", file.c_str()); bootScenario(); setup(); runLoop(15000); size_t e0 = edges().size();
    CHECK(pinSeen()[pins::kValveRelay] == (way.high ? 1 : 2), "from the first moment the relay is only ever told to be off"); CHECK(pinDrivenAt()[pins::kValveRelay] == off, "and that before its pin is made an output");
    CHECK(!settings::active().valveRelay, "an old settings file: relay not fitted"); settings::setValveRelay(relay);
    HxFake::units() = 0; load_cell::step(fakeNow()); 
    // brew switch on, pressure builds, water starts to reach the cup after pre-infusion
    int pressureRaw = 0; long stopMs = -1; bool sawHold = false, sawPreinf = false, sawExtraction = false; uint32_t start = fakeNow();
    for (long ms = 0; ms < 70000; ms++) { fakeNow() += 1; uint32_t now = fakeNow(); ThermoFake::value() = 93;
      pinInputs()[pins::kDimmerSync] = (now % 10 != 9) ? 0 : 1;
      double bar = ms < 1200 ? 0.5 : (ms < 3000 ? 3.0 : 9.0); pressureRaw = (int)(bar / 12.0 * 4095); analogValues()[pins::kPressureSensor] = pressureRaw;
      HxFake::units() = ms < 14000 ? 0.0f : (ms - 14000) * 0.0025f * 1.0f * 1.0f;   // 2.5 g/s once flowing
      if (now % 100 == 0) load_cell::step(now); loop();
      if (shot::state() == ShotState::kHold) sawHold = true; if (shot::state() == ShotState::kPreinfusion) sawPreinf = true; if (shot::state() == ShotState::kExtraction) sawExtraction = true;
      if (stopMs < 0 && shot::state() == ShotState::kWeightReached) stopMs = ms; if (stopMs >= 0 && ms > stopMs + 300) break; }
    printf("  [debug] sawHold=%d pre=%d ext=%d stopMs=%ld state=%d trust=%d source=%d holding=%d fault=%d weight=%.1f lcvalid=%d\n", sawHold, sawPreinf, sawExtraction, stopMs, (int)shot::state(), (int)scale::trust(), (int)scale::source(), scale::holding(), (int)faults::current(), scale::weightG(), load_cell::valid());
    CHECK(sawHold && sawPreinf && sawExtraction, "the shot goes through hold, pre-infusion and extraction");
    CHECK(stopMs > 0 && pump::power() == 0 && DimHistory::last() == 0, "stopped by weight, pump off");
    CHECK(pinLevels()[pins::kValveRelay] == (relay ? on : off), relay ? "valve relay released" : "not fitted: the relay is never driven");
    CHECK(settings::live().preinfusionS == 8, "pre-infusion setting untouched");
    pinInputs()[pins::kDimmerSync] = 1; runLoop(300);
    CHECK(!shot::brewSwitchOn() && pinLevels()[pins::kValveRelay] == off, "brew switch off: idle, valve closed"); CHECK(decode(e0) == "", "no beeps and no errors during a normal shot");
    CHECK(settings::active().tankLitres > 2.09f && settings::active().tankLitres < 2.11f && tank::leftG() > 1900 && tank::leftG() < 2095 && has("/tank.json"), "an old settings file: a 2.1 l tank, and the water of this shot is counted and saved"); }
  }
  }
  idx++; if (only == 0 || only == idx) {
  printf("The tank nearly empty at start-up (2026-12-23), Classic selected:\n");
  { wipe(); put("/config.json", legacy); put("/tank.json", "{\"countedG\":1900,\"rate\":1,\"offsetG\":0}"); bootScenario(); setup(); runLoop(15000);
    CHECK(tank::low() && web_api::statusJson().find("\"low\":true,\"ask\":false") != String::npos && DimHistory::last() == 0, "200 g left is remembered: low, and nothing happens until a shot");
    auto sw = [](bool on, uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { fakeNow() += 1; ThermoFake::value() = 93; pinInputs()[pins::kDimmerSync] = on && fakeNow() % 10 != 9 ? 0 : 1; analogValues()[pins::kPressureSensor] = 1000; if (fakeNow() % 100 == 0) load_cell::step(fakeNow()); loop(); } };
    size_t e0 = edges().size(); sw(true, 5000); CHECK(shot::tankAsk() && DimHistory::last() == 0 && web_api::statusJson().find("\"ask\":true") != String::npos, "brew switch on: the pump waits and the status asks");
    CHECK(decode(e0) == "ss", "two short beeps: look at the screen"); CHECK(faults::current() == FaultCode::kNone, "it is not an error");
    sw(false, 1000); sw(true, 8000); CHECK(!shot::tankAsk() && DimHistory::last() > 0, "brew switch off and on again: the shot runs"); sw(false, 1000); }
  }
  idx++; if (only == 0 || only == idx) {
  printf("A restart with the brew switch still on (V2.3.17), Classic selected:\n");
  { wipe(); put("/config.json", legacy); bootScenario(); pinInputs()[pins::kDimmerSync] = 0; setup(); runLoop(15000);
    CHECK(DimHistory::last() == 0 && !shot::brewSwitchOn(), "the pump does not start by itself"); CHECK(headsUpSeen(9) && decode(0).find("ss") != String::npos, "heads-up H9: two short");
    pinInputs()[pins::kDimmerSync] = 1; runLoop(500); pinInputs()[pins::kDimmerSync] = 0; runLoop(5000); CHECK(shot::brewSwitchOn(), "off, then on: a shot"); pinInputs()[pins::kDimmerSync] = 1; runLoop(500); }
  printf("A restart after a power dip, in the middle of the new install test:\n");
  { wipe(); put("/config.json", legacy); put("/installtest.run", "110"); bootScenario(); fakeResetReason() = ESP_RST_BROWNOUT; setup(); fakeResetReason() = ESP_RST_POWERON; runLoop(3000);
    CHECK(web_api::statusJson().find("brownout") != String::npos, "the status says why it restarted"); WebServer web; install_test::begin(web); const String t = web.request(HTTP_GET, "/api/installtest").body;
    CHECK(t.find("\"phase\":\"failed\"") != String::npos && t.find("its power dipped") != String::npos, "and the test says that the power dipped");
    pinInputs()[pins::kDimmerSync] = 0; runLoop(3000); CHECK(shot::brewSwitchOn() && !shot::testRunning(), "the brew switch was off by then, so the next time on is a normal shot"); pinInputs()[pins::kDimmerSync] = 1; runLoop(500); }
  printf("Memory running low, and the relay's jumper changed, while it runs:\n");
  { CHECK(!headsUpSeen(7), "no H7 so far"); fakeMinFreeHeap() = 19000; runLoop(20000); CHECK(headsUpSeen(7), "H7");   // (20 s: the pretend clock went back at the restart, and the next look is by the old one)
    fakeMinFreeHeap() = 120000;
    const int was = pinLevels()[pins::kValveRelay]; settings::setValveRelayHigh(true); runLoop(5); CHECK(was == HIGH && pinLevels()[pins::kValveRelay] == LOW, "jumper from L to H in the settings: off is LOW from the next pass, no restart needed"); settings::setValveRelayHigh(false); runLoop(5); }
  printf("Heater fault through the whole firmware:\n");
  { wipe(); put("/config.json", legacy); bootScenario(); setup(); runLoop(15000); size_t e0 = edges().size();
    runLoop(2500, NAN); CHECK(faults::isActive(FaultCode::kNoTemperature) && pinLevels()[pins::kHeaterSsr] == LOW, "no thermocouple reading: E3 and the heater is off");
    runLoop(8000, 93); CHECK(decode(e0) == "ll", "E3 beeps: two long"); CHECK(!faults::isActive(FaultCode::kNoTemperature), "E3 clears when the reading returns"); }
  printf("A crash in the middle of a coffee: the pump stays on until the brew switch goes off:\n");
  { const int p = pins::kDimmerThyristor; const uint32_t t0 = fakeNow();
    auto again = [&](esp_reset_reason_t why, int left) { edges().clear(); fakeResetReason() = why; pinLevels()[p] = left; pinModes().erase(p); setup(); fakeResetReason() = ESP_RST_POWERON; };
    auto off = []() { pinInputs()[pins::kDimmerSync] = 1; runLoop(500); }; auto coffee = [&]() { off(); pinInputs()[pins::kDimmerSync] = 0; analogValues()[pins::kPressureSensor] = 1000; runLoop(8000); };
    auto e11 = []() { return faults::isActive(FaultCode::kCrashedMidCoffee); };
    for (esp_reset_reason_t why : {ESP_RST_PANIC, ESP_RST_TASK_WDT, ESP_RST_BROWNOUT}) for (int left : {LOW, HIGH}) { coffee(); CHECK(shot::brewSwitchOn(), "(a coffee is running)"); again(why, left);
      CHECK(pinDrivenAt()[p] == HIGH, "on at once, whatever the crash left"); runLoop(5000); CHECK(pinLevels()[p] == HIGH && e11() && !headsUpSeen(9), "it stays on, with E11 and no H9");
      again(why, left); runLoop(3000); CHECK(pinLevels()[p] == HIGH && e11(), "a second crash: still on"); off(); CHECK(pinLevels()[p] == LOW && !e11(), "brew switch off: pump off, E11 over"); }
    coffee(); again(ESP_RST_PANIC, HIGH); runLoop(100000); CHECK(pinLevels()[p] == HIGH && e11(), "nothing else stops it");
    for (esp_reset_reason_t why : {ESP_RST_SW, ESP_RST_POWERON}) { coffee(); again(why, HIGH); runLoop(3000); CHECK(pinDrivenAt()[p] == LOW && pinLevels()[p] == LOW && !e11() && headsUpSeen(9), "an update, the restart button or switching on: pump off, H9"); again(ESP_RST_PANIC, HIGH); CHECK(pinLevels()[p] == LOW, "and a crash after that finds no coffee"); }
    off(); again(ESP_RST_PANIC, HIGH); runLoop(500); CHECK(pinLevels()[p] == LOW && !e11(), "a crash with the brew switch off: pump off"); fakeNow() = t0; }
  }

  idx++; if (only == 0 || only == idx) {
  printf("Steaming, from STEAM to the next shot (V2.4.2):\n");
  { wipe(); put("/config.json", legacy); bootScenario(); setup(); PidFake::forced() = -1; PidFake::gain() = 75; PretendBoiler b; b.begin(PretendBoiler::set(1), 101);
    bool brew = false; auto go = [&](double seconds) { for (uint32_t i = 0; i < seconds * 1000; i++) { fakeNow() += 1; const uint32_t now = fakeNow(); if (now % 250 == 0) ThermoFake::value() = b.step(pinLevels()[pins::kHeaterSsr] == HIGH);
      pinInputs()[pins::kDimmerSync] = brew && now % 10 != 9 ? 0 : 1; analogValues()[pins::kPressureSensor] = brew ? 1000 : b.counts(); if (now % 100 == 0) load_cell::step(now); loop(); } };
    auto says = [](const char* what) { return web_api::statusJson().find(what) != String::npos; }; auto tap = [](const char* name) { control::Command c; CHECK(control::parseCommand(name, &c), name); control::run(c); };
    go(20); CHECK(says("\"state\":\"off\""), "brewing"); size_t e0 = edges().size(); tap("steamOn"); go(5); CHECK(says("\"steaming\":true") && says("\"state\":\"heating\""), "STEAM: heating");
    brew = true; go(6); CHECK(DimHistory::last() == 0 && !valve::isReleased() && says("\"pumpHeld\":true") && decode(e0) == "ss" && temperature::steamMode(), "the brew switch goes on: no pump, two short beeps, and it stays in steam mode"); brew = false; go(1); CHECK(says("\"pumpHeld\":false"), "and off: over");
    for (int i = 0; i < 60 && !says("\"state\":\"ready\""); i++) go(1); go(20); CHECK(says("\"state\":\"ready\"") && decode(e0) == "ss s", "ready: one short beep"); for (int i = 0; i < 90 && !says("\"state\":\"ready\""); i++) go(1); b.valve = 1; go(2); CHECK(says("\"state\":\"steaming\"") && says("\"boilerBar\":"), "the steam valve open: steaming, within two seconds"); go(38); CHECK(says("\"state\":\"steaming\""), "and for the whole jug");
    e0 = edges().size(); b.valve = 0; for (int i = 0; i < 40 && !says("\"state\":\"finished\""); i++) go(1); go(2); CHECK(says("\"state\":\"finished\"") && says("\"steaming\":false") && temperature::targetDisplayC() == 93 && decode(e0) == "ss", "shut: back to brew by itself, two short beeps");
    tap("flushOn"); go(1); CHECK(says("\"flushMode\":true") && says("\"state\":\"off\""), "FLUSH: the message is gone, flush mode is on"); brew = true; go(3); CHECK(shot::flushing() && DimHistory::last() > 0, "and the brew switch flushes"); brew = false; go(1); tap("flushOff");
    tap("steamOn"); go(60); b.valve = 1; go(40); b.valve = 0; for (int i = 0; i < 40 && !says("\"state\":\"finished\""); i++) go(1); CHECK(says("\"state\":\"finished\""), "a second jug"); brew = true; go(4); CHECK(says("\"state\":\"off\"") && shot::brewSwitchOn() && !shot::heldForSteam() && DimHistory::last() > 0, "no FLUSH or CLOSE, just the brew switch: a normal shot, and the message is gone"); brew = false; go(1);
    settings::setValveRelay(true); tap("steamOn"); go(3); brew = true; go(3); CHECK(valve::isReleased() && shot::heldForSteam(), "with the valve relay: the group valve stays shut as well"); CHECK(!says("\"state\":\"steaming\"") && !says("\"state\":\"finished\"") && says("\"steaming\":true"), "and that is not taken for steaming"); brew = false; go(1); CHECK(!valve::isReleased(), "and is normal again after it"); tap("steamOff"); PidFake::forced() = 0; }
  }

  system(("rm -rf " + fakeState().root).c_str());
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All whole-firmware checks passed\n", failures); return failures ? 1 : 0;
}
