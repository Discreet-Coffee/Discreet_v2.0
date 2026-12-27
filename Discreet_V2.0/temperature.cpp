#include "temperature.h"

#include <Arduino.h>
#include <PID_v1.h>
#include <math.h>
#include <max6675.h>

#include "config.h"
#include "faults.h"
#include "pins.h"
#include "pressure.h"
#include "profile.h"
#include "settings.h"
#include "steam_watch.h"
#include "types.h"

namespace temperature {

namespace {

MAX6675 s_thermo(pins::kThermoClk, pins::kThermoCs, pins::kThermoDo);

double s_input = 0, s_output = 0, s_target = 0;     // the PID works on these
double s_brewTarget = 0;                            // where "Brew" goes back to
double s_steamTarget = 0;
PID    s_pid(&s_input, &s_output, &s_target, 48.0, 8.0, 50.0, DIRECT);   // real tunings are set in begin()

bool     s_steamMode = false;
bool     s_testing = false;         // the new install test has set the target
bool     s_heaterOn = false;
uint32_t s_lastPidMs = 0;
uint32_t s_lastSaveCount = 0;

// E3
uint8_t  s_invalidReads = 0;
uint32_t s_validSinceMs = 0;
// E7
uint32_t s_fullSinceMs = 0;
double   s_fullStartC = 0;

double offsetC() { return settings::active().tempOffsetC; }

void setHeater(bool on) {
  s_heaterOn = on;
  digitalWrite(pins::kHeaterSsr, on ? HIGH : LOW);
}

// The brew temperature "Brew" returns to, as shown: the selected profile's, or
// the saved setting with Classic.
double brewDefaultC() {
  const profile::Profile* p = profile::active();
  return p != nullptr ? p->temperatureC : settings::active().brewTempC;
}

// Takes the targets and tunings from the settings. A save also puts the
// heater target back to the brew temperature (the profile's, if one is selected).
void applySettings(bool resetTarget) {
  const Settings& s = settings::active();
  s_pid.SetTunings(s.pidKp, s.pidKi, s.pidKd);
  s_steamTarget = s.steamTempC + s.tempOffsetC;
  if (resetTarget) {
    s_brewTarget = brewDefaultC() + s.tempOffsetC;
    if (!s_testing) s_target = s_brewTarget;
    s_steamMode = false;
    steam_watch::stop();
  }
  s_lastSaveCount = settings::saveCount();
}

// Tells the steam watch what the boiler and the heater are doing, and ends steam mode when it says so:
// steaming is over, or nobody came (Skorch, 2026-12-27).
void watchSteam(uint32_t nowMs) {
  const bool lookAtPressure = s_steamMode && !settings::active().pidOnly;     // (PID only: there may be no pressure sensor)
  const steam_watch::Event event = steam_watch::update(s_input, s_steamTarget, lookAtPressure ? pressure::boilerBarNow() : steam_watch::kNoBar, nowMs);
  if (event == steam_watch::Event::kNone) return;
  if (event == steam_watch::Event::kReady) {
    faults::goodNews(GoodNews::kSteamReady);
    return;
  }
  s_steamMode = false;
  s_target = s_brewTarget;
  faults::goodNews(event == steam_watch::Event::kFinished ? GoodNews::kSteamFinished : GoodNews::kSteamTimedOut);
}

// E7: heater at full output for a long time without the temperature rising. In steam mode only on the way up: at steam heat it is on
// all the time and rises no further, because of the steam or the machine's own thermostat.
void watchHeaterWorks(uint32_t nowMs) {
  const bool full = s_steamMode ? s_heaterOn && !steam_watch::beenReady() : s_output >= config::kHeaterFullOutput;
  if (!full) {
    s_fullSinceMs = 0;
    return;
  }
  if (s_fullSinceMs == 0) {
    s_fullSinceMs = nowMs ? nowMs : 1;
    s_fullStartC = s_input;
    return;
  }
  if (nowMs - s_fullSinceMs >= config::kHeaterTestMs) {
    if (s_input - s_fullStartC < config::kHeaterMinRiseC) faults::raise(FaultCode::kHeaterNotHeating);
    s_fullSinceMs = nowMs;           // start the next window
    s_fullStartC = s_input;
  }
}

void readAndControl(uint32_t nowMs) {
  s_input = s_thermo.readCelsius();

  // E3: no usable reading. The heater goes off at once. The MAX6675 gives NaN only for an open
  // thermocouple: with its data line stuck low it reads exactly 0.0, so 0.0 is no reading too.
  if (isnan(s_input) || s_input <= config::kThermocoupleMinC) {
    setHeater(false);
    s_validSinceMs = 0;
    if (s_invalidReads < 255) s_invalidReads++;
    if (s_invalidReads >= config::kTempInvalidReads) faults::raise(FaultCode::kNoTemperature);
    return;
  }
  s_invalidReads = 0;
  if (s_validSinceMs == 0) s_validSinceMs = nowMs ? nowMs : 1;
  if (faults::isActive(FaultCode::kNoTemperature) && nowMs - s_validSinceMs >= config::kTempOkClearMs) {
    faults::clear(FaultCode::kNoTemperature);
  }

  // E6: too hot. Latched, only a power cycle clears it.
  if (s_input > config::kOverTemperatureC) faults::raise(FaultCode::kOverTemperature);

  if (lockedOut() || faults::isActive(FaultCode::kNoTemperature)) {
    setHeater(false);
    return;
  }

  s_pid.Compute();
  // Steam mode: full power all the time, and off only well over the steam temperature (Skorch, 2026-12-27, V2.4.4). The PID runs on
  // beside it, so it is ready for "Brew".
  setHeater(s_steamMode ? s_input < fmin(s_steamTarget + config::kSteamHeaterOffOverC, config::kSteamHeaterMaxC) : s_output >= config::kHeaterOnOutput);
  watchHeaterWorks(nowMs);
  watchSteam(nowMs);
}

}  // namespace

void heaterOffNow() { digitalWrite(pins::kHeaterSsr, LOW); }

void heaterOff() {
  digitalWrite(pins::kHeaterSsr, LOW);   // off level first ...
  pinMode(pins::kHeaterSsr, OUTPUT);     // ... then drive it
  s_heaterOn = false;
}

void begin() {
  heaterOff();
  s_input = 0;
  s_output = 0;
  s_heaterOn = false;
  s_testing = false;
  s_lastPidMs = 0;
  s_invalidReads = 0;
  s_validSinceMs = 0;
  s_fullSinceMs = 0;
  s_pid.SetSampleTime(config::kPidIntervalMs);
  s_pid.SetOutputLimits(config::kPidOutputMin, config::kPidOutputMax);
  s_pid.SetMode(AUTOMATIC);
  steam_watch::begin();
  applySettings(true);
}

void update(uint32_t nowMs) {
  if (settings::saveCount() != s_lastSaveCount) applySettings(true);

  if (nowMs - s_lastPidMs >= config::kPidIntervalMs) {
    s_lastPidMs = nowMs;
    readAndControl(nowMs);
  }
}

double displayC()       { return s_input - offsetC(); }
double targetSensorC()  { return s_target; }
double targetDisplayC() { return s_target - offsetC(); }
bool   heaterOn()       { return s_heaterOn; }
bool   steamMode()      { return s_steamMode; }
bool   lockedOut() {
  return faults::isActive(FaultCode::kOverTemperature) || faults::isActive(FaultCode::kHeaterNotHeating);
}

void adjustBrewTarget(int deltaC) {
  if (s_testing) return;
  if (s_steamMode) return;   // ignored while steaming (decided 2026-12-03; the prototype dropped the target into the brew range)
  // Same as the prototype: the target moves within 10..96 (as displayed), and
  // "Brew" will return to wherever it was left.
  const double lo = settings::kAdjustBrewTempMinC + offsetC();
  const double hi = settings::kAdjustBrewTempMaxC + offsetC();
  s_target = constrain(s_target + deltaC, lo, hi);
  s_brewTarget = s_target;
}

void steam(bool on) {
  if (s_testing) return;
  s_target = on ? s_steamTarget : s_brewTarget;
  s_steamMode = on;
  if (on) steam_watch::start();
  else    steam_watch::stop();
}

void useBrewDefault() {
  s_brewTarget = brewDefaultC() + settings::active().tempOffsetC;
  if (!s_steamMode && !s_testing) s_target = s_brewTarget;
}

void setTestTarget(double displayC) {
  s_testing = true;
  s_steamMode = false;
  steam_watch::stop();
  s_target = displayC + offsetC();
}

void clearTestTarget() {
  if (!s_testing) return;
  s_testing = false;
  s_target = s_brewTarget;
}

}  // namespace temperature
