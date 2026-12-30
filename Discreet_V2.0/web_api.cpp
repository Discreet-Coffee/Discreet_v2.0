#include "web_api.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>
#include <strings.h>

#include <algorithm>
#include <vector>

#include "config.h"
#include "control.h"
#include "faults.h"
#include "flow_lab.h"
#include "memory_watch.h"
#include "own_network.h"
#include "predict.h"
#include "pressure.h"
#include "profile.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "steam_watch.h"
#include "tank.h"
#include "temperature.h"
#include "types.h"
#include "valve.h"
#include "web_reply.h"
#include "wifi_mode.h"

namespace web_api {

namespace {

const char* s_lastRestart = "";

const char* shotStateName(ShotState s) {
  switch (s) {
    case ShotState::kIdle:          return "idle";
    case ShotState::kHold:          return "hold";
    case ShotState::kPreinfusion:   return "preinfusion";
    case ShotState::kBloom:         return "bloom";
    case ShotState::kExtraction:    return "extraction";
    case ShotState::kWeightReached: return "weightReached";
    case ShotState::kAborted:       return "aborted";
  }
  return "unknown";
}

const char* steamStateName(SteamState s) {
  switch (s) {
    case SteamState::kOff:      return "off";
    case SteamState::kHeating:  return "heating";
    case SteamState::kReady:    return "ready";
    case SteamState::kSteaming: return "steaming";
    case SteamState::kFinished: return "finished";
    case SteamState::kTimedOut: return "timedOut";
  }
  return "off";
}

const char* scaleSourceName(ScaleSource s) {
  switch (s) {
    case ScaleSource::kNone:      return "none";
    case ScaleSource::kBluetooth: return "bluetooth";
    case ScaleSource::kLoadCell:  return "loadCell";
    case ScaleSource::kPredict:   return "predict";
  }
  return "none";
}

const char* scaleTrustName(ScaleTrust t) {
  switch (t) {
    case ScaleTrust::kChecking: return "checking";
    case ScaleTrust::kTrusted:  return "trusted";
    case ScaleTrust::kIgnored:  return "ignored";
  }
  return "ignored";
}

// ---- alerts ----
const char* kindName(BeepKind kind) {
  switch (kind) {
    case BeepKind::kError:    return "error";
    case BeepKind::kHeadsUp:  return "headsUp";
    case BeepKind::kGoodNews: return "goodNews";
  }
  return "goodNews";
}

// "E3", "H1" or "" (good news has no code letter).
const char* codeText(BeepKind kind, uint8_t number) {
  static const char* const kErrors[]   = {"", "E1", "E2", "E3", "E4", "E5", "E6", "E7", "E8", "E9", "E10", "E11"};
  static_assert(sizeof(kErrors) / sizeof(kErrors[0]) == kHighestFaultCode + 1, "a code for every error");
  static const char* const kHeadsUps[] = {"", "H1", "H2", "H3", "H4", "H5", "H6", "H7", "H8", "H9"};
  constexpr uint8_t kHeadsUpCount = sizeof(kHeadsUps) / sizeof(kHeadsUps[0]);
  static_assert(static_cast<uint8_t>(HeadsUpCode::kBrewSwitchOnAtStart) < kHeadsUpCount, "a code for every heads-up (MN-20)");
  if (kind == BeepKind::kError && number <= kHighestFaultCode) return kErrors[number];
  if (kind == BeepKind::kHeadsUp && number < kHeadsUpCount) return kHeadsUps[number];
  return "";
}

const char* titleFor(BeepKind kind, uint8_t number) {
  switch (kind) {
    case BeepKind::kError:    return faults::name(static_cast<FaultCode>(number));
    case BeepKind::kHeadsUp:  return faults::name(static_cast<HeadsUpCode>(number));
    case BeepKind::kGoodNews: return faults::name(static_cast<GoodNews>(number));
  }
  return "";
}

const char* adviceFor(BeepKind kind, uint8_t number) {
  switch (kind) {
    case BeepKind::kError:    return faults::advice(static_cast<FaultCode>(number));
    case BeepKind::kHeadsUp:  return faults::advice(static_cast<HeadsUpCode>(number));
    case BeepKind::kGoodNews: return "";
  }
  return "";
}

using web_reply::readBody;
using web_reply::sendError;
using web_reply::sendJson;
using web_reply::sendOk;

void handleAdjust(WebServer& server) {
  JsonDocument doc;
  if (!readBody(server, doc)) return;
  control::Parameter parameter;
  if (!doc["parameter"].is<const char*>() || !control::parseParameter(doc["parameter"].as<const char*>(), &parameter)) {
    sendError(server, 400, "Unknown parameter");
    return;
  }
  if (!doc["delta"].is<int>()) {
    sendError(server, 400, "delta must be a whole number");
    return;
  }
  // Wider than any setting's range, so a bigger step does exactly what this one does, and a
  // huge one can no longer overflow an int on the way (MN-10).
  constexpr int kMaxDelta = 1000;
  int delta = doc["delta"].as<int>();
  if (delta > kMaxDelta) delta = kMaxDelta;
  if (delta < -kMaxDelta) delta = -kMaxDelta;
  control::adjust(parameter, delta);
  sendOk(server);
}

void handleCommand(WebServer& server) {
  JsonDocument doc;
  if (!readBody(server, doc)) return;
  control::Command command;
  if (!doc["command"].is<const char*>() || !control::parseCommand(doc["command"].as<const char*>(), &command)) {
    sendError(server, 400, "Unknown command");
    return;
  }
  control::run(command);
  sendOk(server);
}

// On the machine's own network (S3, own_network.h) the home Wi-Fi password is sent blank, with
// "wifiPasswordHidden": true so the Config page can say so.
void handleGetConfig(WebServer& server) {
  char buffer[config::kConfigJsonBytes];
  if (settings::toJson(buffer, sizeof(buffer), false) == 0) {
    sendError(server, 500, "Could not build the settings");
    return;
  }
  if (!requestFromOwnNetwork(server)) {
    server.send(200, "application/json", buffer);
    return;
  }
  JsonDocument doc;
  deserializeJson(doc, buffer);
  doc[settings::kWifiPasswordKey] = "";
  doc["wifiPasswordHidden"] = true;
  char hidden[config::kConfigJsonBytes];
  if (serializeJson(doc, hidden, sizeof(hidden)) == 0 || doc.overflowed()) {
    sendError(server, 500, "Could not build the settings");
    return;
  }
  server.send(200, "application/json", hidden);
}

// On the own network the password was sent blank, so a blank one saved from there keeps the old one.
void handleSaveConfig(WebServer& server) {
  if (web_reply::fromAnotherSite(server)) return;
  String body = server.arg("plain");
  if (requestFromOwnNetwork(server)) {
    JsonDocument doc;
    if (!deserializeJson(doc, body) && doc.is<JsonObject>()) {
      bool changed = false;
      for (const char* key : {settings::kWifiPasswordKey, settings::kWifiPasswordLegacyKey}) {
        if (doc[key].is<const char*>() && strlen(doc[key].as<const char*>()) == 0) {
          doc.remove(key);
          changed = true;
        }
      }
      if (changed) { body = ""; serializeJson(doc, body); }
    }
  }
  JsonDocument reply;
  int code = 200;
  switch (settings::saveFromJson(body.c_str(), body.length())) {
    case SaveResult::kInvalidJson:       code = 400; reply["result"] = "invalidJson"; break;
    case SaveResult::kWriteFailed:       code = 500; reply["result"] = "writeFailed"; break;
    case SaveResult::kSavedWithDefaults: reply["result"] = "savedWithDefaults"; break;
    case SaveResult::kSaved:             reply["result"] = "saved"; break;
  }
  // the selected profile was changed through the settings: use it (or Classic if it is not valid)
  if (strcmp(settings::active().profile, profile::activeName()) != 0) profile::begin();
  sendJson(server, code, reply);
}

// POST /api/wifi {"ssid":"...","password":"..."} (V2.2.1): new Wi-Fi details from the screen.
// Saved in config.json like the Config page, then tried at once (wifi_mode.h). The reply has
// "tryId"; /api/status "wifi" then says "trying", "joined" or "failed" for that try.
void handleWifi(WebServer& server) {
  JsonDocument doc;
  if (!readBody(server, doc)) return;
  const char* ssid = doc["ssid"] | "";
  const char* password = doc["password"] | "";
  const size_t ns = strlen(ssid), np = strlen(password);
  if (ns == 0 || ns > kWifiSsidMaxLen) { sendError(server, 400, "the Wi-Fi name must be 1 to 32 characters"); return; }
  if (np > kWifiPasswordMaxLen || (np > 0 && np < 8)) { sendError(server, 400, "the password must be 8 to 63 characters (or none)"); return; }
  JsonDocument save;
  save[settings::kWifiSsidKey] = ssid;
  save[settings::kWifiPasswordKey] = password;
  char text[200];
  const size_t n = serializeJson(save, text, sizeof(text));
  if (settings::saveFromJson(text, n) == SaveResult::kInvalidJson) { sendError(server, 400, "could not save"); return; }
  JsonDocument reply;
  reply["tryId"] = wifi_mode::tryNew();     // a card that could not be written still has them in force until power-off
  sendJson(server, 200, reply);
}

void handleCalibrate(WebServer& server) {
  JsonDocument doc;
  if (!readBody(server, doc)) return;
  if (!doc["knownWeightG"].is<float>()) {
    sendError(server, 400, "knownWeightG must be a number");
    return;
  }
  if (!scale::startCalibration(doc["knownWeightG"].as<double>())) {
    sendError(server, 409, scale::calibrationMessage());
    return;
  }
  server.send(202, "application/json", calibrationJson());
}

// POST /api/predict {"cupG":41.0} or {"skip":true}: the answer to "what did the cup weigh?" after a
// logged shot with no scale (learning, Skorch 2026-12-21). It is kept with the logged shot
// (flow_lab.h), which refits the numbers at once. {"skip":true} also closes a scale's report.
void handlePredict(WebServer& server) {
  JsonDocument doc;
  if (!readBody(server, doc)) return;
  if (doc["skip"] | false) {                                // SKIP, or OK on a scale's report
    if (!shot::tuneAskPending() && !flow_lab::reportPending()) { sendError(server, 409, "No shot is waiting for its weight"); return; }
    shot::clearTuneAsk(); flow_lab::clearReport(); sendOk(server); return;
  }
  if (!shot::tuneAskPending()) { sendError(server, 409, "No predicted shot is waiting for its weight"); return; }
  if (!doc["cupG"].is<float>()) { sendError(server, 400, "cupG must be a number"); return; }
  const double cupG = doc["cupG"].as<double>();
  const double errorG = cupG - shot::tuneAskTargetG();
  if (!(cupG > 0 && cupG <= config::kProfileMaxWeightG * 2) || fabs(errorG) > config::kPredictTuneMaxErrorG) {
    sendError(server, 400, "Over 30 g from the prediction. If that is right, type it in on the web page (CALIBRATE)");
    return;
  }
  flow_lab::noteCupG(static_cast<float>(cupG));            // kept with the logged shot, which refits the numbers
  shot::clearTuneAsk();
  Serial.printf("[predict] cup %.1f g, predicted %.1f g\n", cupG, shot::tuneAskTargetG());
  JsonDocument reply;
  reply["offG"] = errorG;                                  // how far off the prediction was
  reply["shots"] = flow_lab::learnShots();
  reply["need"] = config::kPredictLearnShots;
  reply["done"] = settings::active().predictLearned;
  sendJson(server, 200, reply);
}

// POST /api/tank: the water tank (tank.h, Skorch 2026-12-23).
// The answers to the question before a shot (/api/status tank.ask), which can also be given at any other time:
//   {"action":"continue","shots":3}     not empty yet: the shot goes ahead, and the third one after it asks again (1 = the
//                                       next one, also without "shots")
//   {"action":"left","part":0}          it's empty, and no water was added since the last refill: teaches the count, and the
//                                       shot is off. (Any other part, 0.33: from touchscreens before V1.5.4. A shot waiting to be told starts)
//   {"action":"refilled"}               just filled to the MAX line. A shot that is waiting starts
//   {"action":"cancel"}                 the shot is off
void handleTank(WebServer& server) {
  JsonDocument doc;
  if (!readBody(server, doc)) return;
  const char* action = doc["action"] | "";
  bool saved = true;
  if (strcmp(action, "continue") == 0) {
    const int shots = doc["shots"] | 1;
    if (shots < 1 || shots > config::kTankRemindMax) { sendError(server, 400, "shots must be 1 to 20"); return; }
    tank::putOff(shots);
    shot::continueAnyway();
  } else if (strcmp(action, "cancel") == 0) {
    shot::cancelForTank();
  } else if (!tank::watched()) {
    sendError(server, 409, "Set the tank size first (Settings, Advanced)");
    return;
  } else if (strcmp(action, "refilled") == 0) {
    saved = tank::refilled();
    shot::continueAnyway();
  } else if (strcmp(action, "left") == 0) {
    const float part = doc["part"] | -1.0f;
    if (!(part >= 0.0f && part < 1.0f)) { sendError(server, 400, "part must be 0 or more, and under 1"); return; }
    saved = tank::tellLeft(part);
    if (part <= 0.0f) shot::cancelForTank();
    else if (!tank::low()) shot::continueAnyway();
  } else {
    sendError(server, 400, "Unknown action");
    return;
  }
  if (!saved) { sendError(server, 500, "Could not save it on the card"); return; }
  sendOk(server);
}

// ---- pressure profiles ----
void collectProfileName(const char* name, size_t, void* context) {
  static_cast<std::vector<String>*>(context)->push_back(String(name));   // copied: the name buffer is reused
}

// Maintenance first, then the card's profiles in alphabetical order (Skorch, V2.4.0). Classic is not
// in the list: the screen and the web page show it after the built-in ones ("builtIn").
void handleProfileList(WebServer& server) {
  std::vector<String> found;
  profile::forEach(collectProfileName, &found);
  std::sort(found.begin(), found.end(), [](const String& a, const String& b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
  JsonDocument doc;
  doc["selected"] = profile::activeName();
  JsonArray names = doc["profiles"].to<JsonArray>();
  names.add(config::kMaintenanceName);
  for (const String& n : found) names.add(n);
  doc["builtIn"].to<JsonArray>().add(config::kMaintenanceName);
  sendJson(server, 200, doc);
}

void handleProfileGet(WebServer& server) {
  const char* json = nullptr;
  const char* why = profile::loadJson(server.arg("name").c_str(), &json);
  if (why != nullptr) { sendError(server, 404, why); return; }
  if (json == nullptr) { sendError(server, 500, "the profile is too large"); return; }
  server.send(200, "application/json", json);
}

bool shotRunning(WebServer& server) {
  if (!shot::brewSwitchOn()) return false;
  sendError(server, 409, "Not while a shot is running");
  return true;
}

void handleProfileSave(WebServer& server) {
  if (web_reply::fromAnotherSite(server)) return;
  if (shotRunning(server)) return;
  const String body = server.arg("plain");
  char name[kProfileNameMaxLen + 1] = {0};
  const char* why = profile::save(body.c_str(), body.length(), name);
  if (why != nullptr) { sendError(server, 400, why); return; }
  if (strcmp(name, profile::activeName()) == 0) temperature::useBrewDefault();   // its temperature may have changed
  JsonDocument reply;
  reply["ok"] = true;
  reply["name"] = name;
  sendJson(server, 200, reply);
}

void handleProfileDelete(WebServer& server) {
  if (web_reply::fromAnotherSite(server)) return;
  if (shotRunning(server)) return;
  const String name = server.arg("name");
  if (profile::isMaintenance(name.c_str())) { sendError(server, 400, "Maintenance is built in and cannot be deleted"); return; }
  const bool wasActive = (name == profile::activeName());
  if (!profile::remove(name.c_str())) { sendError(server, 404, "no such profile on the card"); return; }
  if (wasActive) temperature::useBrewDefault();     // back to Classic's temperature
  sendOk(server);
}

void handleProfileSelect(WebServer& server) {
  if (shotRunning(server)) return;
  JsonDocument doc;
  if (!readBody(server, doc)) return;
  if (!doc["name"].is<const char*>()) { sendError(server, 400, "name must be text (\"\" = Classic)"); return; }
  const char* name = doc["name"].as<const char*>();
  const char* why = profile::select(name);
  // In use even if the choice could not be saved (a dead card): its temperature too, or the machine
  // would stay at Maintenance's 30 C.
  if (strcasecmp(name, profile::activeName()) == 0) temperature::useBrewDefault();
  if (why != nullptr) { sendError(server, 404, why); return; }
  sendOk(server);
}

}  // namespace

String statusJson() {
  const Settings& saved = settings::active();
  const LiveSettings& nudged = settings::live();
  const memory_watch::Readings memory = memory_watch::read();
  const profile::Profile* selected = profile::active();
  // During a shot the scale that shot uses, otherwise the one a shot would use now
  const ScaleSource source = shot::brewSwitchOn() ? scale::source() : scale::sourceNow();
  const bool predicting = source == ScaleSource::kPredict;

  JsonDocument doc;   // ArduinoJson 7: grows as needed (version 6 had a fixed 2048 here)
  doc["temperatureC"]  = static_cast<float>(temperature::displayC());
  doc["targetTempC"]   = static_cast<float>(temperature::targetDisplayC());
  doc["heaterOn"]      = temperature::heaterOn();
  doc["steaming"]      = temperature::steamMode();                    // steam mode is on
  JsonObject steam = doc["steam"].to<JsonObject>();     // steaming (steam_watch.h, V2.4.2)
  steam["state"]    = steamStateName(steam_watch::state());     // off, heating, ready, steaming, finished or timedOut (the last two: back in brew mode)
  steam["pumpHeld"] = shot::heldForSteam();             // the brew switch is on, and the pump stays off
  if (!saved.pidOnly) steam["boilerBar"] = pressure::boilerBarNow();   // the pressure in the boiler, steam or not: the steaming screen's graph (V2.4.4)
  doc["pressureBar"]   = static_cast<float>(pressure::bar());
  doc["pumpPower"]     = pump::appliedPower();
  doc["shotState"]     = shotStateName(shot::state());
  doc["shotSeconds"]   = shot::shotSeconds();
  doc["brewSwitchOn"]  = shot::brewSwitchOn();
  doc["valveReleased"] = valve::isReleased();
  doc["scaleOn"]       = scale::available() || predicting;
  doc["scaleSource"]   = scaleSourceName(source);
  doc["scaleTrust"]    = scaleTrustName(scale::trust());
  doc["scaleCheck"]    = scale::checkNote();
  doc["scaleWaiting"]  = scale::waitingForContinue();   // E10: the pump waits for "continueShot"
  doc["flushMode"]     = shot::flushMode();
  doc["maintenanceAsk"] = shot::maintenanceAsk();       // a shot in Maintenance waits for an answer (V2.4.0)
  JsonObject water = doc["tank"].to<JsonObject>();      // the water tank (tank.h): an estimate, there is no sensor
  water["on"]    = tank::watched();                     // false: no size set, or PID only
  water["leftL"] = roundf(tank::leftG() / 10.0f) / 100.0f;
  water["low"]   = tank::low();
  water["ask"]   = shot::tankAsk();                     // the question is open (POST /api/tank); a shot waits for it if the brew switch is on
  water["remindIn"] = tank::remindIn();                 // put off: this many shots go ahead before it asks again (V2.4.6)
  doc["weightG"]       = predicting ? scale::predictedWeightG() : scale::shownG();
  doc["loadCellNoiseG"] = roundf(scale::noiseG() * 100.0f) / 100.0f;
  doc["weightOn"]      = saved.weightOn;        // the weight tile's switch (2026-12-11)
  doc["predictedG"]    = scale::predictedWeightG();               // predicted weight (predict.h), whatever the source
  doc["pumpedG"]       = predict::pumpedG();
  doc["predictReady"]  = predict::ready();
  doc["lastRestart"]   = s_lastRestart;               // why the machine last restarted (2026-12-21)
  JsonObject ask = doc["predictAsk"].to<JsonObject>();   // tuning: ask what the cup weighed (POST /api/predict)
  ask["pending"] = shot::tuneAskPending();
  ask["targetG"] = shot::tuneAskTargetG();
  ask["predictedG"] = shot::tuneAskTargetG();             // the same: the name says what it is (2026-12-20)
  ask["learning"] = saved.logShots;                // learning predicted weight (LOG SHOTS, 2026-12-21)
  ask["shots"] = flow_lab::learnShots();               // logged shots with a cup weight
  ask["need"] = config::kPredictLearnShots;            // before the first learning may be switched off
  ask["done"] = saved.predictLearned;
  JsonObject rep = ask["report"].to<JsonObject>();     // a logged shot weighed by a scale (no question)
  rep["pending"] = flow_lab::reportPending();
  rep["cupG"] = flow_lab::reportCupG();
  rep["predictedG"] = flow_lab::reportPredictedG();
  rep["by"] = flow_lab::reportBy();

  JsonObject set = doc["settings"].to<JsonObject>();
  set["pidKp"]          = saved.pidKp;
  set["pidKi"]          = saved.pidKi;
  set["pidKd"]          = saved.pidKd;
  set["brewTempC"]      = saved.brewTempC;
  set["tempOffsetC"]    = saved.tempOffsetC;
  set["steamTempC"]     = saved.steamTempC;
  set["targetWeightG"]  = saved.targetWeightG;
  set["weightOffsetG"]  = saved.weightOffsetG;
  set["pidOnly"]        = saved.pidOnly;
  set["loadCellFactor"] = saved.loadCellFactor;
  set["weightOn"]       = saved.weightOn;
  set["predictTrimG"]   = saved.predictTrimG;
  set["predictTune"]    = saved.predictTune;
  set["predictOn"]      = saved.predictOn;
  set["logShots"]       = saved.logShots;
  set["predictLearned"] = saved.predictLearned;
  set["valveRelay"]     = saved.valveRelay;
  set["valveRelayHigh"] = saved.valveRelayHigh;
  set["tankLitres"]     = saved.tankLitres;

  JsonObject live = doc["live"].to<JsonObject>();
  live["preinfusionS"]           = nudged.preinfusionS;
  live["bloomS"]                 = nudged.bloomS;
  live["extractionPressureBar"]  = nudged.extractionPressureBar;
  live["preinfusionPressureBar"] = nudged.preinfusionPressureBar;

  // Which Wi-Fi (wifi_mode.h): "home" (your Wi-Fi), "own" (its own network "Discreet Coffee"),
  // or "starting". ownReason: notSet, cantJoin or dropped. homeBack: your Wi-Fi is back, so ask
  // whether to switch (commands wifiUseHome and wifiStayOwn).
  JsonObject wifi = doc["wifi"].to<JsonObject>();
  wifi["mode"]      = wifi_mode::modeName(wifi_mode::mode());
  wifi["ownReason"] = wifi_mode::reasonName(wifi_mode::ownReason());
  wifi["homeBack"]  = wifi_mode::homeBack();
  wifi["ownName"]   = config::kOwnWifiName;
  wifi["homeName"]  = settings::active().wifiSsid;   // your Wi-Fi: joined, or the one it is trying ("" = none set). Never the password
  wifi["tryId"]     = wifi_mode::tryId();      // new details from the screen (POST /api/wifi): which try,
  wifi["tryState"]  = wifi_mode::tryStateName(wifi_mode::tryState());   // and "trying", "joined" or "failed"

  doc["firmware"] = config::kFirmwareVersion;
  doc["built"]    = __DATE__ " " __TIME__;      // when this firmware was compiled (the build is always a full one)

  JsonObject mem = doc["memory"].to<JsonObject>();   // bytes; lowest and spare are the worst since start-up
  mem["freeBytes"]               = memory.freeHeapBytes;
  mem["lowestFreeBytes"]         = memory.lowestFreeHeapBytes;
  mem["loopStackSpareBytes"]     = memory.loopStackSpareBytes;
  mem["scaleStackSpareBytes"]    = memory.scaleStackSpareBytes;
  mem["loadCellStackSpareBytes"] = memory.loadCellStackSpareBytes;

  JsonObject prof = doc["profile"].to<JsonObject>();
  prof["name"]      = profile::activeName();          // "" = Classic
  prof["step"]      = shot::profileStep();          // during a profile shot, 1-based; 0 otherwise
  prof["steps"]     = shot::profileStepCount();
  prof["targetBar"] = static_cast<float>(shot::profileTargetBar());
  prof["stopAtWeightG"] = selected ? selected->stopAtWeightG : 0.0f;   // the selected profile's (0 = none / Classic)
  prof["temperatureC"] = selected ? selected->temperatureC : 0.0f;

  String out;
  serializeJson(doc, out);
  return out;
}

String limitsJson() {
  JsonDocument doc;
  JsonArray saved = doc["settings"].to<JsonArray>();
  for (uint8_t i = 0; i < settings::kSpecCount; i++) {
    const settings::Spec& spec = settings::kSpecs[i];
    JsonObject o = saved.add<JsonObject>();
    o["key"] = spec.key;
    o["default"] = spec.defaultValue;
    o["min"] = spec.minValue;
    o["max"] = spec.maxValue;
    o["allowZero"] = spec.allowZero;
    o["unit"] = spec.unit;
  }
  JsonArray live = doc["live"].to<JsonArray>();
  for (uint8_t i = 0; i < settings::kLiveSpecCount; i++) {
    const settings::LiveSpec& spec = settings::kLiveSpecs[i];
    JsonObject o = live.add<JsonObject>();
    o["key"] = spec.key;
    o["default"] = spec.defaultValue;
    o["min"] = spec.minValue;
    o["max"] = spec.maxValue;
  }
  JsonObject wifi = doc["wifi"].to<JsonObject>();
  wifi["ssidMaxLength"] = kWifiSsidMaxLen;
  wifi["passwordMaxLength"] = kWifiPasswordMaxLen;

  // the brew temperature +/- buttons (a nudge, as shown on the screen)
  JsonObject adjust = doc["brewTempAdjust"].to<JsonObject>();
  adjust["min"] = settings::kAdjustBrewTempMinC;
  adjust["max"] = settings::kAdjustBrewTempMaxC;

  // pressure profiles (profile.h). A profile's temperature uses brewTempC's limits.
  JsonObject prof = doc["profile"].to<JsonObject>();
  prof["maxSteps"]    = config::kProfileMaxSteps;
  prof["minBar"]      = config::kProfileMinBar;
  prof["maxBar"]      = config::kProfileMaxBar;
  prof["maxStepS"]    = config::kProfileMaxStepS;
  prof["minUntilBar"] = config::kProfileMinUntilBar;
  prof["maxWeightG"]  = config::kProfileMaxWeightG;   // stop weight and "until weight"
  prof["nameMaxLength"] = kProfileNameMaxLen;

  JsonObject cal = doc["calibration"].to<JsonObject>();
  cal["minG"] = config::kCalibrationMinWeightG;
  cal["maxG"] = config::kCalibrationMaxWeightG;
  String out;
  serializeJson(doc, out);
  return out;
}

String alertsJson() {
  const uint32_t now = millis();
  JsonDocument doc;
  doc["lastId"] = faults::lastEventId();

  JsonArray active = doc["active"].to<JsonArray>();
  for (uint8_t n = 1; n <= kHighestFaultCode; n++) {
    const FaultCode code = static_cast<FaultCode>(n);
    if (!faults::isActive(code)) continue;
    JsonObject o = active.add<JsonObject>();
    o["id"] = faults::raisedEventId(code);
    o["kind"] = "error";
    o["number"] = n;
    o["code"] = codeText(BeepKind::kError, n);
    o["title"] = faults::name(code);
    o["advice"] = faults::advice(code);
    o["forS"] = (now - faults::raisedAtMs(code)) / 1000;
    o["latched"] = faults::isLatched(code);
  }

  AlertEvent events[config::kAlertHistoryLength];
  const uint8_t count = faults::recentEvents(events, config::kAlertHistoryLength);
  JsonArray list = doc["events"].to<JsonArray>();
  for (uint8_t i = 0; i < count; i++) {
    const AlertEvent& e = events[i];
    JsonObject o = list.add<JsonObject>();
    o["id"] = e.id;
    o["kind"] = kindName(e.kind);
    o["number"] = e.number;
    o["code"] = codeText(e.kind, e.number);
    o["title"] = titleFor(e.kind, e.number);
    o["advice"] = adviceFor(e.kind, e.number);
    o["agoS"] = (now - e.atMs) / 1000;
  }

  String out;
  serializeJson(doc, out);
  return out;
}

String calibrationJson() {
  const char* state = "idle";
  switch (scale::calibrationState()) {
    case scale::CalibrationState::kIdle:    state = "idle"; break;
    case scale::CalibrationState::kRunning: state = "running"; break;
    case scale::CalibrationState::kDone:    state = "done"; break;
    case scale::CalibrationState::kFailed:  state = "failed"; break;
  }
  JsonDocument doc;
  doc["state"] = state;
  doc["message"] = scale::calibrationMessage();
  doc["factor"] = scale::calibrationFactor();
  String out;
  serializeJson(doc, out);
  return out;
}

void setLastRestart(const char* why) { s_lastRestart = why ? why : ""; }

namespace {
WebServer* s_server = nullptr;   // the server the routes are on (set by registerRoutes)

// Each route is a plain function, not a lambda, so all of them share one std::function
// wrapper in the web server (less flash). route<h> calls a handler with the server;
// sendText<build> sends what a JSON builder returns.
template <void (*Handler)(WebServer&)>
void route() { Handler(*s_server); }

template <String (*Build)()>
void sendText() { s_server->send(200, "application/json", Build()); }
}  // namespace

void registerRoutes(WebServer& server) {
  s_server = &server;
  server.on("/api/status", HTTP_GET, sendText<statusJson>);
  server.on("/api/adjust", HTTP_POST, route<handleAdjust>);
  server.on("/api/command", HTTP_POST, route<handleCommand>);
  server.on("/api/config", HTTP_GET, route<handleGetConfig>);
  server.on("/api/config", HTTP_POST, route<handleSaveConfig>);
  server.on("/api/wifi", HTTP_POST, route<handleWifi>);
  server.on("/api/predict", HTTP_POST, route<handlePredict>);
  server.on("/api/tank", HTTP_POST, route<handleTank>);
  server.on("/api/calibrate", HTTP_POST, route<handleCalibrate>);
  server.on("/api/calibration", HTTP_GET, sendText<calibrationJson>);
  server.on("/api/limits", HTTP_GET, sendText<limitsJson>);
  server.on("/api/alerts", HTTP_GET, sendText<alertsJson>);
  server.on("/api/profiles", HTTP_GET, route<handleProfileList>);
  server.on("/api/profiles/select", HTTP_POST, route<handleProfileSelect>);
  server.on("/api/profile", HTTP_GET, route<handleProfileGet>);
  server.on("/api/profile", HTTP_POST, route<handleProfileSave>);
  server.on("/api/profile", HTTP_DELETE, route<handleProfileDelete>);
}

}  // namespace web_api
