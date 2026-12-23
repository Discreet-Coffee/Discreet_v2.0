// ============================================================================
//  flow_lab.cpp  -  calibrating predicted weight. See flow_lab.h.
// ============================================================================
#include "flow_lab.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>
#include <string.h>
#include <memory>
#include <new>

#include "buzzer.h"
#include "config.h"
#include "predict.h"
#include "pressure.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "storage.h"
#include "types.h"
#include "web_reply.h"

namespace flow_lab {

namespace {

constexpr uint8_t kMaxResults = 32;     // flow runs kept (several sweeps)
constexpr uint8_t kMaxShots   = 30;     // logged shots kept (in /shots.json and as /shotlog_N.csv), Skorch 2026-12-21
constexpr uint8_t kMaxLogFileNo = 99;   // the files go round /shotlog_1.csv to /shotlog_99.csv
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
uint32_t   s_armedMs = 0;                // when START was tapped, or the brew switch went off part way
bool       s_partWay = false;
bool       s_forgotten = false;          // START, and no brew switch: the test was reset (config.h kTestSwitchOnMs)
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
    s_armedMs = millis();
    s_partWay = true;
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
void refit();   // learning (below)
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
  uint32_t shotNo;       // shot::shotNumber() of the logged shot
  float    avgBar;
  float    highS;        // seconds above the high pressure (predict.h)
  bool     failed;       // it ended in an error (E1, E2 or E8): never learnt from
};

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
float       s_pendingCupG = kNoWeight;   // a cup weight that came in during the last 3 s of logging
uint32_t    s_logShotNo = 0;             // shot::shotNumber() of the shot being logged
bool        s_logFailed = false;         // it ended in an error
float       s_endPumpedG = 0;            // predict.h's numbers as the brew switch went off: another shot may start
float       s_endPredictedG = 0;         // counting within the 3 s before the file is written (2026-12-23)
float       s_endHighS = 0;
bool        s_report = false;            // a logged shot weighed by a scale: "cup X g, predicted Y g" (2026-12-21)
float       s_reportCupG = 0;
float       s_reportPredictedG = 0;
const char* s_reportBy = "";

int16_t tenths(float v) {
  const float x = roundf(v * 10.0f);
  return static_cast<int16_t>(x > 32767.0f ? 32767.0f : (x < -32767.0f ? -32767.0f : x));
}

// Writes the log to /shotlog_N.csv. Returns N, or 0 if it could not. N goes round 1 to 99,
// and the file kMaxShots back is deleted, so the card keeps only the shots in the list.
uint8_t writeLog() {
  char path[24];
  const uint8_t n = static_cast<uint8_t>(s_fileNo % kMaxLogFileNo + 1);
  snprintf(path, sizeof(path), "/shotlog_%u.csv", n);
  storage::remove(path);                          // an old file of that number goes first
  const uint8_t old = static_cast<uint8_t>(n > kMaxShots ? n - kMaxShots : n + kMaxLogFileNo - kMaxShots);
  char oldPath[24];
  snprintf(oldPath, sizeof(oldPath), "/shotlog_%u.csv", old);
  if (storage::exists(oldPath)) storage::remove(oldPath);
  File f = storage::openWrite(path);
  if (!f) return 0;
  char line[120];
  const predict::Calibration& cal = predict::calibration();
  snprintf(line, sizeof(line), "# Discreet %s test shot. Model: stall %.1f bar, retain %.1f g + %.2f g/s above %.1f bar%s\n",
           config::kFirmwareVersion, cal.stallBar, static_cast<double>(cal.retainG), static_cast<double>(cal.highLossGPerS),
           cal.highBar, predict::usingBuiltIn() ? " (built in)" : "");
  storage::writeString(f, line);
  storage::writeString(f, "seconds,pumpPower,pressureBar,scaleG,pumpedG,predictedG\n");
  for (uint16_t i = 0; i < s_rowCount; i++) {
    const LogRow& r = s_rows[i];
    char scaleText[12] = "";
    if (r.scale10 != kNoScaleRow) snprintf(scaleText, sizeof(scaleText), "%.1f", r.scale10 / 10.0);
    snprintf(line, sizeof(line), "%.2f,%u,%.2f,%s,%.1f,%.1f\n", r.tCs / 100.0, r.power, r.bar20 / 20.0, scaleText,
             r.pumped10 / 10.0, r.predicted10 / 10.0);
    storage::writeString(f, line);
  }
  f.close();
  s_fileNo = n;
  return n;
}

// The shot list, kept on the card so it survives restarts and updates (Skorch, 2026-12-21):
// /shots.json, {"shots":[[file, seconds, pumpedG, predictedG, scaleG, cupG, avgBar, highS, failed], ...]}
// (-1 = no weight; failed, 1 = ended in an error, is not in files from before 2026-12-23). Written after each logged shot and each cup weight.
bool saveShots() {
  JsonDocument doc;
  JsonArray list = doc["shots"].to<JsonArray>();
  for (uint8_t i = 0; i < s_shotCount; i++) {
    const ShotSummary& s = s_shots[i];
    JsonArray r = list.add<JsonArray>();
    r.add(s.number);
    r.add(roundf(s.seconds * 100) / 100);
    r.add(roundf(s.pumpedG * 10) / 10);
    r.add(roundf(s.predictedG * 10) / 10);
    r.add(s.scaleG < 0 ? -1.0f : roundf(s.scaleG * 10) / 10);
    r.add(s.cupG < 0 ? -1.0f : roundf(s.cupG * 10) / 10);
    r.add(roundf(s.avgBar * 100) / 100);
    r.add(roundf(s.highS * 10) / 10);
    r.add(s.failed ? 1 : 0);
  }
  String text;
  serializeJson(doc, text);
  return storage::writeAtomic(config::kShotsFile, config::kShotsTempPath, config::kShotsBackupPath, text.c_str(), text.length());
}

bool isUsableShotsText(const char* text, size_t len) {
  JsonDocument doc;
  return !deserializeJson(doc, text, len) && doc["shots"].is<JsonArray>();
}

void loadShots() {
  static const char* const kPaths[] = {config::kShotsFile, config::kShotsTempPath, config::kShotsBackupPath};
  constexpr size_t kTextBytes = 4096;
  std::unique_ptr<char[]> text(new (std::nothrow) char[kTextBytes]);   // only needed here, at start-up: given back afterwards
  uint8_t used = 0;
  s_shotCount = 0;
  if (text && storage::readFirstValid(kPaths, 3, isUsableShotsText, text.get(), kTextBytes, &used)) {
    JsonDocument doc;
    deserializeJson(doc, static_cast<const char*>(text.get()), strlen(text.get()));
    for (JsonArray r : doc["shots"].as<JsonArray>()) {
      if (s_shotCount == kMaxShots || r.size() < 8) break;
      ShotSummary& s = s_shots[s_shotCount++];
      s.number = r[0] | 0;
      s.seconds = r[1] | 0.0f;
      s.pumpedG = r[2] | 0.0f;
      s.predictedG = r[3] | 0.0f;
      s.scaleG = r[4] | -1.0f;
      s.cupG = r[5] | -1.0f;
      s.shotNo = 0;                                // not this power-on: a cup question can't be for it
      s.avgBar = r[6] | 0.0f;
      s.highS = r[7] | 0.0f;
      s.failed = (r[8] | 0) != 0;
    }
  }
  if (s_shotCount) s_fileNo = s_shots[s_shotCount - 1].number;   // the newest file: the next one follows it
  else {                                           // no list yet: carry on after any older files on the card
    char path[24];
    for (uint8_t i = 1; i <= kMaxLogFileNo; i++) {
      snprintf(path, sizeof(path), "/shotlog_%u.csv", i);
      if (storage::exists(path)) s_fileNo = i;
    }
  }
}

// The weight that reached the cup: typed in or answered, else the scale's.
float cupOf(const ShotSummary& s) { return s.cupG >= 0 ? s.cupG : s.scaleG; }

// Only a real shot teaches (2026-12-23): not one that ended in an error, and a scale must have seen
// some coffee in the cup (a backflush by hand leaves next to nothing). A typed or answered weight
// counts as it is; typing 0 leaves a shot out.
bool teaches(const ShotSummary& s) {
  if (s.failed) return false;
  return s.cupG >= 0 ? s.cupG > 0 : s.scaleG >= config::kPredictMinCupG;
}

void finishLog() {
  if (s_shotCount == kMaxShots) {
    for (uint8_t i = 1; i < kMaxShots; i++) s_shots[i - 1] = s_shots[i];
    s_shotCount--;
  }
  ShotSummary& s = s_shots[s_shotCount++];
  s.number = writeLog();
  s.seconds = s_rowCount ? s_rows[s_rowCount - 1].tCs / 100.0f : 0;
  s.pumpedG = s_endPumpedG;
  s.predictedG = s_endPredictedG;
  s.scaleG = s_endScaleG;
  s.cupG = kNoWeight;
  s.shotNo = s_logShotNo;
  s.avgBar = s_logBarCount ? static_cast<float>(s_logBarSum / s_logBarCount) : 0.0f;
  s.highS = s_endHighS;
  s.failed = s_logFailed;
  if (s_pendingCupG >= 0) { s.cupG = s_pendingCupG; s_pendingCupG = kNoWeight; }   // answered before the file was done
  saveShots();
  // weighed by a scale: no question, a report instead (Skorch, 2026-12-21)
  const ScaleSource src = scale::source();
  if (teaches(s) && s.scaleG > 0 && (src == ScaleSource::kBluetooth || src == ScaleSource::kLoadCell)) {
    s_report = true;
    s_reportCupG = s.scaleG;
    s_reportPredictedG = s.predictedG;
    s_reportBy = src == ScaleSource::kBluetooth ? "Bluetooth scale" : "load cell";
  }
  refit();
  Serial.printf("[test shot] %u: pumped %.1f g, scale %.1f g, file %u\n", s_shotCount, static_cast<double>(s.pumpedG),
                static_cast<double>(s.scaleG), s.number);
}

void noteEndScale() {
  if (!scale::available()) return;
  const float w = scale::weightG();
  if (w > s_endScaleG) s_endScaleG = w;
}

// ---------------------------------------------------------------- the fits
// The pump test's results, averaged per power, as a new flow table (the rest of the numbers
// as they are now). Needs at least 4 different powers.
bool flowProposal(predict::Calibration& out) {
  out = predict::calibration();
  uint8_t n = 0;
  float sum[predict::kMaxRows] = {};
  uint8_t count[predict::kMaxRows] = {};
  uint8_t power[predict::kMaxRows] = {};
  for (uint8_t i = 0; i < s_resultCount; i++) {
    const FlowResult& r = s_results[i];
    if (!r.scale || r.pumpMs == 0 || r.grams < 0) continue;
    uint8_t k = 0;
    while (k < n && power[k] != r.power) k++;
    if (k == n) {
      if (n == predict::kMaxRows) continue;
      power[n++] = r.power;
    }
    sum[k] += r.grams / (r.pumpMs / 1000.0f);
    count[k]++;
  }
  if (n < 4) return false;
  // rising power order (a handful of rows: a simple insertion sort)
  for (uint8_t i = 1; i < n; i++)
    for (uint8_t j = i; j > 0 && power[j] < power[j - 1]; j--) {
      const uint8_t p = power[j]; power[j] = power[j - 1]; power[j - 1] = p;
      const float s = sum[j]; sum[j] = sum[j - 1]; sum[j - 1] = s;
      const uint8_t c = count[j]; count[j] = count[j - 1]; count[j - 1] = c;
    }
  out.rowCount = n;
  for (uint8_t i = 0; i < n; i++) {
    out.rows[i].power = power[i];
    const float g = sum[i] / count[i];
    out.rows[i].gPerS = g < 0 ? 0 : roundf(g * 100.0f) / 100.0f;
  }
  return predict::valid(out);
}

struct ShotFit {
  bool    ok = false;
  uint8_t shots = 0;      // the shots learnt from: the newest kPredictLearnFrom that teach
  float   retainG = 0;
  float   highLossGPerS = 0;
  float   rmsNowG = 0;    // how far off the numbers in use are, on these shots
  float   rmsFitG = 0;    // and the fitted ones
};

// pumped - cup = retain + loss x seconds above 7 bar, by least squares over the newest logged
// shots that teach. If the shots all spent about the same time above 7 bar, the loss per
// second cannot be told apart from the fixed amount: the loss in use is kept and only the
// fixed amount is fitted. The same with fewer than 4 shots (learning refits from the first).
ShotFit shotFit() {
  ShotFit f;
  const predict::Calibration& cal = predict::calibration();
  double x[config::kPredictLearnFrom], y[config::kPredictLearnFrom];   // each shot's seconds above 7 bar, and what was held back
  double sx = 0, sy = 0, sxx = 0, sxy = 0, sNow = 0;
  for (uint8_t i = s_shotCount; i > 0 && f.shots < config::kPredictLearnFrom; i--) {
    const ShotSummary& s = s_shots[i - 1];
    if (!teaches(s)) continue;
    const uint8_t k = f.shots++;
    x[k] = s.highS;
    y[k] = s.pumpedG - cupOf(s);
    sx += x[k]; sy += y[k]; sxx += x[k] * x[k]; sxy += x[k] * y[k];
    const double e = y[k] - (cal.retainG + cal.highLossGPerS * x[k]);
    sNow += e * e;
  }
  if (f.shots == 0) return f;
  f.rmsNowG = static_cast<float>(sqrt(sNow / f.shots));
  if (f.shots < config::kPredictFitMinShots) return f;
  const double n = f.shots, spread = sxx - sx * sx / n;
  double b = cal.highLossGPerS;
  if (f.shots >= config::kPredictSlopeMinShots && spread > 4.0 * n) b = (sxy - sx * sy / n) / spread;   // the times differ by more than about 2 s
  if (b < 0) b = 0;
  if (b > 6) b = 6;
  double a = (sy - b * sx) / n;
  if (a < 0) a = 0;
  if (a > 80) a = 80;
  double sFit = 0;
  for (uint8_t k = 0; k < f.shots; k++) {
    const double e = y[k] - (a + b * x[k]);
    sFit += e * e;
  }
  f.retainG = static_cast<float>(round(a * 10.0) / 10.0);
  f.highLossGPerS = static_cast<float>(round(b * 100.0) / 100.0);
  f.rmsFitG = static_cast<float>(sqrt(sFit / n));
  f.ok = true;
  return f;
}

// ---------------------------------------------------------------- /predict.json
// {"flow":[[100,0],[120,2.33],...],"stallBar":15,"retainG":14.6,"highBar":7,"highLossGPerS":2.05}
bool saveCalibration(const predict::Calibration& c) {
  JsonDocument doc;
  JsonArray flow = doc["flow"].to<JsonArray>();
  for (uint8_t i = 0; i < c.rowCount; i++) {
    JsonArray row = flow.add<JsonArray>();
    row.add(c.rows[i].power);
    row.add(c.rows[i].gPerS);
  }
  doc["stallBar"] = c.stallBar;
  doc["retainG"] = c.retainG;
  doc["highBar"] = c.highBar;
  doc["highLossGPerS"] = c.highLossGPerS;
  char text[640];
  const size_t len = serializeJson(doc, text, sizeof(text));
  if (len == 0 || len >= sizeof(text)) return false;
  return storage::writeAtomic(config::kPredictFile, config::kPredictTempPath, config::kPredictBackupPath, text, len);
}

// Reads a saved calibration. False if the text is not one, or its numbers fail predict::valid().
bool parseCalibration(const char* text, size_t len, predict::Calibration& c) {
  JsonDocument doc;
  if (deserializeJson(doc, text, len)) return false;
  c = predict::Calibration();                  // start empty
  JsonArray flow = doc["flow"].as<JsonArray>();
  if (flow.isNull()) return false;
  for (JsonArray row : flow) {
    if (c.rowCount == predict::kMaxRows) return false;
    const int p = row[0] | -1;
    if (p < 0 || p > 255) return false;
    c.rows[c.rowCount].power = static_cast<uint8_t>(p);
    c.rows[c.rowCount].gPerS = row[1] | -1.0f;
    c.rowCount++;
  }
  c.stallBar = doc["stallBar"] | 0.0;
  c.retainG = doc["retainG"] | -1.0f;
  c.highBar = doc["highBar"] | 0.0;
  c.highLossGPerS = doc["highLossGPerS"] | -1.0f;
  return predict::valid(c);
}

bool isUsableCalibrationText(const char* text, size_t len) {
  predict::Calibration c;
  return parseCalibration(text, len, c);
}

// predict.json, or (a save cut off part way, review 2026-12-20) the new copy still in
// predict.tmp, or the old one in predict.bak, as the settings do.
bool loadCalibration() {
  static const char* const kPaths[] = {config::kPredictFile, config::kPredictTempPath, config::kPredictBackupPath};
  char text[640];
  uint8_t used = 0;
  if (!storage::readFirstValid(kPaths, 3, isUsableCalibrationText, text, sizeof(text), &used)) return false;
  predict::Calibration c;
  return parseCalibration(text, strlen(text), c) && predict::setCalibration(c);   // a bad file changes nothing
}

// ---------------------------------------------------------------- learning
// Learning (Skorch, 2026-12-21): each logged shot that teaches refits the numbers at once
// (no button), the pump test's flow table is kept, and the old trim goes back to 0 (the fit holds
// what it had learnt). After 5 such shots the first learning is done: it may be switched off.
void refit() {
  const ShotFit f = shotFit();
  if (f.ok) {
    predict::Calibration c = predict::calibration();
    if (c.retainG != f.retainG || c.highLossGPerS != f.highLossGPerS) {
      c.retainG = f.retainG;
      c.highLossGPerS = f.highLossGPerS;
      if (predict::setCalibration(c) && saveCalibration(c)) {
        Serial.printf("[predict] learnt from %u shots: %.1f g + %.2f g/s\n", f.shots, static_cast<double>(f.retainG), static_cast<double>(f.highLossGPerS));
      } else {
        Serial.println("[predict] could not save /predict.json on the card");
      }
    }
    if (settings::active().predictTrimG != 0) settings::setPredictTrimG(0);
  }
  if (f.shots >= config::kPredictLearnShots && !settings::active().predictLearned) {
    settings::setPredictLearned(true);
    Serial.println("[predict] first learning done: learning may now be switched off");
  }
}

// Back to the built-in numbers, or a new pump test (2026-12-23): the shots so far were counted with
// other numbers, so they are forgotten (their files stay on the card), or the next shot would bring
// the old numbers back. The first learning starts over: with predicted weight on, it does not stop a
// shot until 5 more have a cup weight.
void learnAgain() {
  s_shotCount = 0;
  saveShots();
  if (settings::active().predictLearned) settings::setPredictLearned(false);         // (each of these writes the settings to the card)
  if (settings::active().predictOn && !settings::active().logShots) settings::setLogShots(true);
}

// ---------------------------------------------------------------- the page
WebServer* s_server = nullptr;

using web_reply::readBody;
using web_reply::sendError;
using web_reply::sendJson;
using web_reply::sendOk;

void handleGet() {
  JsonDocument doc;
  doc["firmware"] = config::kFirmwareVersion;
  JsonObject flow = doc["flow"].to<JsonObject>();
  flow["armed"] = s_armed;
  flow["forgotten"] = s_forgotten;                           // "message" says why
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
  log["on"] = settings::active().logShots;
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
    o["highS"] = s.highS;
    o["used"] = teaches(s);                                  // false = not learnt from
  }

  JsonObject live = doc["live"].to<JsonObject>();
  live["brewSwitchOn"] = shot::brewSwitchOn();
  live["pumpPower"] = pump::appliedPower();
  live["pressureBar"] = pressure::bar();
  live["scaleG"] = scale::available() ? scale::weightG() : 0.0f;
  live["pumpedG"] = predict::pumpedG();
  live["predictedG"] = predict::weightG();

  const predict::Calibration& cal = predict::calibration();
  JsonObject model = doc["model"].to<JsonObject>();         // the numbers in use
  model["ready"] = predict::ready();                         // switched on (settings predictOn)
  model["builtIn"] = predict::usingBuiltIn();
  model["stallBar"] = cal.stallBar;
  model["retainG"] = cal.retainG;
  model["highBar"] = cal.highBar;
  model["highLossGPerS"] = cal.highLossGPerS;
  model["trimG"] = settings::active().predictTrimG;
  model["learning"] = settings::active().logShots;          // learning (LOG SHOTS)
  JsonArray table = model["table"].to<JsonArray>();
  for (uint8_t i = 0; i < cal.rowCount; i++) {
    JsonObject o = table.add<JsonObject>();
    o["power"] = cal.rows[i].power;
    o["gPerS"] = cal.rows[i].gPerS;
  }
  predict::Calibration pf;
  JsonObject fp = doc["flowFit"].to<JsonObject>();           // the pump test as a flow table
  const bool flowOk = flowProposal(pf);
  fp["ok"] = flowOk;
  if (flowOk) {
    JsonArray rows = fp["table"].to<JsonArray>();
    for (uint8_t i = 0; i < pf.rowCount; i++) {
      JsonObject o = rows.add<JsonObject>();
      o["power"] = pf.rows[i].power;
      o["gPerS"] = pf.rows[i].gPerS;
    }
  }
  const ShotFit sf = shotFit();
  JsonObject sp = doc["shotFit"].to<JsonObject>();           // the test shots
  sp["ok"] = sf.ok;
  sp["shots"] = sf.shots;
  sp["needShots"] = config::kPredictFitMinShots;
  sp["retainG"] = sf.retainG;
  sp["highLossGPerS"] = sf.highLossGPerS;
  sp["rmsNowG"] = sf.rmsNowG;
  sp["rmsFitG"] = sf.rmsFitG;
  JsonObject learn = doc["learn"].to<JsonObject>();         // the first learning (2026-12-21)
  learn["shots"] = sf.shots;
  learn["need"] = config::kPredictLearnShots;
  learn["done"] = settings::active().predictLearned;
  sendJson(*s_server, 200, doc);
}

void handlePost() {
  JsonDocument doc;
  if (!readBody(*s_server, doc)) return;
  const char* action = doc["action"] | "";

  if (strcmp(action, "arm") == 0) {
    if (shot::brewSwitchOn()) { sendError(*s_server, 409, "Turn the brew switch off first"); return; }
    if (shot::otherTestWaiting(&kRunner)) { sendError(*s_server, 409, "The OPV check is waiting for the brew switch: stop it first"); return; }
    if (settings::active().pidOnly) { sendError(*s_server, 409, config::kTestNotInPidOnly); return; }
    JsonArray list = doc["powers"].as<JsonArray>();
    if (list.isNull()) {                                     // START on the page: the built-in list
      list = doc["powers"].to<JsonArray>();
      for (uint8_t p : config::kFlowTestPowers) list.add(p);
      if (!doc["seconds"].is<int>()) doc["seconds"] = config::kFlowTestDefaultSeconds;
    }
    const int seconds = doc["seconds"] | 0;
    if (list.size() == 0 || list.size() > config::kFlowTestMaxSteps) { sendError(*s_server, 400, "powers: 1 to 16 numbers"); return; }
    if (seconds < 1 || seconds > config::kFlowTestMaxSeconds) { sendError(*s_server, 400, "seconds: 1 to 30"); return; }
    uint8_t powers[config::kFlowTestMaxSteps];     // checked in full first: a refused list changes nothing (MS-09)
    uint8_t n = 0;
    for (JsonVariant v : list) {
      const int p = v | -1;
      if (p < config::kFlowTestMinPower || p > config::kFlowTestMaxPower) { sendError(*s_server, 400, "each power must be 80 to 255"); return; }
      powers[n++] = static_cast<uint8_t>(p);
    }
    memcpy(s_powers, powers, n);
    s_powerCount = n;
    s_seconds = static_cast<uint8_t>(seconds);
    s_next = 0;
    s_zeroed = false;
    s_armed = true;
    s_armedMs = millis();
    s_partWay = s_forgotten = false;
    s_phase = Phase::kIdle;
    snprintf(s_message, sizeof(s_message), "Armed: portafilter out, jug under the group, brew switch on to run all %u powers", s_powerCount);
    char head[96];
    snprintf(head, sizeof(head), "# Discreet %s flow test sweep, %u powers, %u s each\n", config::kFirmwareVersion, s_powerCount, s_seconds);
    saveLine(head);
    saveLine("power,pumpSeconds,grams,gPerS,avgBar,maxBar,weighedBy\n");
  } else if (strcmp(action, "stop") == 0) {
    if (shot::testRunning() && s_phase != Phase::kDone) stopSweep("Stopped. Brew switch off");   // mid-sweep: the pump stops now
    else { s_armed = s_forgotten = false; say("Not armed"); }
  } else if (strcmp(action, "clear") == 0) {
    s_resultCount = 0;
    s_shotCount = 0;
    saveShots();
  } else if (strcmp(action, "cup") == 0) {
    const int i = doc["shot"] | -1;
    const float g = doc["grams"] | -1.0f;
    if (i < 0 || i >= s_shotCount || !(g >= 0 && g < 500)) { sendError(*s_server, 400, "shot or grams not valid"); return; }
    s_shots[i].cupG = g;
    saveShots();
    refit();
  } else if (strcmp(action, "log") == 0) {
    const bool on = doc["on"] | false;
    // the first learning stays on until 5 shots have a cup weight (Skorch, 2026-12-21)
    if (!on && settings::active().predictOn && !settings::active().predictLearned) {
      sendError(*s_server, 409, "Learning stays on until 5 shots have a cup weight"); return;
    }
    if (!settings::setLogShots(on)) { sendError(*s_server, 500, "Could not save the setting on the card"); return; }
  } else if (strcmp(action, "saveFlow") == 0) {
    predict::Calibration c;
    if (!flowProposal(c)) { sendError(*s_server, 409, "Run the pump test first (at least 4 powers)"); return; }
    if (!predict::setCalibration(c) || !saveCalibration(c)) { sendError(*s_server, 500, "Could not save /predict.json on the card"); return; }
    learnAgain();
    Serial.println("[predict] pump test saved as the flow table: learning again");
  } else if (strcmp(action, "builtIn") == 0) {
    storage::remove(config::kPredictFile);
    storage::remove(config::kPredictBackupPath);
    storage::remove(config::kPredictTempPath);
    predict::useBuiltIn();
    settings::setPredictTrimG(0);
    learnAgain();
    Serial.println("[predict] back to the built-in numbers: learning again");
  } else {
    sendError(*s_server, 400, "Unknown action");
    return;
  }
  sendOk(*s_server);
}

}  // namespace

void begin(WebServer& server) {
  s_server = &server;
  if (loadCalibration()) Serial.println("[predict] using /predict.json");
  loadShots();
  server.on("/api/flowtest", HTTP_GET, handleGet);
  server.on("/api/flowtest", HTTP_POST, handlePost);
  shot::addTestRunner(&kRunner);
}

void noteCupG(float grams) {
  if (!(grams > 0)) return;
  if (s_finishing) { if (s_logShotNo == shot::shotNumber()) s_pendingCupG = grams; return; }   // the file is still being finished
  // only the shot that was asked about: the last one, if it was logged (review 2026-12-20)
  if (s_shotCount > 0 && s_shots[s_shotCount - 1].shotNo == shot::shotNumber() && s_shots[s_shotCount - 1].cupG < 0) {
    s_shots[s_shotCount - 1].cupG = grams;
    saveShots();
    refit();
  }
}

void update(uint32_t nowMs) {
  const bool brewOn = shot::brewSwitchOn();
  const ShotState st = shot::state();

  // (signed: START sets its time a moment after this pass began)
  if (s_armed && !brewOn && s_phase == Phase::kIdle &&
      static_cast<int32_t>(nowMs - s_armedMs) >= static_cast<int32_t>(s_partWay ? config::kTestPartWayMs : config::kTestSwitchOnMs)) {
    s_armed = false;
    s_forgotten = true;
    say(config::kTestForgotten);
    buzzer::play({BeepKind::kGoodNews, 2});
  }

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
    if (settings::active().logShots && brewOn && !shot::testRunning() && !shot::flushMode() && st != ShotState::kHold && st != ShotState::kIdle &&
        st != ShotState::kAborted) {              // (a shot cancelled in Maintenance never pumped)
      s_logging = true;
      s_logShotNo = shot::shotNumber();
      s_logFailed = false;
      s_report = false;                            // a new shot: the last report is old
      s_logStartMs = nowMs;
      s_lastRowMs = nowMs - config::kShotLogEveryMs;
      s_rowCount = 0;
      s_endScaleG = kNoWeight;
      s_logBarSum = 0;
      s_logBarCount = 0;
    }
    return;
  }
  if (shot::flushing()) { s_logging = false; return; }   // it has become a flush (shot.h): not a shot to learn from
  if (st == ShotState::kAborted) s_logFailed = true;      // E1, E2 or E8
  if (!brewOn) {
    s_logging = false;
    if (shot::shotSeconds() * 1000u < config::kPredictAskMinPumpMs) return;   // a flush by hand, a mistake: not a shot (2026-12-23)
    s_finishing = true;
    s_offMs = nowMs;
    s_endPumpedG = predict::pumpedG();
    s_endPredictedG = scale::predictedWeightG();   // with the scale's last weight, after a hand-over
    s_endHighS = predict::highSeconds();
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

uint8_t learnShots() {
  uint8_t n = 0;
  for (uint8_t i = 0; i < s_shotCount; i++) if (teaches(s_shots[i])) n++;
  if (s_finishing && s_pendingCupG > 0) n++;       // answered before its file was finished
  return n;
}
bool        reportPending()    { return s_report; }
float       reportCupG()       { return s_reportCupG; }
float       reportPredictedG() { return s_reportPredictedG; }
const char* reportBy()         { return s_reportBy; }
void        clearReport()      { s_report = false; }
}  // namespace flow_lab
