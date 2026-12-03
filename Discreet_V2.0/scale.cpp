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

// load cell hold
uint32_t s_holdStartMs = 0;
bool     s_tareSent = false;
uint32_t s_tareSample = 0;
uint32_t s_holdSeenSample = 0;
uint32_t s_stableSinceMs = 0;

// load cell checks after the pump starts
uint32_t s_checkSample = 0;
uint8_t  s_implausibleRun = 0;
float    s_peakG = 0;              // the highest weight seen in 3 readings in a row
float    s_prevW1 = 0, s_prevW2 = 0;

// weight cut-off counting
uint32_t s_cutSample = 0;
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

// The scale failed a check: ignore it for the rest of the shot.
void ignore(HeadsUpCode why) {
  s_trust = ScaleTrust::kIgnored;
  if (why != HeadsUpCode::kNone) faults::headsUp(why);
}

void endHold(uint32_t nowMs, bool success, HeadsUpCode why) {
  s_holding = false;
  s_pumpStartMs = nowMs;
  s_checkSample = load_cell::sampleCount();
  s_cutSample = s_checkSample;
  s_implausibleRun = 0;
  s_overRun = 0;
  s_peakG = 0;
  s_prevW1 = s_prevW2 = 0;
  s_stableSinceMs = 0;
  if (success) {
    s_trust = ScaleTrust::kChecking;
    Serial.println("[scale] load cell zero confirmed, pump released");
  } else {
    ignore(why);
    Serial.printf("[scale] load cell hold failed (%s), starting without the scale\n", faults::name(why));
  }
}

// ---- load cell: the hold before the pump starts ----
void updateHold(uint32_t nowMs) {
  const uint32_t elapsed = nowMs - s_holdStartMs;

  if (!load_cell::valid()) {
    endHold(nowMs, false, HeadsUpCode::kLoadCellNotResponding);
    return;
  }
  if (!s_tareSent && elapsed >= config::kHoldSettleMs) {
    load_cell::requestTare();
    s_tareSent = true;
    s_tareSample = load_cell::sampleCount();
    s_holdSeenSample = s_tareSample;
    s_stableSinceMs = 0;
  }
  if (s_tareSent && load_cell::sampleCount() != s_holdSeenSample) {
    s_holdSeenSample = load_cell::sampleCount();
    // The first reading after the request is the one that applies the tare. Judge the ones after it.
    if (s_holdSeenSample != s_tareSample + 1) {
      if (fabsf(load_cell::weightG()) <= config::kHoldToleranceG) {
        if (s_stableSinceMs == 0) s_stableSinceMs = nowMs ? nowMs : 1;
      } else {
        s_stableSinceMs = 0;
      }
    }
  }
  if (s_stableSinceMs != 0 && nowMs - s_stableSinceMs >= config::kHoldStableMs) {
    endHold(nowMs, true, HeadsUpCode::kNone);
    return;
  }
  if (elapsed >= config::kHoldTimeoutMs) endHold(nowMs, false, HeadsUpCode::kScaleFailedZeroCheck);
}

// ---- load cell: checks once the pump is running ----
void updateLoadCellChecks(uint32_t nowMs) {
  if (s_trust == ScaleTrust::kIgnored) return;
  if (!load_cell::valid()) {
    ignore(HeadsUpCode::kLoadCellNotResponding);
    return;
  }
  const uint32_t age = nowMs - s_pumpStartMs;
  if (s_trust == ScaleTrust::kChecking && age >= config::kZeroWindowMs) s_trust = ScaleTrust::kTrusted;

  const uint32_t count = load_cell::sampleCount();
  if (count == s_checkSample) return;
  s_checkSample = count;
  const float w = load_cell::weightG();
  const float confirmed = fminf(w, fminf(s_prevW1, s_prevW2));   // a reading counts toward the peak only once it has been seen 3 times running
  s_prevW2 = s_prevW1;
  s_prevW1 = w;

  if (age < config::kZeroWindowMs) {                       // zero window
    if (fabsf(w) > config::kZeroWindowToleranceG) ignore(HeadsUpCode::kScaleFailedZeroCheck);
    return;
  }

  // Is this reading believable?
  const float ceiling = config::kPlausibleBaseG + config::kMaxFlowGPerS * (static_cast<float>(age) / 1000.0f);
  const bool tooHigh = w > ceiling;
  const bool tooFarBelowPeak = (s_peakG - w) > config::kMaxDropBelowPeakG;
  if (tooHigh || tooFarBelowPeak) {
    if (s_implausibleRun < 255) s_implausibleRun++;
    if (s_implausibleRun >= config::kImplausibleSamples) ignore(HeadsUpCode::kScaleNotBelievable);
  } else {
    s_implausibleRun = 0;
    if (confirmed > s_peakG) s_peakG = confirmed;
  }
}

// ---- Bluetooth scale: the prototype's zero check ----
void updateBluetoothChecks(uint32_t nowMs) {
  if (s_trust == ScaleTrust::kIgnored) return;
  if (!ble_scale::connected()) {
    s_trust = ScaleTrust::kIgnored;                         // the loss was already announced as heads-up H1
    return;
  }
  if (s_trust != ScaleTrust::kChecking) return;
  const uint32_t elapsed = nowMs - s_shotStartMs;
  if (elapsed < config::kBleZeroSettleMs) return;
  if (fabsf(ble_scale::weightG()) > config::kBleZeroToleranceG) {
    Serial.printf("[scale] Bluetooth zero check failed: %.1f g at %lu ms\n", ble_scale::weightG(), static_cast<unsigned long>(elapsed));
    ignore(HeadsUpCode::kScaleFailedZeroCheck);
  } else if (elapsed >= config::kBleZeroSettleMs + config::kBleZeroCheckMs) {
    s_trust = ScaleTrust::kTrusted;
    Serial.println("[scale] Bluetooth zero check passed");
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

  updateCalibration(nowMs);

  if (!s_shotActive) return;
  if (s_source == ScaleSource::kLoadCell) {
    if (s_holding) updateHold(nowMs);
    else updateLoadCellChecks(nowMs);
  } else if (s_source == ScaleSource::kBluetooth) {
    updateBluetoothChecks(nowMs);
  }
}

// ---------------------------------------------------------------------------
void startShot(uint32_t nowMs) {
  if (s_calState == CalibrationState::kRunning) failCalibration("A shot started");

  s_shotActive = true;
  s_shotStartMs = nowMs;
  s_pumpStartMs = nowMs;
  s_holding = false;
  s_source = sourceNow();

  ble_scale::requestTare();                                  // as in the prototype, both scales are zeroed
  s_checkSample = s_cutSample = load_cell::sampleCount();
  s_implausibleRun = s_overRun = 0;
  s_peakG = 0;
  s_prevW1 = s_prevW2 = 0;
  s_stableSinceMs = 0;                                       // nothing left over from the last shot
  s_tareSample = s_holdSeenSample = 0;
  s_tareSent = false;

  switch (s_source) {
    case ScaleSource::kLoadCell:
      s_holding = true;                                      // the pump waits for the scale
      s_holdStartMs = nowMs;
      s_tareSent = false;
      s_trust = ScaleTrust::kChecking;
      break;
    case ScaleSource::kBluetooth:
      load_cell::requestTare();
      s_trust = ScaleTrust::kChecking;
      break;
    case ScaleSource::kNone:
      load_cell::requestTare();
      s_trust = ScaleTrust::kIgnored;                        // nothing to trust, no weight cut-off
      break;
  }
}

void endShot() {
  s_shotActive = false;
  s_holding = false;
}

ScaleSource source() { return s_source; }

ScaleSource sourceNow() {
  return ble_scale::connected() ? ScaleSource::kBluetooth
                                : (load_cell::valid() ? ScaleSource::kLoadCell : ScaleSource::kNone);
}
ScaleTrust  trust()  { return s_trust; }
bool        holding() { return s_holding; }

bool cutOffReached(uint32_t nowMs, double targetG, double offsetG) {
  if (!s_shotActive || s_trust != ScaleTrust::kTrusted) return false;

  if (s_source == ScaleSource::kBluetooth) {
    return (nowMs - s_shotStartMs) > config::kBleCutoffMinMs &&
           static_cast<double>(ble_scale::weightG()) >= targetG - offsetG;
  }
  if (s_source == ScaleSource::kLoadCell) {
    const uint32_t count = load_cell::sampleCount();
    if (nowMs - s_pumpStartMs < config::kLockoutMs) {        // hard lock: too early to stop for weight
      s_cutSample = count;
      s_overRun = 0;
      return false;
    }
    if (count != s_cutSample) {
      s_cutSample = count;
      if (static_cast<double>(load_cell::weightG()) >= targetG - offsetG) {
        if (s_overRun < 255) s_overRun++;
      } else {
        s_overRun = 0;
      }
    }
    return s_overRun >= config::kCutoffSamples;
  }
  return false;
}

// ---------------------------------------------------------------------------
bool  available() { return ble_scale::connected() || load_cell::valid(); }

float weightG() {
  if (ble_scale::connected()) return ble_scale::weightG();
  if (load_cell::valid()) return load_cell::weightG();
  return 0.0f;
}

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
