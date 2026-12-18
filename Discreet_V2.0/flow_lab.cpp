// ============================================================================
//  flow_lab.cpp  -  TEMPORARY. See flow_lab.h.
// ============================================================================
#include "flow_lab.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>

#include "config.h"
#include "predict.h"
#include "pressure.h"
#include "pump.h"
#include "scale.h"
#include "shot.h"
#include "storage.h"
#include "types.h"

namespace flow_lab {

namespace {

constexpr uint8_t kMaxResults = 32;     // flow runs kept (several sweeps)
constexpr uint8_t kMaxShots   = 12;     // test shots kept
constexpr float   kNoWeight   = -1.0f;  // "not weighed yet"

// ---------------------------------------------------------------- flow test
enum class Phase : uint8_t { kIdle, kSettle, kZero, kPump, kDrain, kDone };

struct FlowResult {
  uint8_t  power;
  uint16_t pumpMs;
  float    grams;        // kNoWeight until typed in (no scale)
  float    avgBar;
  float    maxBar;
  bool     scale;        // weighed by the machine's scale
};

bool       s_armed = false;
uint8_t    s_powers[config::kFlowTestMaxSteps];
uint8_t    s_powerCount = 0;
uint8_t    s_next = 0;                  // index into s_powers of the run to do next
bool       s_zeroed = false;            // the scale was zeroed for this sweep (once, on the empty jug)
uint8_t    s_seconds = 10;
Phase      s_phase = Phase::kIdle;
uint32_t   s_phaseMs = 0;               // when the phase began
uint8_t    s_power = 0;                 // the power of the run in progress
bool       s_hasScale = false;
float      s_baseG = 0;
double     s_barSum = 0;
uint32_t   s_barCount = 0;
float      s_maxBar = 0;
uint32_t   s_pumpMs = 0;
char       s_message[96] = "Not armed";
FlowResult s_results[kMaxResults];
uint8_t    s_resultCount = 0;

float liveGrams() { return s_hasScale ? scale::weightG() - s_baseG : 0.0f; }   // this power so far

void say(const char* text) { snprintf(s_message, sizeof(s_message), "%s", text); }

bool wants() { return s_armed && s_next < s_powerCount; }

// The whole planned sweep from here, plus a margin: the test's own time limit (instead of the
// shot's 90 s, which a sweep of several powers is longer than).
uint32_t plannedMs() {
  const uint32_t steps = s_powerCount > s_next ? s_powerCount - s_next : 1;
  return config::kFlowTestSettleMs + config::kFlowTestZeroMs +
         steps * (static_cast<uint32_t>(s_seconds) * 1000u + config::kFlowTestDrainMs) + config::kFlowTestMarginMs;
}

void startPumping(uint32_t nowMs) {
  s_power = s_powers[s_next];
  s_baseG = scale::weightG();                     // the jug so far: this power's water is what it adds
  s_barSum = 0;
  s_barCount = 0;
  s_maxBar = 0;
  s_phase = Phase::kPump;
  s_phaseMs = nowMs;
  pump::runAt(s_power);
  snprintf(s_message, sizeof(s_message), "Power %u: pumping (%u of %u)", s_power, s_next + 1, s_powerCount);
}

void start(uint32_t nowMs) {
  s_power = s_powers[s_next];
  s_phase = Phase::kSettle;
  s_phaseMs = nowMs;
  s_hasScale = scale::available();
  pump::stop();
  if (!s_hasScale) {                               // nothing to weigh with: do not pump
    s_phase = Phase::kDone;
    s_armed = false;                               // and not again: the next brew-switch-on is a normal shot (MS-07)
    say("No scale answering: the flow test needs the load cell or the Bluetooth scale. Brew switch off");
    return;
  }
  snprintf(s_message, sizeof(s_message), "Getting ready: zeroing the scale (powers %u to %u)", s_powers[s_next], s_powers[s_powerCount - 1]);
  Serial.printf("[flow test] sweep of %u powers from %u, %u s each\n", s_powerCount - s_next, s_power, s_seconds);
}

// Every result also goes straight onto the card, so switching off cannot lose it.
// The same columns as the page's DOWNLOAD (tools/predict_fit.js reads either).
constexpr const char* kFlowFile = "/flowtest.csv";

void saveLine(const char* text) {
  if (!storage::appendText(kFlowFile, text, strlen(text))) Serial.println("[flow test] could not write flowtest.csv");
}

void addResult(float grams) {
  if (s_resultCount == kMaxResults) {             // full: drop the oldest
    for (uint8_t i = 1; i < kMaxResults; i++) s_results[i - 1] = s_results[i];
    s_resultCount--;
  }
  FlowResult& r = s_results[s_resultCount++];
  r.power = s_power;
  r.pumpMs = static_cast<uint16_t>(s_pumpMs);
  r.grams = grams;
  r.avgBar = s_barCount ? static_cast<float>(s_barSum / s_barCount) : 0.0f;
  r.maxBar = s_maxBar;
  r.scale = true;
  char line[96];
  const double s = r.pumpMs / 1000.0;
  snprintf(line, sizeof(line), "%u,%.2f,%.1f,%.3f,%.2f,%.2f,scale\n", r.power, s, static_cast<double>(grams),
           s > 0 ? grams / s : 0.0, static_cast<double>(r.avgBar), static_cast<double>(r.maxBar));
  saveLine(line);
}

void stopSweep(const char* why) {
  pump::stop();
  s_phase = Phase::kDone;
  s_armed = false;
  say(why);
  Serial.printf("[flow test] stopped: %s\n", why);
}

void run(uint32_t nowMs) {
  const uint32_t inPhase = nowMs - s_phaseMs;
  if (s_phase == Phase::kPump || s_phase == Phase::kDrain) {
    if (!scale::available()) { stopSweep("The scale stopped answering: sweep stopped. Brew switch off"); return; }
    if (scale::weightG() > config::kFlowTestMaxScaleG) { stopSweep("Jug nearly at the load cell's limit: sweep stopped. Brew switch off, empty it"); return; }
  }
  switch (s_phase) {
    case Phase::kSettle:
      if (inPhase >= config::kFlowTestSettleMs) {
        // The empty jug, once per sweep: carrying on after the brew switch went off part way
        // keeps that zero, so the jug limit still counts all the water (MS-02).
        if (!s_zeroed) scale::tare();
        s_zeroed = true;
        s_phase = Phase::kZero;
        s_phaseMs = nowMs;
      }
      break;
    case Phase::kZero:
      if (inPhase >= config::kFlowTestZeroMs) startPumping(nowMs);
      break;
    case Phase::kPump: {
      const double bar = pressure::bar();
      s_barSum += bar;
      s_barCount++;
      if (bar > s_maxBar) s_maxBar = static_cast<float>(bar);
      if (bar > config::kFlowTestCutBar) pump::pause();   // a portafilter left in: no pressure build-up
      else pump::runAt(s_power);
      if (inPhase >= static_cast<uint32_t>(s_seconds) * 1000u) {
        pump::stop();
        s_pumpMs = inPhase;
        s_phase = Phase::kDrain;
        s_phaseMs = nowMs;
        snprintf(s_message, sizeof(s_message), "Power %u: waiting for the drips", s_power);
      }
      break;
    }
    case Phase::kDrain:
      if (inPhase >= config::kFlowTestDrainMs) {
        const float grams = scale::weightG() - s_baseG;
        addResult(grams);
        Serial.printf("[flow test] power %u: %.1f g in %lu ms\n", s_power, static_cast<double>(grams), static_cast<unsigned long>(s_pumpMs));
        s_next++;
        if (s_next < s_powerCount) {
          startPumping(nowMs);                     // straight on: the drips have had their time
        } else {
          s_phase = Phase::kDone;
          s_armed = false;
          say("All done. Brew switch off, empty the jug. Run it again to check, or DOWNLOAD");
        }
      }
      break;
    case Phase::kIdle:
    case Phase::kDone:
      break;
  }
}

void end() {
  if (s_phase == Phase::kPump || s_phase == Phase::kDrain || s_phase == Phase::kSettle || s_phase == Phase::kZero) {
    snprintf(s_message, sizeof(s_message), "Brew switch off part way: brew switch on to carry on from power %u", s_powers[s_next]);
    Serial.println("[flow test] stopped part way, the power running is dropped");
  }
  s_phase = Phase::kIdle;
}

bool finished() { return s_phase == Phase::kDone; }   // all done: the shot code holds the pump off

const shot::TestRunner kRunner = {wants, start, run, end, plannedMs, finished};

const char* phaseName(Phase p) {
  switch (p) {
    case Phase::kIdle:   return "idle";
    case Phase::kSettle: return "settle";
    case Phase::kZero:   return "zero";
    case Phase::kPump:   return "pump";
    case Phase::kDrain:  return "drain";
    case Phase::kDone:   return "done";
  }
  return "idle";
}

// ---------------------------------------------------------------- test shots
struct LogRow {
  uint16_t tCs;          // hundredths of a second since the pump started
  uint8_t  power;        // applied pump power
  uint8_t  bar20;        // pressure x 20
  int16_t  scale10;      // scale weight x 10 (kNoScaleRow = none)
  int16_t  pumped10;     // water pumped x 10
  int16_t  predicted10;  // predicted weight x 10
};
constexpr int16_t kNoScaleRow = -32768;

struct ShotSummary {
  uint8_t  number;       // the N of /shotlog_N.csv (0 = not written)
  float    seconds;
  float    pumpedG;
  float    predictedG;
  float    scaleG;       // kNoWeight = no scale
  float    cupG;         // kNoWeight until typed in
  float    avgBar;
};

bool        s_logOn = false;
bool        s_logging = false;       // a shot is being logged
bool        s_finishing = false;     // brew switch off: waiting for the last drips
uint32_t    s_logStartMs = 0;
uint32_t    s_lastRowMs = 0;
uint32_t    s_offMs = 0;
LogRow      s_rows[config::kShotLogRows];
uint16_t    s_rowCount = 0;
float       s_endScaleG = kNoWeight;  // the highest scale reading, from the pump starting to 3 s after the switch went off
double      s_logBarSum = 0;
uint32_t    s_logBarCount = 0;
ShotSummary s_shots[kMaxShots];
uint8_t     s_shotCount = 0;
uint8_t     s_fileNo = 0;

int16_t tenths(float v) {
  const float x = roundf(v * 10.0f);
  return static_cast<int16_t>(x > 32767.0f ? 32767.0f : (x < -32767.0f ? -32767.0f : x));
}

void writeLine(File& f, const char* text) { f.write(reinterpret_cast<const uint8_t*>(text), strlen(text)); }

// Writes the log to /shotlog_N.csv. Returns N, or 0 if it could not.
uint8_t writeLog() {
  char path[24];
  uint8_t n = 0;
  for (uint8_t i = static_cast<uint8_t>(s_fileNo + 1); i != 0 && i < 100; i++) {
    snprintf(path, sizeof(path), "/shotlog_%u.csv", i);
    if (!storage::exists(path)) { n = i; break; }
  }
  if (n == 0) return 0;
  File f = storage::openWrite(path);
  if (!f) return 0;
  char line[120];
  snprintf(line, sizeof(line), "# Discreet %s test shot. Model: stall %.1f bar, retain %.1f g\n",
           config::kFirmwareVersion, config::kPredictStallBar, static_cast<double>(config::kPredictRetainG));
  writeLine(f, line);
  writeLine(f, "seconds,pumpPower,pressureBar,scaleG,pumpedG,predictedG\n");
  for (uint16_t i = 0; i < s_rowCount; i++) {
    const LogRow& r = s_rows[i];
    char scaleText[12] = "";
    if (r.scale10 != kNoScaleRow) snprintf(scaleText, sizeof(scaleText), "%.1f", r.scale10 / 10.0);
    snprintf(line, sizeof(line), "%.2f,%u,%.2f,%s,%.1f,%.1f\n", r.tCs / 100.0, r.power, r.bar20 / 20.0, scaleText,
             r.pumped10 / 10.0, r.predicted10 / 10.0);
    writeLine(f, line);
  }
  f.close();
  s_fileNo = n;
  return n;
}

void finishLog() {
  if (s_shotCount == kMaxShots) {
    for (uint8_t i = 1; i < kMaxShots; i++) s_shots[i - 1] = s_shots[i];
    s_shotCount--;
  }
  ShotSummary& s = s_shots[s_shotCount++];
  s.number = writeLog();
  s.seconds = s_rowCount ? s_rows[s_rowCount - 1].tCs / 100.0f : 0;
  s.pumpedG = predict::pumpedG();
  s.predictedG = predict::weightG();
  s.scaleG = s_endScaleG;
  s.cupG = kNoWeight;
  s.avgBar = s_logBarCount ? static_cast<float>(s_logBarSum / s_logBarCount) : 0.0f;
  Serial.printf("[test shot] %u: pumped %.1f g, scale %.1f g, file %u\n", s_shotCount, static_cast<double>(s.pumpedG),
                static_cast<double>(s.scaleG), s.number);
}

void noteEndScale() {
  if (!scale::available()) return;
  const float w = scale::weightG();
  if (w > s_endScaleG) s_endScaleG = w;
}

// ---------------------------------------------------------------- the page
WebServer* s_server = nullptr;

void sendJson(int code, JsonDocument& doc) {
  String out;
  serializeJson(doc, out);
  s_server->send(code, "application/json", out);
}

void sendError(int code, const char* message) {
  StaticJsonDocument<192> doc;
  doc["error"] = message;
  sendJson(code, doc);
}

void handleGet() {
  DynamicJsonDocument doc(8192);
  doc["firmware"] = config::kFirmwareVersion;
  JsonObject flow = doc.createNestedObject("flow");
  flow["armed"] = s_armed;
  flow["phase"] = phaseName(s_phase);
  flow["message"] = s_message;
  flow["seconds"] = s_seconds;
  flow["next"] = s_next;
  flow["power"] = s_power;
  flow["liveG"] = (s_phase == Phase::kPump || s_phase == Phase::kDrain) ? liveGrams() : 0.0f;
  flow["scale"] = scale::available();
  JsonArray powers = flow.createNestedArray("powers");
  for (uint8_t i = 0; i < s_powerCount; i++) powers.add(s_powers[i]);
  JsonArray results = flow.createNestedArray("results");
  for (uint8_t i = 0; i < s_resultCount; i++) {
    const FlowResult& r = s_results[i];
    JsonObject o = results.createNestedObject();
    o["power"] = r.power;
    o["pumpMs"] = r.pumpMs;
    o["grams"] = r.grams;
    o["avgBar"] = r.avgBar;
    o["maxBar"] = r.maxBar;
    o["scale"] = r.scale;
  }

  JsonObject log = doc.createNestedObject("log");
  log["on"] = s_logOn;
  log["logging"] = s_logging || s_finishing;
  JsonArray shots = log.createNestedArray("shots");
  for (uint8_t i = 0; i < s_shotCount; i++) {
    const ShotSummary& s = s_shots[i];
    JsonObject o = shots.createNestedObject();
    o["file"] = s.number;
    o["seconds"] = s.seconds;
    o["pumpedG"] = s.pumpedG;
    o["predictedG"] = s.predictedG;
    o["scaleG"] = s.scaleG;
    o["cupG"] = s.cupG;
    o["avgBar"] = s.avgBar;
  }

  JsonObject live = doc.createNestedObject("live");
  live["brewSwitchOn"] = shot::brewSwitchOn();
  live["pumpPower"] = pump::appliedPower();
  live["pressureBar"] = pressure::bar();
  live["scaleG"] = scale::available() ? scale::weightG() : 0.0f;
  live["pumpedG"] = predict::pumpedG();
  live["predictedG"] = predict::weightG();

  JsonObject model = doc.createNestedObject("model");
  model["ready"] = predict::ready();
  model["stallBar"] = config::kPredictStallBar;
  model["retainG"] = config::kPredictRetainG;
  JsonArray table = model.createNestedArray("table");
  for (uint8_t i = 0; i < config::kPredictFlowTableRows; i++) {
    JsonObject o = table.createNestedObject();
    o["power"] = config::kPredictFlowTable[i].power;
    o["gPerS"] = config::kPredictFlowTable[i].gPerS;
  }
  sendJson(200, doc);
}

void handlePost() {
  DynamicJsonDocument doc(1024);
  const String body = s_server->arg("plain");
  if (deserializeJson(doc, body.c_str(), body.length()) || !doc.is<JsonObject>()) { sendError(400, "Body must be a JSON object"); return; }
  const char* action = doc["action"] | "";

  if (strcmp(action, "arm") == 0) {
    if (shot::brewSwitchOn()) { sendError(409, "Turn the brew switch off first"); return; }
    JsonArray list = doc["powers"].as<JsonArray>();
    const int seconds = doc["seconds"] | 0;
    if (list.isNull() || list.size() == 0 || list.size() > config::kFlowTestMaxSteps) { sendError(400, "powers: 1 to 16 numbers"); return; }
    if (seconds < 1 || seconds > config::kFlowTestMaxSeconds) { sendError(400, "seconds: 1 to 30"); return; }
    uint8_t powers[config::kFlowTestMaxSteps];     // checked in full first: a refused list changes nothing (MS-09)
    uint8_t n = 0;
    for (JsonVariant v : list) {
      const int p = v | -1;
      if (p < config::kFlowTestMinPower || p > config::kFlowTestMaxPower) { sendError(400, "each power must be 80 to 255"); return; }
      powers[n++] = static_cast<uint8_t>(p);
    }
    memcpy(s_powers, powers, n);
    s_powerCount = n;
    s_seconds = static_cast<uint8_t>(seconds);
    s_next = 0;
    s_zeroed = false;
    s_armed = true;
    s_phase = Phase::kIdle;
    snprintf(s_message, sizeof(s_message), "Armed: portafilter out, jug under the group, brew switch on to run all %u powers", s_powerCount);
    char head[96];
    snprintf(head, sizeof(head), "# Discreet %s flow test sweep, %u powers, %u s each\n", config::kFirmwareVersion, s_powerCount, s_seconds);
    saveLine(head);
    saveLine("power,pumpSeconds,grams,gPerS,avgBar,maxBar,weighedBy\n");
  } else if (strcmp(action, "stop") == 0) {
    if (shot::testRunning() && s_phase != Phase::kDone) stopSweep("Stopped. Brew switch off");   // mid-sweep: the pump stops now
    else { s_armed = false; say("Not armed"); }
  } else if (strcmp(action, "clear") == 0) {
    s_resultCount = 0;
    s_shotCount = 0;
  } else if (strcmp(action, "cup") == 0) {
    const int i = doc["shot"] | -1;
    const float g = doc["grams"] | -1.0f;
    if (i < 0 || i >= s_shotCount || !(g >= 0 && g < 500)) { sendError(400, "shot or grams not valid"); return; }
    s_shots[i].cupG = g;
  } else if (strcmp(action, "log") == 0) {
    s_logOn = doc["on"] | false;
  } else {
    sendError(400, "Unknown action");
    return;
  }
  s_server->send(200, "application/json", "{\"ok\":true}");
}

}  // namespace

void begin(WebServer& server) {
  s_server = &server;
  server.on("/api/flowtest", HTTP_GET, handleGet);
  server.on("/api/flowtest", HTTP_POST, handlePost);
  shot::setTestRunner(&kRunner);
}

void update(uint32_t nowMs) {
  const bool brewOn = shot::brewSwitchOn();
  const ShotState st = shot::state();

  if (s_finishing) {                                // brew switch off: the last drips, then the file
    noteEndScale();
    if (nowMs - s_offMs >= 3000) {
      s_finishing = false;
      finishLog();
    }
    return;
  }
  if (!s_logging) {
    // a real shot (not a flush or a flow run) whose pump has started
    if (s_logOn && brewOn && !shot::testRunning() && !shot::flushMode() && st != ShotState::kHold && st != ShotState::kIdle) {
      s_logging = true;
      s_logStartMs = nowMs;
      s_lastRowMs = nowMs - config::kShotLogEveryMs;
      s_rowCount = 0;
      s_endScaleG = kNoWeight;
      s_logBarSum = 0;
      s_logBarCount = 0;
    }
    return;
  }
  if (!brewOn) {
    s_logging = false;
    s_finishing = true;
    s_offMs = nowMs;
    noteEndScale();
    return;
  }
  if (nowMs - s_lastRowMs < config::kShotLogEveryMs) return;
  s_lastRowMs = nowMs;
  const uint32_t t = nowMs - s_logStartMs;
  const double bar = pressure::bar();
  s_logBarSum += bar;
  s_logBarCount++;
  noteEndScale();                                  // the cup only gets heavier, so its weight is the highest reading
  if (s_rowCount >= config::kShotLogRows) return;
  LogRow& r = s_rows[s_rowCount++];
  r.tCs = static_cast<uint16_t>(t / 10 > 65535 ? 65535 : t / 10);
  r.power = pump::appliedPower();
  const double b20 = bar * 20.0;
  r.bar20 = static_cast<uint8_t>(b20 < 0 ? 0 : (b20 > 255 ? 255 : b20));
  r.scale10 = scale::available() ? tenths(scale::weightG()) : kNoScaleRow;
  r.pumped10 = tenths(predict::pumpedG());
  r.predicted10 = tenths(predict::weightG());
}

}  // namespace flow_lab
