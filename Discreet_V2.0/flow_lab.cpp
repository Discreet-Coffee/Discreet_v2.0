// ============================================================================
//  flow_lab.cpp  -  TEMPORARY. See flow_lab.h.
// ============================================================================
#include "flow_lab.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>
#include <stdlib.h>

#include "buzzer.h"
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

// ---------------------------------------------------------------- OPV test
// A blind basket, the pump at one power, the pressure read 20 times a second. The pump stops
// when the pressure goes flat (the OPV has opened below the sensor's top), or a set time past
// the sensor's top (the time the rise so far says 13 bar is reached), or after 20 s. The
// readings carry on for 20 s after, with the brew switch on, to show if the pressure holds.
enum class OpvPhase : uint8_t { kIdle, kPump, kPastTop, kHold, kDone };

struct OpvRow {
  uint16_t tCs;          // hundredths of a second since the pump started
  uint16_t bar100;       // pressure x 100
  uint8_t  power;        // applied pump power
};

constexpr double kOpvTopBar = config::kPressureFullScaleBar * config::kSensorStuckHighCount / config::kAdcMaxCount;
constexpr int32_t kNotYet = -1;

void writeLine(File& f, const char* text);   // in the test shots part below

bool        s_opvArmed = false;
uint8_t     s_opvPower = config::kOpvTestDefaultPower;
OpvPhase    s_opvPhase = OpvPhase::kIdle;
uint32_t    s_opvStartMs = 0;            // the pump started
uint32_t    s_opvLastRowMs = 0;
OpvRow      s_opvRows[config::kOpvRows];
uint16_t    s_opvRowCount = 0;
double      s_fitN = 0, s_fitT = 0, s_fitB = 0, s_fitTT = 0, s_fitTB = 0;   // least squares sums (t in s)
int32_t     s_opvTopMs = kNotYet;        // the sensor first read its top (ms since the pump started)
int32_t     s_opvStopDueMs = kNotYet;    // past the top: when the pump is due to stop
bool        s_opvFast = false;           // the fast start (kOpvFastPower until kOpvFastUntilBar)
int32_t     s_opvStopMs = kNotYet;       // the pump stopped
int32_t     s_opvWaterMs = kNotYet;      // WATER SEEN pressed
uint8_t     s_opvAnswer = 0;             // did the OPV open: 0 not said, 1 yes, 2 no
float       s_opvMaxBar = 0;
float       s_opvStopBar = 0;            // the reading when the pump stopped
char        s_opvWhy[64] = "";           // why the pump stopped
char        s_opvMessage[120] = "Not armed";
uint8_t     s_opvFile = 0;               // N of /opvtest_N.csv (0 = not written)
uint8_t     s_opvFileNo = 0;             // the last N used, so the next run takes a new one

uint32_t opvSince(uint32_t nowMs) { return nowMs - s_opvStartMs; }

// The rise rate (bar per second) and where the line starts, from the readings between
// kOpvFitFromBar and kOpvFitToBar. False if there are too few to trust.
bool opvFit(double& slope, double& intercept) {
  const double d = s_fitN * s_fitTT - s_fitT * s_fitT;
  if (s_fitN < 5 || d <= 0) return false;
  slope = (s_fitN * s_fitTB - s_fitT * s_fitB) / d;
  intercept = (s_fitB - slope * s_fitT) / s_fitN;
  return slope > 0.05;
}

// The fitted line's reading at this time (ms since the pump started); -1 = no fit or no time.
double opvLineBarAt(int32_t ms) {
  double m, b;
  if (ms < 0 || !opvFit(m, b)) return -1;
  return m * ms / 1000.0 + b;
}

// When the fitted line reaches this pressure, in ms since the pump started (kNotYet = no fit).
int32_t opvPredictMs(double bar) {
  double m, b;
  if (!opvFit(m, b)) return kNotYet;
  const double t = (bar - b) / m;
  return t < 0 ? 0 : static_cast<int32_t>(t * 1000.0);
}

// Writes /opvtest_N.csv (the same N again if it was already written, so a late answer is kept).
void opvWriteFile() {
  char path[24];
  if (s_opvFile == 0) {
    for (uint8_t i = static_cast<uint8_t>(s_opvFileNo + 1); i != 0 && i < 100; i++) {
      snprintf(path, sizeof(path), "/opvtest_%u.csv", i);
      if (!storage::exists(path)) { s_opvFile = i; break; }
    }
    if (s_opvFile == 0) return;
    s_opvFileNo = s_opvFile;
  }
  snprintf(path, sizeof(path), "/opvtest_%u.csv", s_opvFile);
  File f = storage::openWrite(path);
  if (!f) { s_opvFile = 0; return; }
  char line[160];
  double m = 0, b = 0;
  const bool fit = opvFit(m, b);
  snprintf(line, sizeof(line), "# Discreet %s OPV test, power %u. Stopped: %s\n", config::kFirmwareVersion, s_opvPower, s_opvWhy);
  writeLine(f, line);
  snprintf(line, sizeof(line), "# sensor top at %ld ms, pump stopped at %ld ms (%.2f bar), water seen at %ld ms, OPV opened: %s\n",
           static_cast<long>(s_opvTopMs), static_cast<long>(s_opvStopMs), static_cast<double>(s_opvStopBar),
           static_cast<long>(s_opvWaterMs), s_opvAnswer == 1 ? "yes" : (s_opvAnswer == 2 ? "no" : "not said"));
  writeLine(f, line);
  snprintf(line, sizeof(line), "# rise %.2f bar/s (fitted %.1f to %.1f bar): 12 bar at %ld ms, 13 bar at %ld ms (-1 = none)\n",
           fit ? m : 0.0, config::kOpvFitFromBar, config::kOpvFitToBar, static_cast<long>(opvPredictMs(12.0)),
           static_cast<long>(opvPredictMs(config::kOpvPredictBar)));
  writeLine(f, line);
  snprintf(line, sizeof(line), "# the line carried on past 12 bar reads %.2f bar at WATER SEEN (-1 = none)\n", opvLineBarAt(s_opvWaterMs));
  writeLine(f, line);
  writeLine(f, "seconds,pumpPower,pressureBar\n");
  for (uint16_t i = 0; i < s_opvRowCount; i++) {
    const OpvRow& r = s_opvRows[i];
    snprintf(line, sizeof(line), "%.2f,%u,%.2f\n", r.tCs / 100.0, r.power, r.bar100 / 100.0);
    writeLine(f, line);
  }
  f.close();
}

void opvStopPump(uint32_t nowMs, const char* why, uint8_t beeps) {
  pump::stop();
  s_opvStopMs = static_cast<int32_t>(opvSince(nowMs));
  s_opvStopBar = static_cast<float>(pressure::bar());
  snprintf(s_opvWhy, sizeof(s_opvWhy), "%s", why);
  s_opvPhase = OpvPhase::kHold;
  if (beeps) buzzer::play({BeepKind::kGoodNews, beeps});
  snprintf(s_opvMessage, sizeof(s_opvMessage), "Pump stopped (%s) at %.2f bar. Did water come out of the OPV? Keep the brew switch on 20 s",
           why, static_cast<double>(s_opvStopBar));
  Serial.printf("[opv test] pump stopped at %ld ms, %.2f bar: %s\n", static_cast<long>(s_opvStopMs), static_cast<double>(s_opvStopBar), why);
}

bool opvWants() { return s_opvArmed; }

void opvStart(uint32_t nowMs) {
  s_opvArmed = false;                    // one run per ARM: the next brew-switch-on is a normal shot
  s_opvPhase = OpvPhase::kPump;
  s_opvStartMs = nowMs;
  s_opvLastRowMs = nowMs - config::kOpvRowEveryMs;
  s_opvRowCount = 0;
  s_fitN = s_fitT = s_fitB = s_fitTT = s_fitTB = 0;
  s_opvTopMs = s_opvStopDueMs = s_opvStopMs = s_opvWaterMs = kNotYet;
  pressure::setStuckCheck(false);        // no E2 in this test: the reading sits at its top on purpose (Skorch)
  s_opvAnswer = 0;
  s_opvMaxBar = 0;
  s_opvStopBar = 0;
  s_opvWhy[0] = '\0';
  s_opvFile = 0;
  s_opvFast = s_opvPower < config::kOpvFastPower;
  pump::runAt(s_opvFast ? config::kOpvFastPower : s_opvPower);
  snprintf(s_opvMessage, sizeof(s_opvMessage), "Pumping: power %u to 10 bar, then %u. One beep = the sensor reads its top (12 bar)",
           s_opvFast ? config::kOpvFastPower : s_opvPower, s_opvPower);
  Serial.printf("[opv test] pumping at %u\n", s_opvPower);
}

void opvRun(uint32_t nowMs) {
  if (s_opvPhase == OpvPhase::kDone || s_opvPhase == OpvPhase::kIdle) return;
  const uint32_t every = s_opvPhase == OpvPhase::kHold ? config::kOpvHoldRowEveryMs : config::kOpvRowEveryMs;
  if (nowMs - s_opvLastRowMs < every) return;
  s_opvLastRowMs = nowMs;
  const uint32_t t = opvSince(nowMs);
  const double bar = pressure::bar();
  if (bar > s_opvMaxBar) s_opvMaxBar = static_cast<float>(bar);
  const bool pumping = s_opvPhase == OpvPhase::kPump || s_opvPhase == OpvPhase::kPastTop;
  if (s_opvRowCount < config::kOpvRows) {
    OpvRow& r = s_opvRows[s_opvRowCount++];
    r.tCs = static_cast<uint16_t>(t / 10);
    r.bar100 = static_cast<uint16_t>(bar < 0 ? 0 : bar * 100.0 + 0.5);
    r.power = pump::appliedPower();
  }

  if (s_opvPhase == OpvPhase::kHold) {
    if (static_cast<int32_t>(t) - s_opvStopMs >= static_cast<int32_t>(config::kOpvHoldMs)) {
      s_opvPhase = OpvPhase::kDone;
      opvWriteFile();
      snprintf(s_opvMessage, sizeof(s_opvMessage), "Done: brew switch off. Saved opvtest_%u.csv. Pump stopped at %.2f bar (%s)",
               s_opvFile, static_cast<double>(s_opvStopBar), s_opvWhy);
    }
    return;
  }
  if (!pumping) return;

  // The rise rate at the chosen power, below the sensor's top: the line carried on past 12 bar.
  if (s_opvPhase == OpvPhase::kPump && !s_opvFast && bar >= config::kOpvFitFromBar && bar <= config::kOpvFitToBar) {
    const double ts = t / 1000.0;
    s_fitN += 1; s_fitT += ts; s_fitB += bar; s_fitTT += ts * ts; s_fitTB += ts * bar;
  }

  // The fast start: until the reading reaches kOpvFastUntilBar, then the chosen power (Skorch).
  if (s_opvFast && bar >= config::kOpvFastUntilBar) {
    s_opvFast = false;
    pump::runAt(s_opvPower);
    Serial.printf("[opv test] %.2f bar at %lu ms: now power %u\n", bar, static_cast<unsigned long>(t), s_opvPower);
  }

  if (s_opvPhase == OpvPhase::kPump && bar >= kOpvTopBar - 0.005) {
    s_opvTopMs = static_cast<int32_t>(t);
    buzzer::play({BeepKind::kGoodNews, 1});                            // the only beep in the test
    s_opvStopDueMs = s_opvTopMs + static_cast<int32_t>(config::kOpvPastTopMs);
    s_opvPhase = OpvPhase::kPastTop;
    snprintf(s_opvMessage, sizeof(s_opvMessage), "Sensor at its top (12 bar). Pumping 10 s more: tap WATER SEEN when the OPV opens");
    Serial.printf("[opv test] sensor top at %ld ms\n", static_cast<long>(s_opvTopMs));
  }
  if (s_opvPhase == OpvPhase::kPastTop) {
    if (static_cast<int32_t>(t) >= s_opvStopDueMs) opvStopPump(nowMs, "10 s past the sensor top", 0);
    return;
  }
  if (t >= config::kOpvMaxPumpMs) opvStopPump(nowMs, "30 s limit", 0);
}

void opvEnd() {
  pressure::setStuckCheck(true);
  if (s_opvPhase == OpvPhase::kPump || s_opvPhase == OpvPhase::kPastTop || s_opvPhase == OpvPhase::kHold) {
    if (s_opvStopMs == kNotYet) {
      pump::stop();
      s_opvStopMs = static_cast<int32_t>(s_opvRowCount ? s_opvRows[s_opvRowCount - 1].tCs * 10u : 0u);
      snprintf(s_opvWhy, sizeof(s_opvWhy), "brew switch off");
      s_opvStopBar = s_opvRowCount ? s_opvRows[s_opvRowCount - 1].bar100 / 100.0f : 0.0f;
    }
    s_opvPhase = OpvPhase::kDone;
    opvWriteFile();
    snprintf(s_opvMessage, sizeof(s_opvMessage), "Brew switch off. Saved opvtest_%u.csv. Pump stopped at %.2f bar (%s)",
             s_opvFile, static_cast<double>(s_opvStopBar), s_opvWhy);
  }
}

uint32_t opvMaxMs() { return config::kOpvMaxPumpMs + config::kOpvPastTopMs + config::kOpvHoldMs + 10000; }

const char* opvPhaseName(OpvPhase p) {
  switch (p) {
    case OpvPhase::kIdle:    return "idle";
    case OpvPhase::kPump:    return "pump";
    case OpvPhase::kPastTop: return "pastTop";
    case OpvPhase::kHold:    return "hold";
    case OpvPhase::kDone:    return "done";
  }
  return "idle";
}

// ---------------------------------------------------------------- one runner for both tests
bool s_opvRunning = false;               // this brew-switch-on is the OPV test (else the flow test)

bool anyWants() { return opvWants() || wants(); }
void anyStart(uint32_t nowMs) {
  s_opvRunning = opvWants();
  if (s_opvRunning) opvStart(nowMs); else start(nowMs);
}
void anyRun(uint32_t nowMs) { if (s_opvRunning) opvRun(nowMs); else run(nowMs); }
void anyEnd() { if (s_opvRunning) opvEnd(); else end(); }
uint32_t anyMaxMs() { return (s_opvRunning || opvWants()) ? opvMaxMs() : plannedMs(); }   // asked before start()
bool anyFinished() { return s_opvRunning ? s_opvPhase == OpvPhase::kDone : finished(); }

const shot::TestRunner kRunner = {anyWants, anyStart, anyRun, anyEnd, anyMaxMs, anyFinished};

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
  JsonDocument doc;
  doc["error"] = message;
  sendJson(code, doc);
}

void handleGet() {
  JsonDocument doc;
  doc["firmware"] = config::kFirmwareVersion;
  JsonObject flow = doc["flow"].to<JsonObject>();
  flow["armed"] = s_armed;
  flow["phase"] = phaseName(s_phase);
  flow["message"] = s_message;
  flow["seconds"] = s_seconds;
  flow["next"] = s_next;
  flow["power"] = s_power;
  flow["liveG"] = (s_phase == Phase::kPump || s_phase == Phase::kDrain) ? liveGrams() : 0.0f;
  flow["scale"] = scale::available();
  JsonArray powers = flow["powers"].to<JsonArray>();
  for (uint8_t i = 0; i < s_powerCount; i++) powers.add(s_powers[i]);
  JsonArray results = flow["results"].to<JsonArray>();
  for (uint8_t i = 0; i < s_resultCount; i++) {
    const FlowResult& r = s_results[i];
    JsonObject o = results.add<JsonObject>();
    o["power"] = r.power;
    o["pumpMs"] = r.pumpMs;
    o["grams"] = r.grams;
    o["avgBar"] = r.avgBar;
    o["maxBar"] = r.maxBar;
    o["scale"] = r.scale;
  }

  JsonObject log = doc["log"].to<JsonObject>();
  log["on"] = s_logOn;
  log["logging"] = s_logging || s_finishing;
  JsonArray shots = log["shots"].to<JsonArray>();
  for (uint8_t i = 0; i < s_shotCount; i++) {
    const ShotSummary& s = s_shots[i];
    JsonObject o = shots.add<JsonObject>();
    o["file"] = s.number;
    o["seconds"] = s.seconds;
    o["pumpedG"] = s.pumpedG;
    o["predictedG"] = s.predictedG;
    o["scaleG"] = s.scaleG;
    o["cupG"] = s.cupG;
    o["avgBar"] = s.avgBar;
  }

  JsonObject opv = doc["opv"].to<JsonObject>();
  opv["armed"] = s_opvArmed;
  opv["phase"] = opvPhaseName(s_opvPhase);
  opv["message"] = s_opvMessage;
  opv["power"] = s_opvPower;
  opv["topMs"] = s_opvTopMs;
  opv["stopMs"] = s_opvStopMs;
  opv["stopBar"] = s_opvStopBar;
  opv["maxBar"] = s_opvMaxBar;
  opv["why"] = s_opvWhy;
  opv["waterMs"] = s_opvWaterMs;
  opv["answer"] = s_opvAnswer;
  opv["file"] = s_opvFile;
  { double m = 0, b = 0; opv["riseBarPerS"] = opvFit(m, b) ? m : 0.0; }
  opv["predict12Ms"] = opvPredictMs(12.0);
  opv["predict13Ms"] = opvPredictMs(config::kOpvPredictBar);
  opv["waterLineBar"] = opvLineBarAt(s_opvWaterMs);
  opv["fastPower"] = config::kOpvFastPower;
  opv["fastUntilBar"] = config::kOpvFastUntilBar;
  opv["rowCount"] = s_opvRowCount;
  {                                          // the readings from ?opvFrom=N on, at most 40 at a time (memory: H7 seen at 120)
    const long from = atol(s_server->arg("opvFrom").c_str());   // "" = 0
    JsonArray rows = opv["rows"].to<JsonArray>();
    for (long i = from < 0 ? 0 : from, n = 0; i < s_opvRowCount && n < 40; i++, n++) {
      JsonArray r = rows.add<JsonArray>();
      r.add(s_opvRows[i].tCs / 100.0);
      r.add(s_opvRows[i].bar100 / 100.0);
      r.add(s_opvRows[i].power);
    }
  }

  JsonObject live = doc["live"].to<JsonObject>();
  live["brewSwitchOn"] = shot::brewSwitchOn();
  live["pumpPower"] = pump::appliedPower();
  live["pressureBar"] = pressure::bar();
  live["scaleG"] = scale::available() ? scale::weightG() : 0.0f;
  live["pumpedG"] = predict::pumpedG();
  live["predictedG"] = predict::weightG();

  JsonObject model = doc["model"].to<JsonObject>();
  model["ready"] = predict::ready();
  model["stallBar"] = config::kPredictStallBar;
  model["retainG"] = config::kPredictRetainG;
  JsonArray table = model["table"].to<JsonArray>();
  for (uint8_t i = 0; i < config::kPredictFlowTableRows; i++) {
    JsonObject o = table.add<JsonObject>();
    o["power"] = config::kPredictFlowTable[i].power;
    o["gPerS"] = config::kPredictFlowTable[i].gPerS;
  }
  sendJson(200, doc);
}

void handlePost() {
  JsonDocument doc;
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
    s_opvArmed = false;                            // one test at a time
    s_phase = Phase::kIdle;
    snprintf(s_message, sizeof(s_message), "Armed: portafilter out, jug under the group, brew switch on to run all %u powers", s_powerCount);
    char head[96];
    snprintf(head, sizeof(head), "# Discreet %s flow test sweep, %u powers, %u s each\n", config::kFirmwareVersion, s_powerCount, s_seconds);
    saveLine(head);
    saveLine("power,pumpSeconds,grams,gPerS,avgBar,maxBar,weighedBy\n");
  } else if (strcmp(action, "opv") == 0) {
    if (shot::brewSwitchOn()) { sendError(409, "Turn the brew switch off first"); return; }
    const int p = doc["power"] | static_cast<int>(config::kOpvTestDefaultPower);
    if (p < config::kFlowTestMinPower || p > config::kFlowTestMaxPower) { sendError(400, "power must be 80 to 255"); return; }
    s_opvPower = static_cast<uint8_t>(p);
    s_opvArmed = true;
    s_armed = false;                               // one test at a time
    s_opvPhase = OpvPhase::kIdle;
    snprintf(s_opvMessage, sizeof(s_opvMessage), "Armed at power %u: blind basket in, then brew switch on and leave it on", s_opvPower);
  } else if (strcmp(action, "water") == 0 || strcmp(action, "nowater") == 0) {
    const bool water = strcmp(action, "water") == 0;
    if (s_opvPhase == OpvPhase::kIdle) { sendError(409, "No OPV test run yet"); return; }
    if (water && s_opvWaterMs == kNotYet && s_opvPhase != OpvPhase::kDone) s_opvWaterMs = static_cast<int32_t>(opvSince(millis()));
    s_opvAnswer = water ? 1 : 2;
    if (s_opvPhase == OpvPhase::kDone) opvWriteFile();   // already saved: save again with the answer
  } else if (strcmp(action, "stop") == 0) {
    if (shot::testRunning() && s_opvRunning && (s_opvPhase == OpvPhase::kPump || s_opvPhase == OpvPhase::kPastTop)) {
      opvStopPump(millis(), "STOP pressed", 0);
    } else if (shot::testRunning() && !s_opvRunning && s_phase != Phase::kDone) {
      stopSweep("Stopped. Brew switch off");       // mid-sweep: the pump stops now
    } else {
      s_armed = false; s_opvArmed = false; say("Not armed");
      if (s_opvPhase == OpvPhase::kIdle) snprintf(s_opvMessage, sizeof(s_opvMessage), "Not armed");
    }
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
  if (!shot::testRunning()) pressure::setStuckCheck(true);   // E2 back on whenever no test is running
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
