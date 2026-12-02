// ============================================================================
//  faults.cpp  -  see faults.h
// ============================================================================
#include "faults.h"

#include <Arduino.h>

#include "buzzer.h"
#include "config.h"

namespace faults {

namespace {

uint16_t s_active = 0;          // bit N = error number N is active
uint32_t s_nextRepeatMs = 0;

uint16_t bitFor(FaultCode code) { return static_cast<uint16_t>(1u << static_cast<uint8_t>(code)); }

// Errors that sound once and are not repeated.
bool soundsOnce(FaultCode code) {
  return code == FaultCode::kNoWifi || code == FaultCode::kNoSdCard || code == FaultCode::kUpdateFailed;
}

}  // namespace

bool isLatched(FaultCode code) {
  return code == FaultCode::kOverTemperature || code == FaultCode::kHeaterNotHeating;
}

void begin() {
  s_active = 0;
  s_nextRepeatMs = 0;
}

void raise(FaultCode code) {
  if (code == FaultCode::kNone) return;
  if (s_active & bitFor(code)) return;                 // already active
  s_active |= bitFor(code);
  Serial.printf("[fault] E%u raised: %s\n", static_cast<unsigned>(code), name(code));
  buzzer::play(beepFor(code));
  s_nextRepeatMs = millis() + config::kErrorRepeatMs;
}

void clear(FaultCode code) {
  if (code == FaultCode::kNone || !(s_active & bitFor(code))) return;
  if (isLatched(code)) return;                         // only a power cycle clears these
  s_active &= static_cast<uint16_t>(~bitFor(code));
  Serial.printf("[fault] E%u cleared: %s\n", static_cast<unsigned>(code), name(code));
}

bool isActive(FaultCode code) { return code != FaultCode::kNone && (s_active & bitFor(code)) != 0; }

FaultCode current() {
  for (uint8_t n = 1; n <= 9; n++) {
    if (s_active & (1u << n)) return static_cast<FaultCode>(n);
  }
  return FaultCode::kNone;
}

uint16_t activeMask() { return s_active; }

void update(uint32_t nowMs) {
  if (s_active == 0) return;
  if (static_cast<int32_t>(nowMs - s_nextRepeatMs) < 0) return;
  s_nextRepeatMs = nowMs + config::kErrorRepeatMs;
  for (uint8_t n = 1; n <= 9; n++) {
    FaultCode code = static_cast<FaultCode>(n);
    if ((s_active & bitFor(code)) && !soundsOnce(code)) buzzer::play(beepFor(code));
  }
}

void headsUp(HeadsUpCode code) {
  if (code == HeadsUpCode::kNone) return;
  Serial.printf("[heads-up] H%u: %s\n", static_cast<unsigned>(code), name(code));
  buzzer::play(beepFor(code));
}

void goodNews(GoodNews code) {
  if (code == GoodNews::kNone) return;
  buzzer::play(beepFor(code));
}

const char* name(FaultCode code) {
  switch (code) {
    case FaultCode::kNone:              return "none";
    case FaultCode::kNoPressure:        return "No pressure";
    case FaultCode::kPressureSensor:    return "Pressure sensor fault";
    case FaultCode::kNoTemperature:     return "No temperature reading";
    case FaultCode::kNoWifi:            return "No Wi-Fi";
    case FaultCode::kNoSdCard:          return "No SD card";
    case FaultCode::kOverTemperature:   return "Over-temperature";
    case FaultCode::kHeaterNotHeating:  return "Heater not heating";
    case FaultCode::kMaxShotTime:       return "Maximum shot time";
    case FaultCode::kUpdateFailed:      return "Update failed";
  }
  return "unknown";
}

const char* name(HeadsUpCode code) {
  switch (code) {
    case HeadsUpCode::kNone:                  return "none";
    case HeadsUpCode::kBluetoothScaleLost:    return "Bluetooth scale lost";
    case HeadsUpCode::kScaleFailedZeroCheck:  return "Scale failed the zero check";
    case HeadsUpCode::kScaleNotBelievable:    return "Scale reading not believable";
    case HeadsUpCode::kLoadCellNotResponding: return "Load cell not responding";
    case HeadsUpCode::kSettingsBackupUsed:    return "Settings file damaged, backup used";
    case HeadsUpCode::kSettingsReset:         return "Settings reset to defaults";
  }
  return "unknown";
}

}  // namespace faults
