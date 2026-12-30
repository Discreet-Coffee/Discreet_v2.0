// ============================================================================
//  opv_check.cpp  -  see opv_check.h
// ============================================================================
#include "opv_check.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <stdlib.h>
#include <new>

#include "buzzer.h"
#include "config.h"
#include "pressure.h"
#include "pump.h"
#include "settings.h"
#include "shot.h"
#include "storage.h"
#include "types.h"
#include "web_reply.h"
#include "valve.h"

namespace opv_check {

namespace {

enum class Phase : uint8_t { kIdle, kFlush, kDump, kSettle, kClimb, kHold, kDone };
enum class Result : uint8_t { kNone, kTarget, kNotReached, kNoDrop, kStopped, kWater };   // kWater: tapped ("Not sure")

struct Row {
  uint16_t tCs;          // hundredths of a second since the brew switch went on
  uint16_t bar100;       // pressure x 100
  uint8_t  power;        // applied pump power
};

constexpr double  kTopBar = config::kPressureFullScaleBar * config::kSensorStuckHighCount / config::kAdcMaxCount;
constexpr int32_t kNotYet = -1;
constexpr uint8_t kRowsPerRequest = 40;   // 120 at a time dipped the free memory to 20 KB (H7)

bool     s_armed = false;
uint32_t s_armedMs = 0;          // when START was tapped
bool     s_forgotten = false;    // START, and no brew switch: reset (config.h kTestSwitchOnMs)
bool     s_running = false;          // this brew-switch-on is the check
double   s_opvBar = 12.0;
bool     s_known = true;             // "I know my OPV" (else "Not sure")
double   s_aboveBar = config::kOpvAboveBar;   // how far past the OPV this run goes (1, or 2 after "no water")
Phase    s_phase = Phase::kIdle;
Result   s_result = Result::kNone;
uint32_t s_startMs = 0;              // the brew switch went on
uint32_t s_phaseMs = 0;              // the phase began (ms since the start)
uint32_t s_lastRowMs = 0;
Row*     s_rows = nullptr;           // taken at the first START: 5 KB that brewing does not have to go without
uint16_t s_rowCount = 0;
bool     s_fast = false;             // the climb's fast start
double   s_fastUntilBar = 0;
int32_t  s_climbMs = kNotYet;        // the pump went to kOpvPower
int32_t  s_topMs = kNotYet;          // the reading first reached its top
int32_t  s_stopMs = kNotYet;         // the pump stopped
float    s_stopBar = 0;
uint8_t  s_overTarget = 0;           // readings in a row at or over the target
double   s_fitN = 0, s_fitT = 0, s_fitB = 0, s_fitTT = 0, s_fitTB = 0;   // least squares sums (t in s)
uint8_t  s_answer = 0;               // "Did you see water?": 0 not said, 1 yes, 2 no
char     s_message[120] = "";
uint8_t  s_file = 0;                 // N of /opvtest_N.csv (0 = not written)
uint8_t  s_fileNo = 0;               // the last N used
int32_t  s_tapMs = kNotYet;          // "Not sure": WATER was tapped
float    s_foundBar = 0;             // ...and the OPV opened at about this

double targetBar() { return s_known ? s_opvBar + s_aboveBar : config::kOpvMaxTargetBar; }
bool   predicted() { return targetBar() > config::kOpvTrustBar; }   // past what the reading can show
// The rise at kOpvPower is fitted from here (past 150's first jump to about 10 bar).
double fitFromBar() { return s_fastUntilBar > config::kOpvFastUntilBar ? s_fastUntilBar : config::kOpvFastUntilBar; }
uint32_t since(uint32_t nowMs) { return nowMs - s_startMs; }

void say(const char* text) { snprintf(s_message, sizeof(s_message), "%s", text); }

// The rise at kOpvPower: bar = slope x seconds + intercept. False if too few readings.
bool fit(double& slope, double& intercept) {
  const double d = s_fitN * s_fitTT - s_fitT * s_fitT;
  if (s_fitN < 5 || d <= 0) return false;
  slope = (s_fitN * s_fitTB - s_fitT * s_fitB) / d;
  intercept = (s_fitB - slope * s_fitT) / s_fitN;
  return slope > 0.05;
}

// When the line reaches this pressure (ms since the start), or kNotYet.
int32_t lineReachesMs(double bar) {
  double m, b;
  if (!fit(m, b)) return kNotYet;
  const double t = (bar - b) / m;
  return t < 0 ? 0 : static_cast<int32_t>(t * 1000.0);
}

const char* resultName(Result r) {
  switch (r) {
    case Result::kNone:       return "";
    case Result::kTarget:     return "target";
    case Result::kNotReached: return "notReached";
    case Result::kNoDrop:     return "noDrop";
    case Result::kStopped:    return "stopped";
    case Result::kWater:      return "water";
  }
  return "";
}

const char* phaseName(Phase p) {
  switch (p) {
    case Phase::kIdle:   return "idle";
    case Phase::kFlush:  return "flush";
    case Phase::kDump:   return "dump";
    case Phase::kSettle: return "settle";
    case Phase::kClimb:  return "climb";
    case Phase::kHold:   return "hold";
    case Phase::kDone:   return "done";
  }
  return "idle";
}

// /opvtest_N.csv (the same N again once written, so a late answer is kept).
void writeFile() {
  char path[24];
  if (s_file == 0) {
    for (uint8_t i = static_cast<uint8_t>(s_fileNo + 1); i != 0 && i < 100; i++) {
      snprintf(path, sizeof(path), "/opvtest_%u.csv", i);
      if (!storage::exists(path)) { s_file = i; break; }
    }
    if (s_file == 0) return;
    s_fileNo = s_file;
  }
  snprintf(path, sizeof(path), "/opvtest_%u.csv", s_file);
  File f = storage::openWrite(path);
  if (!f) { s_file = 0; return; }
  char line[180];
  double m = 0, b = 0;
  const bool ok = fit(m, b);
  snprintf(line, sizeof(line), "# Discreet %s OPV check: OPV %.1f bar (%s), target %.1f bar (+%.0f)%s. Result: %s\n", config::kFirmwareVersion,
           s_opvBar, s_known ? "known" : "not sure", targetBar(), s_aboveBar, predicted() ? " (predicted)" : "", resultName(s_result));
  storage::writeString(f, line);
  snprintf(line, sizeof(line), "# power %u from %ld ms, sensor top at %ld ms, pump stopped at %ld ms (%.2f bar), water seen: %s\n",
           config::kOpvPower, static_cast<long>(s_climbMs), static_cast<long>(s_topMs), static_cast<long>(s_stopMs),
           static_cast<double>(s_stopBar), s_answer == 1 ? "yes" : (s_answer == 2 ? "no" : "not said"));
  storage::writeString(f, line);
  if (s_tapMs != kNotYet) {
    snprintf(line, sizeof(line), "# WATER tapped at %ld ms: the OPV opened at about %.2f bar\n", static_cast<long>(s_tapMs), static_cast<double>(s_foundBar));
    storage::writeString(f, line);
  }
  snprintf(line, sizeof(line), "# rise at power %u: %.2f bar/s, line reads %.2f bar at 0 s\n", config::kOpvPower, ok ? m : 0.0, ok ? b : 0.0);
  storage::writeString(f, line);
  storage::writeString(f, "seconds,pumpPower,pressureBar\n");
  for (uint16_t i = 0; i < s_rowCount; i++) {
    const Row& r = s_rows[i];
    snprintf(line, sizeof(line), "%.2f,%u,%.2f\n", r.tCs / 100.0, r.power, r.bar100 / 100.0);
    storage::writeString(f, line);
  }
  f.close();
}

void toPhase(Phase p, uint32_t t) {
  s_phase = p;
  s_phaseMs = t;
}

// The pump off and the valve closed; the readings carry on (kHold).
void stopPump(uint32_t t, Result why, const char* text, bool beep) {
  pump::stop();
  valve::close();
  s_stopMs = static_cast<int32_t>(t);
  s_stopBar = static_cast<float>(pressure::bar());
  s_result = why;
  toPhase(Phase::kHold, t);
  if (beep) buzzer::play(Beep::kLook);
  say(text);
  Serial.printf("[opv check] stopped at %lu ms, %.2f bar: %s\n", static_cast<unsigned long>(t), static_cast<double>(s_stopBar), resultName(why));
}

// "Not sure": the pressure when the OPV opened, from a WATER tap at time t (ms since the start).
// The reading kOpvReactionMs before the tap; past what the sensor can trust, the line's.
float pressureAtTap(uint32_t t) {
  const uint32_t at = t > config::kOpvReactionMs ? t - config::kOpvReactionMs : 0;
  double bar = 0;
  for (uint16_t i = 0; i < s_rowCount; i++) {
    if (s_rows[i].tCs * 10u > at) break;
    bar = s_rows[i].bar100 / 100.0;
  }
  double m, b;
  if (bar >= config::kOpvTrustBar && fit(m, b)) {
    const double line = m * at / 1000.0 + b;
    if (line > bar) bar = line;
  }
  return static_cast<float>(bar);
}

void addRow(uint32_t t, double bar) {
  if (s_rowCount >= config::kOpvRows) return;
  Row& r = s_rows[s_rowCount++];
  r.tCs = static_cast<uint16_t>(t / 10);
  r.bar100 = static_cast<uint16_t>(bar < 0 ? 0 : bar * 100.0 + 0.5);
  r.power = pump::appliedPower();
}

// ---------------------------------------------------------------- the shot module's hooks
bool wants() { return s_armed; }

void start(uint32_t nowMs) {
  s_armed = false;                       // one run per START: the next brew-switch-on is a normal shot
  s_running = true;
  s_startMs = nowMs;
  s_lastRowMs = nowMs - config::kOpvRowEveryMs;
  s_rowCount = 0;
  s_fitN = s_fitT = s_fitB = s_fitTT = s_fitTB = 0;
  s_climbMs = s_topMs = s_stopMs = kNotYet;
  s_stopBar = 0;
  s_overTarget = 0;
  s_answer = 0;
  s_result = Result::kNone;
  s_file = 0;
  s_tapMs = kNotYet;
  s_foundBar = 0;
  s_fastUntilBar = s_known ? config::kOpvFastUntilBar : config::kOpvFindFastUntilBar;
  if (s_known && s_opvBar - config::kOpvFastUnderOpvBar < s_fastUntilBar) s_fastUntilBar = s_opvBar - config::kOpvFastUnderOpvBar;
  pressure::setStuckCheck(false);        // the reading sits at its top on purpose (Skorch)
  valve::close();
  toPhase(Phase::kFlush, 0);
  pump::runAt(config::kOpvFlushPower);
  say("Filling the OPV's pipe: pump flat out for 5 s");
  Serial.printf("[opv check] OPV %.1f bar, target %.1f bar\n", s_opvBar, targetBar());
}

void run(uint32_t nowMs) {
  if (s_phase == Phase::kIdle || s_phase == Phase::kDone) return;
  const uint32_t t = since(nowMs);

  // Phase changes that do not wait for a reading.
  if (s_phase == Phase::kFlush && t - s_phaseMs >= config::kOpvFlushMs) {
    pump::stop();
    valve::release();                    // lets the pressure out (version 2 boards)
    toPhase(Phase::kDump, t);
    say("Letting the pressure out");
  } else if (s_phase == Phase::kDump && t - s_phaseMs >= config::kOpvDumpMs) {
    valve::close();
    toPhase(Phase::kSettle, t);
  }

  const uint32_t inPhase = t - s_phaseMs;          // after the changes above, so a new phase starts at 0
  const uint32_t every = s_phase == Phase::kHold ? config::kOpvHoldRowEveryMs : config::kOpvRowEveryMs;
  if (nowMs - s_lastRowMs < every) return;
  s_lastRowMs = nowMs;
  const double bar = pressure::bar();
  addRow(t, bar);

  switch (s_phase) {
    case Phase::kSettle:
      if (inPhase < config::kOpvSettleMs) break;
      if (bar > (s_known ? s_opvBar - config::kOpvDroppedMarginBar : config::kOpvFindDroppedBar)) {
        stopPump(t, Result::kNoDrop, "The pressure did not drop, so the check cannot run. Brew switch off", false);
        break;
      }
      s_fast = bar < s_fastUntilBar;
      pump::runAt(s_fast ? config::kOpvFastPower : config::kOpvPower);
      if (!s_fast) s_climbMs = static_cast<int32_t>(t);
      toPhase(Phase::kClimb, t);
      say(s_known ? "Climbing: watch the OPV's pipe" : "Climbing: tap WATER the moment water comes from the OPV's pipe");
      break;

    case Phase::kClimb: {
      if (!s_fast && bar >= fitFromBar() && bar <= config::kOpvFitToBar) {   // the rise at kOpvPower
        const double ts = t / 1000.0;
        s_fitN += 1; s_fitT += ts; s_fitB += bar; s_fitTT += ts * ts; s_fitTB += ts * bar;
      }
      if (s_fast && bar >= s_fastUntilBar) {
        s_fast = false;
        s_climbMs = static_cast<int32_t>(t);
        pump::runAt(config::kOpvPower);
      }
      if (s_topMs == kNotYet && bar >= kTopBar - 0.005) s_topMs = static_cast<int32_t>(t);
      bool reached = false;
      if (!predicted()) {
        s_overTarget = bar >= targetBar() ? s_overTarget + 1 : 0;
        reached = s_overTarget >= 2;                               // two in a row: one can be noise
      } else if (!s_known) {                                       // Not sure: time past the top (Skorch)
        reached = s_topMs != kNotYet && static_cast<int32_t>(t) - s_topMs >= static_cast<int32_t>(config::kOpvFindPastTopMs);
      } else if (bar >= config::kOpvTrustBar) {
        const int32_t due = lineReachesMs(targetBar());
        if (due != kNotYet) reached = static_cast<int32_t>(t) >= due;
        else if (s_topMs != kNotYet) reached = static_cast<int32_t>(t) - s_topMs >= 3000;   // no rise to go on
      }
      if (reached) {
        char text[96];
        if (s_known) snprintf(text, sizeof(text), "%.1f bar%s. Did you see water from the OPV?", targetBar(), predicted() ? " (predicted)" : "");
        else snprintf(text, sizeof(text), "No water by %.0f s past 12 bar", config::kOpvFindPastTopMs / 1000.0);
        stopPump(t, Result::kTarget, text, true);
      } else if (inPhase >= config::kOpvMaxClimbMs) {
        stopPump(t, Result::kNotReached, s_known ? "Could not reach the target in 30 s. Did you see water from the OPV?"
                                                 : "No tap in 30 s", true);
      }
      break;
    }

    case Phase::kHold:
      if (inPhase >= config::kOpvHoldMs) {
        toPhase(Phase::kDone, t);
        writeFile();
      }
      break;

    default:
      break;
  }
}

void end() {
  pressure::setStuckCheck(true);
  valve::close();
  if (s_phase != Phase::kIdle && s_phase != Phase::kDone) {
    if (s_stopMs == kNotYet) {
      pump::stop();
      s_stopMs = static_cast<int32_t>(s_rowCount ? s_rows[s_rowCount - 1].tCs * 10u : 0u);
      s_stopBar = s_rowCount ? s_rows[s_rowCount - 1].bar100 / 100.0f : 0.0f;
      s_result = Result::kStopped;
      say("Stopped: the brew switch went off");
    }
    s_phase = Phase::kDone;
    writeFile();
  }
  s_running = false;
}

uint32_t maxMs() {
  return config::kOpvFlushMs + config::kOpvDumpMs + config::kOpvSettleMs + config::kOpvMaxClimbMs + config::kOpvHoldMs + 10000;
}

// Done, or reset part way (the pump stays off until the brew switch goes off).
bool finished() { return s_phase == Phase::kDone || (s_running && s_phase == Phase::kIdle); }

const shot::TestRunner kRunner = {wants, start, run, end, maxMs, finished};

// ---------------------------------------------------------------- the page
WebServer* s_server = nullptr;

using web_reply::readBody;
using web_reply::sendError;
using web_reply::sendJson;
using web_reply::sendOk;

void handleGet() {
  JsonDocument doc;
  doc["firmware"] = config::kFirmwareVersion;
  doc["armed"] = s_armed;
  doc["forgotten"] = s_forgotten;      // "message" says why
  doc["phase"] = phaseName(s_phase);
  doc["result"] = resultName(s_result);
  doc["message"] = s_message;
  doc["opvBar"] = s_opvBar;
  doc["known"] = s_known;
  doc["aboveBar"] = s_aboveBar;
  doc["targetBar"] = targetBar();
  doc["predicted"] = predicted();
  doc["climbMs"] = s_climbMs;
  doc["topMs"] = s_topMs;
  doc["stopMs"] = s_stopMs;
  doc["stopBar"] = s_stopBar;
  doc["answer"] = s_answer;
  doc["tapMs"] = s_tapMs;
  doc["foundBar"] = s_foundBar;
  doc["file"] = s_file;
  double m = 0, b = 0;
  const bool ok = fit(m, b);
  doc["lineSlope"] = ok ? m : 0.0;           // bar per second at kOpvPower (0 = none)
  doc["lineAt0"] = ok ? b : 0.0;             // the line's reading at 0 s
  doc["brewSwitchOn"] = shot::brewSwitchOn();
  doc["pressureBar"] = pressure::bar();
  doc["rowCount"] = s_rowCount;
  const long from = atol(s_server->arg("from").c_str());   // "" = 0
  JsonArray rows = doc["rows"].to<JsonArray>();
  for (long i = from < 0 ? 0 : from, n = 0; i < s_rowCount && n < kRowsPerRequest; i++, n++) {
    JsonArray r = rows.add<JsonArray>();
    r.add(s_rows[i].tCs / 100.0);
    r.add(s_rows[i].bar100 / 100.0);
    r.add(s_rows[i].power);
  }
  sendJson(*s_server, 200, doc);
}

void handlePost() {
  JsonDocument doc;
  if (!readBody(*s_server, doc)) return;
  const char* action = doc["action"] | "";

  if (strcmp(action, "start") == 0) {
    if (shot::brewSwitchOn()) { sendError(*s_server, 409, "Turn the brew switch off first"); return; }
    if (shot::otherTestWaiting(&kRunner)) { sendError(*s_server, 409, "The pump test is waiting for the brew switch: stop it first"); return; }
    if (settings::active().pidOnly) { sendError(*s_server, 409, config::kTestNotInPidOnly); return; }
    if (!valve::fitted()) { sendError(*s_server, 409, "This test needs the 3-way valve relay: switch it on in Settings, Advanced"); return; }
    const double opv = doc["opvBar"] | 12.0;
    if (!(opv >= config::kOpvMinBar && opv <= config::kOpvMaxBar)) { sendError(*s_server, 400, "OPV must be 6 to 12 bar"); return; }
    const bool known = doc["known"] | true;
    const double above = doc["aboveBar"] | config::kOpvAboveBar;
    if (!(above >= config::kOpvAboveBar && above <= config::kOpvMaxAboveBar) || opv + above > config::kOpvMaxTargetBar) {
      sendError(*s_server, 400, "aboveBar must be 1 to 2, and the OPV plus it 14 bar at most");
      return;
    }
    if (!s_rows) s_rows = new (std::nothrow) Row[config::kOpvRows];
    if (!s_rows) { sendError(*s_server, 500, "Not enough memory: switch the machine off and on, then try again"); return; }
    s_opvBar = opv;
    s_known = known;
    s_aboveBar = above;
    s_armed = true;
    s_armedMs = millis();
    s_forgotten = false;
    s_phase = Phase::kIdle;
    s_result = Result::kNone;
    s_rowCount = 0;
    say("Blind basket in, then turn the brew switch on and leave it on");
  } else if (strcmp(action, "stop") == 0) {
    if (s_running && (s_phase == Phase::kFlush || s_phase == Phase::kDump || s_phase == Phase::kSettle || s_phase == Phase::kClimb)) {
      stopPump(since(millis()), Result::kStopped, "Stopped. Brew switch off", false);
    } else {
      s_armed = s_forgotten = false;
      if (s_phase == Phase::kIdle) say("");
    }
  } else if (strcmp(action, "reset") == 0) {          // back to the start: the pump off, the last result gone
    if (s_running && s_phase != Phase::kIdle && s_phase != Phase::kDone) {
      pump::stop();
      valve::close();
      if (s_stopMs == kNotYet) { s_stopMs = static_cast<int32_t>(since(millis())); s_result = Result::kStopped; }
      writeFile();                                     // keep what was logged
    }
    s_armed = s_forgotten = false;
    s_phase = Phase::kIdle;                            // finished() while the brew switch is still on
    s_result = Result::kNone;
    s_rowCount = 0;
    s_answer = 0;
    s_tapMs = kNotYet;
    s_foundBar = 0;
    s_climbMs = s_topMs = s_stopMs = kNotYet;
    s_fitN = s_fitT = s_fitB = s_fitTT = s_fitTB = 0;
    say("");
  } else if (strcmp(action, "water") == 0) {          // "Not sure": water seen at the pipe
    if (!s_running || s_known || s_phase != Phase::kClimb) { sendError(*s_server, 409, "Only while a Not sure check is climbing"); return; }
    const uint32_t t = since(millis());
    s_tapMs = static_cast<int32_t>(t);
    s_foundBar = pressureAtTap(t);
    s_answer = 1;
    char text[64];
    snprintf(text, sizeof(text), "Your OPV opens at about %.1f bar", static_cast<double>(s_foundBar));
    stopPump(t, Result::kWater, text, true);
  } else if (strcmp(action, "answer") == 0) {
    if (s_phase != Phase::kHold && s_phase != Phase::kDone) { sendError(*s_server, 409, "No check has finished yet"); return; }
    s_answer = (doc["water"] | false) ? 1 : 2;
    if (s_phase == Phase::kDone) writeFile();   // already saved: again, with the answer
  } else {
    sendError(*s_server, 400, "Unknown action");
    return;
  }
  sendOk(*s_server);
}

}  // namespace

void begin(WebServer& server) {
  s_server = &server;
  server.on("/api/opvcheck", HTTP_GET, handleGet);
  server.on("/api/opvcheck", HTTP_POST, handlePost);
  shot::addTestRunner(&kRunner);
}

void update(uint32_t nowMs) {
  // START, and the brew switch not turned on (signed: START sets its time a moment after this pass began)
  if (s_armed && !shot::brewSwitchOn() && static_cast<int32_t>(nowMs - s_armedMs) >= static_cast<int32_t>(config::kTestSwitchOnMs)) {
    s_armed = false;
    s_forgotten = true;
    say(config::kTestForgotten);
    buzzer::play(Beep::kLook);
  }
  if (!shot::testRunning()) pressure::setStuckCheck(true);   // E2 back on whenever no check is running
}

}  // namespace opv_check
