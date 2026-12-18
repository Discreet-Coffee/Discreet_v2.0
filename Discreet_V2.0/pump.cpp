#include "pump.h"

#include <Arduino.h>
#include <dimmable_light.h>

#include "config.h"
#include "pins.h"

namespace pump {

namespace {

DimmableLight s_light(pins::kDimmerThyristor);
int      s_power = 0;
double   s_targetBar = 0;
int      s_applied = 0;      // what the dimmer is actually set to now
uint32_t s_lastUpdateMs = 0;
uint8_t  s_trimCalls = 0;

void apply(int power) {
  s_applied = power;
  s_light.setBrightness(static_cast<uint8_t>(power));
}

// Starting power for a pressure target (same table as the prototype).
int basePowerFor(double bar) {
  for (uint8_t i = 0; i < config::kPumpPowerTableRows; i++) {
    if (bar <= config::kPumpPowerTable[i].maxBar) return config::kPumpPowerTable[i].power;
  }
  return config::kPumpPowerAboveTable;
}

}  // namespace

void begin() {
  DimmableLight::setSyncPin(pins::kDimmerSync);
  DimmableLight::begin();
  s_power = 0;
  s_targetBar = 0;
  s_lastUpdateMs = 0;
  s_applied = 0;
  s_trimCalls = 0;
}

void stop() {
  s_power = 0;
  apply(s_power);
}

void boost() {
  s_power = config::kPumpFull;
  apply(s_power);
}

void runAt(uint8_t power) {
  s_power = power;
  apply(s_power);
}

void startAt(double targetBar) {
  s_targetBar = targetBar;
  s_power = basePowerFor(targetBar);
  apply(s_power);
}

void regulate(double pressureBar, uint32_t nowMs) {
  if (nowMs - s_lastUpdateMs <= config::kPressureIntervalMs) return;   // strictly longer than 50 ms, as before
  s_lastUpdateMs = nowMs;

  s_trimCalls++;
  if (s_trimCalls >= config::kPumpTrimEveryNTicks) {
    s_trimCalls = 0;
    if (pressureBar < s_targetBar - config::kPumpHoldBandBar) {
      s_power = constrain(s_power + config::kPumpTrimUp, config::kPumpTrimMin, config::kPumpTrimMax);
    } else if (pressureBar > s_targetBar + config::kPumpHoldBandBar) {
      s_power = constrain(s_power - config::kPumpTrimDown, config::kPumpTrimMin, config::kPumpTrimMax);
    }
  }

  if (pressureBar > s_targetBar + config::kPumpCutAboveBar) apply(0);   // overpressure: cut at once
  else apply(s_power);
}

void presetPowerFor(double targetBar) { s_power = basePowerFor(targetBar); }

void setTarget(double targetBar) { s_targetBar = targetBar; }

void pause()  { apply(0); }
void offNow() { s_light.setBrightness(0); }

uint8_t power() { return static_cast<uint8_t>(s_power); }
uint8_t appliedPower() { return static_cast<uint8_t>(s_applied); }
double  targetBar() { return s_targetBar; }

}  // namespace pump
