// ============================================================================
//  scale.cpp  -  see scale.h for the rules.
// ============================================================================
#include "scale.h"

#include <Arduino.h>
#include <math.h>

#include "ble_scale.h"
#include "config.h"
#include "faults.h"
#include "load_cell.h"
#include "predict.h"
#include "settings.h"

namespace scale {

namespace {

// ---- the shot ----
bool        s_shotActive = false;
ScaleSource s_source = ScaleSource::kNone;
ScaleTrust  s_trust = ScaleTrust::kIgnored;
uint32_t    s_shotStartMs = 0;     // when the brew switch went on
uint32_t    s_pumpStartMs = 0;     // when the pump was allowed to start
bool        s_holding = false;
bool        s_loadCellSeen = false; // the load cell has answered since start-up, so it is fitted

// readings from the chosen scale (the load cell counts its own; the Bluetooth
// scale is read every kBleReadingMs)
uint32_t s_readingMark = 0;
uint32_t s_readingNo = 0;          // counts readings once the pump runs
float    s_latestW = 0;
float    s_predictBaseG = 0;         // predicted weight: added to the prediction (the last good scale reading when a scale failed mid-shot)

// the hold before the pump starts
uint32_t s_tryStartMs = 0;
bool     s_tareSent = false;
uint32_t s_tareAtMs = 0;
uint8_t  s_skipReadings = 0;
uint32_t s_stableSinceMs = 0;
uint8_t  s_holdTries = 0;
bool     s_holdFailed = false;     // error E10: waiting for Continue or the brew switch
float    s_lastHoldW = 0;
char     s_checkNote[64] = "";     // what the last zero check did (shown in /api/status)

// checks after the pump starts
uint8_t  s_implausibleRun = 0;
float    s_peakG = 0;              // the highest weight seen in 3 readings in a row
float    s_prevW1 = 0, s_prevW2 = 0;
// The cup being moved (config.h kDisturb...): the weight jumping about pauses the checks
bool     s_haveLast = false;       // a reading since the pump started, to compare the next one with
float    s_lastW = 0;
uint32_t s_lastReadMs = 0;
bool     s_disturbed = false;      // jumping now, or less than kDisturbSettleMs since it last jumped
uint32_t s_disturbStartMs = 0;     // when this spell of jumping began
uint32_t s_lastJumpMs = 0;
bool     s_paused = false;         // disturbed, and not for longer than kDisturbMaxMs: judge nothing

// weight cut-off counting
uint32_t s_cutSeen = 0;
uint8_t  s_overRun = 0;

// calibration
CalibrationState s_calState = CalibrationState::kIdle;
const char*      s_calMessage = "";
double           s_calKnownG = 0;
uint8_t          s_calSamples = 0;
double           s_calSum = 0;
float            s_calMin = 0, s_calMax = 0;
uint32_t         s_calLastCount = 0;
uint32_t         s_calStartMs = 0;
float            s_calFactor = 0;

bool usingLoadCell() { return s_source == ScaleSource::kLoadCell; }
bool usingPredict()  { return s_source == ScaleSource::kPredict; }
bool answering()     { return usingLoadCell() ? load_cell::valid() : ble_scale::connected(); }

void markReadings(uint32_t nowMs) { s_readingMark = usingLoadCell() ? load_cell::sampleCount() : nowMs; }

float predictedNowG() {
  const float w = predict::rawWeightG() + s_predictBaseG;   // held at 0 only once, here (review 2026-12-20)
  return w > 0 ? w : 0.0f;
}

// True (with the weight) when the chosen scale has a new reading.
bool newReading(uint32_t nowMs, float* w) {
  if (usingLoadCell()) {
    const uint32_t c = load_cell::sampleCount();
    if (c == s_readingMark) return false;
    s_readingMark = c;
    *w = load_cell::weightG();
    return true;
  }
  if (usingPredict()) {
    if (nowMs - s_readingMark < config::kPredictReadingMs) return false;
    s_readingMark = nowMs;
    *w = predictedNowG();
    return true;
  }
  if (nowMs - s_readingMark < config::kBleReadingMs) return false;
  s_readingMark = nowMs;
  *w = ble_scale::weightG();
  return true;
}

// The scale did something odd once the pump was running. With predicted weight set up
// (predict.h) the shot carries on with it, starting from the last weight the scale was
// sure of (2026-12-11); otherwise no weight stop for the rest of the shot. The shot
// itself carries on either way.
void ignore(HeadsUpCode why, uint32_t nowMs) {
  if (why != HeadsUpCode::kNone) faults::headsUp(why);
  if (!predict::ready()) {
    s_trust = ScaleTrust::kIgnored;
    return;
  }
  s_source = ScaleSource::kPredict;
  s_trust = ScaleTrust::kTrusted;
  s_predictBaseG = s_peakG - predict::rawWeightG();
  s_readingMark = nowMs;
  s_overRun = 0;
  s_paused = false;                         // predicted weight does not jump: nothing to pause
  Serial.printf("[scale] switched to predicted weight from %.1f g\n", static_cast<double>(s_peakG));
}

void startPump(uint32_t nowMs, bool trusted) {
  s_holding = false;
  s_pumpStartMs = nowMs;
  markReadings(nowMs);
  s_readingNo = s_cutSeen = 0;
  s_implausibleRun = 0;
  s_overRun = 0;
  s_peakG = 0;
  s_prevW1 = s_prevW2 = 0;
  s_haveLast = s_disturbed = s_paused = false;
  s_stableSinceMs = 0;
  s_trust = trusted ? ScaleTrust::kTrusted : ScaleTrust::kIgnored;
}

// Error E10: the pump keeps waiting until Continue or the brew switch goes off.
void failHold(const char* why) {
  s_holdFailed = true;
  snprintf(s_checkNote, sizeof(s_checkNote), "scale problem: %s (%.1f g)", why, static_cast<double>(s_lastHoldW));
  Serial.printf("[scale] %s, pump waiting\n", s_checkNote);
  faults::raise(FaultCode::kScaleProblem);
}

// ---- the hold before the pump starts: zero, then steady at zero for 0.5 s and
// still there 0.5 s later. Two tries, then error E10.
void updateHold(uint32_t nowMs) {
  if (s_holdFailed) return;
  if (!answering()) {
    failHold(usingLoadCell() ? "load cell not answering" : "Bluetooth scale not connected");
    return;
  }
  const uint32_t elapsed = nowMs - s_tryStartMs;
  if (!s_tareSent && elapsed >= config::kHoldSettleMs) {
    if (usingLoadCell()) load_cell::requestTare(); else ble_scale::requestTare();
    s_tareSent = true;
    s_tareAtMs = nowMs;
    s_skipReadings = usingLoadCell() ? 1 : 0;   // the load cell's next reading is the one that applies the tare
    s_stableSinceMs = 0;
    markReadings(nowMs);
  }
  float w;
  if (s_tareSent && newReading(nowMs, &w)) {
    if (s_skipReadings) {
      s_skipReadings--;
    } else if (!usingLoadCell() && nowMs - s_tareAtMs < config::kBleTareSettleMs) {
      // the Bluetooth scale is still zeroing
    } else {
      s_lastHoldW = w;
      if (fabsf(w) <= config::kHoldToleranceG) {
        if (s_stableSinceMs == 0) s_stableSinceMs = nowMs ? nowMs : 1;
      } else {
        s_stableSinceMs = 0;
      }
    }
  }
  if (s_stableSinceMs != 0 && nowMs - s_stableSinceMs >= config::kHoldStableMs + config::kHoldRecheckMs) {
    snprintf(s_checkNote, sizeof(s_checkNote), "zero confirmed after %lu ms (try %u)",
             static_cast<unsigned long>(nowMs - s_shotStartMs), static_cast<unsigned>(s_holdTries + 1));
    Serial.printf("[scale] %s, pump released\n", s_checkNote);
    startPump(nowMs, true);
    return;
  }
  if (elapsed >= (usingLoadCell() ? config::kHoldTryMs : config::kBleHoldTryMs)) {
    if (++s_holdTries >= config::kHoldTries) {
      failHold("would not settle at zero");
      return;
    }
    Serial.printf("[scale] not steady at zero (%.1f g), zeroing again\n", static_cast<double>(s_lastHoldW));
    s_tryStartMs = nowMs - config::kHoldSettleMs;  // zero again straight away
    s_tareSent = false;
    s_stableSinceMs = 0;
  }
}

// ---- once the pump is running: only the "not believable" checks ----
void updateRunning(uint32_t nowMs) {
  if (s_trust == ScaleTrust::kIgnored) return;
  if (usingPredict()) {                     // nothing to check: just the latest prediction for the cut-off
    float w;
    if (newReading(nowMs, &w)) { s_readingNo++; s_latestW = w; }
    return;
  }
  if (!answering()) {
    // a lost Bluetooth scale was already announced (H1)
    ignore(usingLoadCell() ? HeadsUpCode::kLoadCellNotResponding : HeadsUpCode::kNone, nowMs);
    return;
  }
  float w;
  if (!newReading(nowMs, &w)) return;
  s_readingNo++;
  s_latestW = w;
  const uint32_t age = nowMs - s_pumpStartMs;
  const float confirmed = fminf(w, fminf(s_prevW1, s_prevW2));   // a reading counts toward the peak only once it has been seen 3 times running
  s_prevW2 = s_prevW1;
  s_prevW1 = w;

  // The cup being moved: a jump bigger than coffee could make since the last reading pauses
  // the checks until the weight has been still for kDisturbSettleMs (but not for ever).
  if (s_haveLast) {
    const float allowedG = config::kMaxFlowGPerS * (static_cast<float>(nowMs - s_lastReadMs) / 1000.0f) + config::kDisturbMarginG;
    if (fabsf(w - s_lastW) > allowedG) {
      if (!s_disturbed) {
        s_disturbStartMs = nowMs;
        Serial.printf("[scale] weight jumped %.1f g to %.1f g: checks paused while it settles\n",
                      static_cast<double>(w - s_lastW), static_cast<double>(w));
      }
      s_disturbed = true;
      s_lastJumpMs = nowMs;
    } else if (s_disturbed && nowMs - s_lastJumpMs >= config::kDisturbSettleMs) {
      s_disturbed = false;
    }
  }
  s_haveLast = true;
  s_lastW = w;
  s_lastReadMs = nowMs;
  s_paused = s_disturbed && nowMs - s_disturbStartMs < config::kDisturbMaxMs;
  if (s_paused) {
    s_implausibleRun = 0;
    return;
  }

  const float ceiling = config::kPlausibleBaseG + config::kMaxFlowGPerS * (static_cast<float>(age) / 1000.0f);
  const bool tooHigh = w > ceiling;                              // climbing faster than coffee can
  const bool tooFarBelowPeak = (s_peakG - w) > config::kMaxDropBelowPeakG;   // cup lifted or knocked
  if (tooHigh || tooFarBelowPeak) {
    if (s_implausibleRun < 255) s_implausibleRun++;
    if (s_implausibleRun >= config::kImplausibleSamples) {
      snprintf(s_checkNote, sizeof(s_checkNote), "weight stop off: %.1f g %s, %lu ms after pump start",
               static_cast<double>(w), tooHigh ? "too fast" : "dropped", static_cast<unsigned long>(age));
      Serial.printf("[scale] %s\n", s_checkNote);
      ignore(HeadsUpCode::kScaleNotBelievable, nowMs);
    }
  } else {
    s_implausibleRun = 0;
    if (confirmed > s_peakG) s_peakG = confirmed;
  }
}

// ---- calibration ----
void failCalibration(const char* message) {
  s_calState = CalibrationState::kFailed;
  s_calMessage = message;
}

void updateCalibration(uint32_t nowMs) {
  if (s_calState != CalibrationState::kRunning) return;
  if (!load_cell::valid()) { failCalibration("Load cell stopped responding"); return; }
  // signed: the start time comes from the web request, which runs after this pass took nowMs,
  // so it can be a few ms "in the future" (unsigned, that wrapped round and timed out at once)
  if (static_cast<int32_t>(nowMs - s_calStartMs) > static_cast<int32_t>(config::kCalibrationTimeoutMs)) { failCalibration("Timed out waiting for readings"); return; }

  const uint32_t count = load_cell::sampleCount();
  if (count == s_calLastCount) return;
  s_calLastCount = count;
  const float w = load_cell::weightG();
  if (s_calSamples == 0) { s_calMin = w; s_calMax = w; }
  if (w < s_calMin) s_calMin = w;
  if (w > s_calMax) s_calMax = w;
  s_calSum += w;
  s_calSamples++;
  if (s_calSamples < config::kCalibrationSamples) return;

  const double mean = s_calSum / s_calSamples;
  if (s_calMax - s_calMin > config::kCalibrationMaxSpreadG) { failCalibration("Reading is not steady. Keep the weight still"); return; }
  if (fabs(mean) < config::kCalibrationMinWeightG) { failCalibration("No weight detected on the scale"); return; }

  // weight = counts / factor, so the weight read with the old factor scales with the factor
  const float oldFactor = settings::active().loadCellFactor;
  const float newFactor = static_cast<float>(oldFactor * (mean / s_calKnownG));
  if (!settings::setLoadCellFactor(newFactor)) { failCalibration("The new factor was not accepted or could not be saved"); return; }
  s_calFactor = newFactor;
  s_calState = CalibrationState::kDone;
  s_calMessage = "Calibrated and saved";
  Serial.printf("[scale] calibrated: factor %.4f -> %.4f\n", oldFactor, newFactor);
}

}  // namespace

// ---------------------------------------------------------------------------
void begin() {
  load_cell::begin();
  ble_scale::begin();
}

void update(uint32_t nowMs) {
  switch (ble_scale::takeEvent()) {
    case ble_scale::Event::kConnected: faults::goodNews(GoodNews::kBluetoothScaleConnected); break;
    case ble_scale::Event::kLost:      faults::headsUp(HeadsUpCode::kBluetoothScaleLost); break;
    case ble_scale::Event::kNone:      break;
  }
  if (!s_loadCellSeen && load_cell::valid()) {
    s_loadCellSeen = true;
    Serial.println("[scale] load cell found");
  }

  updateCalibration(nowMs);

  if (!s_shotActive || s_source == ScaleSource::kNone) return;
  if (s_holding) updateHold(nowMs);
  else updateRunning(nowMs);
}

// ---------------------------------------------------------------------------
void startShot(uint32_t nowMs) {
  if (s_calState == CalibrationState::kRunning) failCalibration("A shot started");

  s_shotActive = true;
  s_shotStartMs = nowMs;
  s_pumpStartMs = nowMs;
  s_source = sourceNow();
  s_holdTries = 0;
  s_holdFailed = false;
  s_tareSent = false;
  s_stableSinceMs = 0;
  s_lastHoldW = 0;
  s_checkNote[0] = 0;
  s_predictBaseG = 0;
  predict::setTrimG(settings::active().predictTrimG);       // the user's tuning, as it is now

  if (s_source == ScaleSource::kNone) {                      // no scale fitted (or weighing off): no hold, no weight stop
    s_holding = false;
    s_trust = ScaleTrust::kIgnored;
    snprintf(s_checkNote, sizeof(s_checkNote), settings::active().weightOn ? "no scale fitted" : "weighing switched off");
    return;
  }
  if (s_source == ScaleSource::kPredict) {                   // no scale, predicted weight: nothing to zero, no hold
    snprintf(s_checkNote, sizeof(s_checkNote), "predicted weight (no scale)");
    startPump(nowMs, true);
    return;
  }
  s_holding = true;                                          // the pump waits for the scale
  s_tryStartMs = nowMs;
  s_trust = ScaleTrust::kChecking;
}

void endShot() {
  s_shotActive = false;
  s_holding = false;
  if (s_holdFailed) faults::clear(FaultCode::kScaleProblem);  // brew switch off closes E10
  s_holdFailed = false;
}

bool continueWithoutScale(uint32_t nowMs) {
  if (!s_shotActive || !s_holding || !s_holdFailed) return false;
  s_holdFailed = false;
  faults::clear(FaultCode::kScaleProblem);
  if (predict::ready()) {                    // carry on with predicted weight (2026-12-11)
    s_source = ScaleSource::kPredict;
    s_predictBaseG = 0;
    snprintf(s_checkNote, sizeof(s_checkNote), "continued with predicted weight");
    Serial.println("[scale] continued with predicted weight");
    startPump(nowMs, true);
    return true;
  }
  snprintf(s_checkNote, sizeof(s_checkNote), "continued without the scale");
  Serial.println("[scale] continued without the scale: no weight stop for this shot");
  startPump(nowMs, false);
  return true;
}

bool waitingForContinue() { return s_shotActive && s_holding && s_holdFailed; }

ScaleSource source() { return s_source; }

// Nothing if weighing is switched off (the weight tile's switch). Otherwise Bluetooth if
// connected; otherwise the load cell if it has answered since start-up (so a load cell
// that stops answering is reported, not silently skipped); otherwise predicted weight
// once it is set up (predict.h); otherwise none (no scale fitted).
ScaleSource sourceNow() {
  if (!settings::active().weightOn) return ScaleSource::kNone;
  if (ble_scale::connected()) return ScaleSource::kBluetooth;
  if (s_loadCellSeen || load_cell::valid()) return ScaleSource::kLoadCell;
  if (predict::ready()) return ScaleSource::kPredict;
  return ScaleSource::kNone;
}
void forgetLoadCell() { s_loadCellSeen = false; }
bool anyScaleAnswering() { return ble_scale::connected() || s_loadCellSeen || load_cell::valid(); }
ScaleTrust  trust()  { return s_trust; }
bool        holding() { return s_holding; }
const char* checkNote() { return s_checkNote; }

bool cutOffReached(uint32_t nowMs, double targetG, double offsetG) {
  if (!s_shotActive || s_holding || s_trust != ScaleTrust::kTrusted) return false;
  if (nowMs - s_pumpStartMs < config::kLockoutMs) {          // hard lock: too early to stop for weight
    s_cutSeen = s_readingNo;
    s_overRun = 0;
    return false;
  }
  if (s_paused) {                                             // the cup is being moved: count again once it settles
    s_cutSeen = s_readingNo;
    s_overRun = 0;
    return false;
  }
  if (s_readingNo != s_cutSeen) {
    s_cutSeen = s_readingNo;
    if (static_cast<double>(s_latestW) >= targetG - offsetG) {
      if (s_overRun < 255) s_overRun++;
    } else {
      s_overRun = 0;
    }
  }
  return s_overRun >= config::kCutoffSamples;
}


// ---------------------------------------------------------------------------
bool  available() { return ble_scale::connected() || load_cell::valid(); }

float weightG() {
  if (ble_scale::connected()) return ble_scale::weightG();
  if (load_cell::valid()) return load_cell::weightG();
  return 0.0f;
}

float predictedWeightG() { return predictedNowG(); }

float shotWeightG() { return usingPredict() ? predictedNowG() : weightG(); }

void tare() {
  ble_scale::requestTare();
  load_cell::requestTare();
}

// ---------------------------------------------------------------------------
bool startCalibration(double knownWeightG) {
  if (s_shotActive) { s_calMessage = "Not while a shot is running"; return false; }
  if (s_calState == CalibrationState::kRunning) { s_calMessage = "Already calibrating"; return false; }
  if (!load_cell::valid()) { s_calMessage = "Load cell is not responding"; return false; }
  if (!(knownWeightG >= config::kCalibrationMinWeightG && knownWeightG <= config::kCalibrationMaxWeightG)) {
    s_calMessage = "Known weight must be between 5 g and 1000 g";
    return false;
  }
  s_calState = CalibrationState::kRunning;
  s_calMessage = "Calibrating";
  s_calKnownG = knownWeightG;
  s_calSamples = 0;
  s_calSum = 0;
  s_calLastCount = load_cell::sampleCount();
  s_calStartMs = millis();
  return true;
}

CalibrationState calibrationState()   { return s_calState; }
const char*      calibrationMessage() { return s_calMessage; }
float            calibrationFactor()  { return s_calFactor; }

}  // namespace scale
