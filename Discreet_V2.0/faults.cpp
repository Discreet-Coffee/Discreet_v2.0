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
uint32_t s_raisedAtMs[kHighestFaultCode + 1] = {}; // when each active error was raised (index = error number)
uint32_t s_raisedId[kHighestFaultCode + 1] = {};   // the history id of the event that raised each active error

// Alert history for /api/alerts: a ring of the last kAlertHistoryLength events.
portMUX_TYPE s_historyLock = portMUX_INITIALIZER_UNLOCKED;
AlertEvent   s_history[config::kAlertHistoryLength];
uint32_t     s_lastId = 0;      // also the total number of events since power-on

// Adds an event and returns its id.
uint32_t record(BeepKind kind, uint8_t number) {
  const uint32_t now = millis();
  portENTER_CRITICAL(&s_historyLock);
  const uint32_t id = ++s_lastId;
  s_history[(id - 1) % config::kAlertHistoryLength] = {id, now, kind, number};
  portEXIT_CRITICAL(&s_historyLock);
  return id;
}

uint16_t bitFor(FaultCode code) { return static_cast<uint16_t>(1u << static_cast<uint8_t>(code)); }

}  // namespace

bool isLatched(FaultCode code) {
  return code == FaultCode::kOverTemperature || code == FaultCode::kHeaterNotHeating;
}

void begin() {
  s_active = 0;
  portENTER_CRITICAL(&s_historyLock);
  s_lastId = 0;
  portEXIT_CRITICAL(&s_historyLock);
}

void raise(FaultCode code) {
  if (code == FaultCode::kNone) return;
  if (s_active & bitFor(code)) return;                 // already active
  s_active |= bitFor(code);
  s_raisedAtMs[static_cast<uint8_t>(code)] = millis();
  Serial.printf("[fault] E%u raised: %s\n", static_cast<unsigned>(code), name(code));
  buzzer::play(beepFor(code));
  s_raisedId[static_cast<uint8_t>(code)] = record(BeepKind::kError, static_cast<uint8_t>(code));
}

void clear(FaultCode code) {
  if (code == FaultCode::kNone || !(s_active & bitFor(code))) return;
  if (isLatched(code)) return;                         // only a power cycle clears these
  s_active &= static_cast<uint16_t>(~bitFor(code));
  Serial.printf("[fault] E%u cleared: %s\n", static_cast<unsigned>(code), name(code));
}

bool isActive(FaultCode code) { return code != FaultCode::kNone && (s_active & bitFor(code)) != 0; }

FaultCode current() {
  for (uint8_t n = 1; n <= kHighestFaultCode; n++) {
    if (s_active & (1u << n)) return static_cast<FaultCode>(n);
  }
  return FaultCode::kNone;
}

uint16_t activeMask() { return s_active; }

void headsUp(HeadsUpCode code) {
  if (code == HeadsUpCode::kNone) return;
  Serial.printf("[heads-up] H%u: %s\n", static_cast<unsigned>(code), name(code));
  buzzer::play(beepFor(code));
  record(BeepKind::kHeadsUp, static_cast<uint8_t>(code));
}

void goodNews(GoodNews code) {
  if (code == GoodNews::kNone) return;
  buzzer::play(beepFor(code));
  record(BeepKind::kGoodNews, static_cast<uint8_t>(code));
}

uint32_t lastEventId() {
  portENTER_CRITICAL(&s_historyLock);
  const uint32_t id = s_lastId;
  portEXIT_CRITICAL(&s_historyLock);
  return id;
}

uint8_t recentEvents(AlertEvent* out, uint8_t max) {
  portENTER_CRITICAL(&s_historyLock);
  const uint32_t kept = s_lastId < config::kAlertHistoryLength ? s_lastId : config::kAlertHistoryLength;
  const uint8_t count = static_cast<uint8_t>(kept < max ? kept : max);
  // the newest `count` events, oldest first
  for (uint8_t i = 0; i < count; i++) {
    const uint32_t id = s_lastId - count + 1 + i;
    out[i] = s_history[(id - 1) % config::kAlertHistoryLength];
  }
  portEXIT_CRITICAL(&s_historyLock);
  return count;
}

uint32_t raisedEventId(FaultCode code) {
  return isActive(code) ? s_raisedId[static_cast<uint8_t>(code)] : 0;
}

uint32_t raisedAtMs(FaultCode code) {
  return isActive(code) ? s_raisedAtMs[static_cast<uint8_t>(code)] : 0;
}

const char* name(FaultCode code) {
  switch (code) {
    case FaultCode::kNone:              return "none";
    case FaultCode::kNoPressure:        return "No pressure";
    case FaultCode::kPressureSensor:    return "Too much pressure at the start";
    case FaultCode::kNoTemperature:     return "No temperature reading";
    case FaultCode::kNoWifi:            return "No Wi-Fi";
    case FaultCode::kNoSdCard:          return "No SD card";
    case FaultCode::kOverTemperature:   return "Over-temperature";
    case FaultCode::kHeaterNotHeating:  return "Heater not heating";
    case FaultCode::kMaxShotTime:       return "Maximum shot time";
    case FaultCode::kUpdateFailed:      return "Update failed";
    case FaultCode::kScaleProblem:      return "Problem with the scale";
    case FaultCode::kCrashedMidCoffee:  return "The machine crashed";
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
    case HeadsUpCode::kMemoryLow:             return "Memory low";
    case HeadsUpCode::kOwnWifi:               return "Running its own Wi-Fi";
    case HeadsUpCode::kBrewSwitchOnAtStart:   return "Brew switch was on at start-up";
  }
  return "unknown";
}

const char* name(GoodNews code) {
  switch (code) {
    case GoodNews::kNone:                     return "none";
    case GoodNews::kSdCardFound:              return "SD card found";
    case GoodNews::kWifiConnected:            return "Wi-Fi connected";
    case GoodNews::kBluetoothScaleConnected:  return "Bluetooth scale connected";
    case GoodNews::kSteamReady:               return "Steam ready";
    case GoodNews::kMaintenanceAsk:           return "Maintenance mode: the pump is waiting";
    case GoodNews::kTankAsk:                  return "Water may be low: the pump is waiting";
    case GoodNews::kSteamFinished:            return "Steaming finished: now flush the boiler";
    case GoodNews::kSteamHoldsPump:           return "Steam is on, so the pump stays off";
    case GoodNews::kSteamTimedOut:            return "Steam switched off: nobody steamed for 10 minutes";
  }
  return "unknown";
}

// One line of advice for each code. Same wording as docs/beep_cheat_sheet.html.
const char* advice(FaultCode code) {
  switch (code) {
    case FaultCode::kNone:              return "";
    case FaultCode::kNoPressure:        return "The pump ran 4 s with almost no pressure, so the shot was stopped. Check the water tank and that the portafilter is locked in. Normal when flushing with no portafilter.";
    case FaultCode::kPressureSensor:    return "The pressure went to about 12 bar in the first seconds of the shot, so it was stopped. Is a blind basket still in? If not, the brew solenoid did not open, or the pressure sensor is faulty. Check the solenoid, and the sensor plug and wiring.";
    case FaultCode::kNoTemperature:     return "The thermocouple is not reading, so the heater is off. Check the thermocouple and its board.";
    case FaultCode::kNoWifi:            return "Could not connect at start-up. Check the Wi-Fi name and password in config.json, then restart.";
    case FaultCode::kNoSdCard:          return "Built-in settings are in use. Reseat the SD card (FAT32).";
    case FaultCode::kOverTemperature:   return "Above 170 C: the heater is locked off. Switch the machine off and let it cool. Check the heater relay (SSR) and thermocouple before using it again.";
    case FaultCode::kHeaterNotHeating:  return "Heater full on for 5 minutes with under 5 C rise: the heater is locked off. Check the heater relay (SSR), its wiring and the boiler thermostat, then switch off and on.";
    case FaultCode::kMaxShotTime:       return "90 s reached: the shot was stopped and the pressure released. Turn the brew switch off.";
    case FaultCode::kUpdateFailed:      return "A Wi-Fi update did not finish. The old firmware keeps running. Try the update again.";
    case FaultCode::kScaleProblem:      return "The scale would not settle at zero, or stopped answering, so the pump is waiting. Turn off the brew switch and check the scale, or continue the shot (with predicted weight if it is switched on, otherwise no weight stop).";
    case FaultCode::kCrashedMidCoffee:  return "The pump is still on and won't stop by itself. You are in control: turn the brew switch off when your cup is ready.";
  }
  return "";
}

const char* advice(HeadsUpCode code) {
  switch (code) {
    case HeadsUpCode::kNone:                  return "";
    case HeadsUpCode::kBluetoothScaleLost:    return "A shot running now carries on with predicted weight if it is switched on, otherwise no weight stop until it reconnects. Check the scale is on and charged.";
    case HeadsUpCode::kScaleFailedZeroCheck:  return "Weight not steady at zero at the start of the shot. No weight stop for this shot.";
    case HeadsUpCode::kScaleNotBelievable:    return "Unexpected weight on the scale. The shot carries on, with predicted weight if it is switched on, otherwise no weight stop.";
    case HeadsUpCode::kLoadCellNotResponding: return "No readings from the load cell board. The shot carries on, with predicted weight if it is switched on, otherwise no weight stop. Check its wiring.";
    case HeadsUpCode::kSettingsBackupUsed:    return "config.json could not be read, so the last good copy was used. Check your settings and save them once.";
    case HeadsUpCode::kSettingsReset:         return "No readable settings file on the card. Copy your config.json back, or enter your settings again.";
    case HeadsUpCode::kMemoryLow:             return "The machine carries on. Please screenshot the bottom of the Settings page and send it to the developer.";
    case HeadsUpCode::kOwnWifi:               return "It could not join your Wi-Fi, so it started its own: Discreet Coffee (password discreetcoffee). Everything still works. It keeps trying your Wi-Fi.";
    case HeadsUpCode::kBrewSwitchOnAtStart:   return "The pump is waiting, so it can't start by itself. Turn the brew switch off, then on when you are ready.";
  }
  return "";
}

}  // namespace faults
