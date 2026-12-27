#include "pressure.h"

#include <Arduino.h>
#include <math.h>

#include "config.h"
#include "faults.h"
#include "pins.h"
#include "types.h"

namespace pressure {

namespace {
double   s_bar = 0;
int      s_raw = 0;
uint32_t s_lastReadMs = 0;       // when the shown pressure was last read (only counts while a shot is running)
bool     s_watching = false;      // this shot's pressure is being read...
uint32_t s_watchSinceMs = 0;      // ...since then
bool     s_fromStart = false;     // the reading got to the top near the start of the shot
uint32_t s_stuckSinceMs = 0;      // 0 = not stuck
uint32_t s_okSinceMs = 0;         // 0 = not counting
bool     s_stuck = false;
bool     s_stuckCheck = true;      // false only during the OPV test (setStuckCheck)

// E2: the reading at the top of the scale from the start of a shot, for too long. The brew solenoid dumps the
// boiler pressure to almost 0 when a shot starts, and coffee never gets to 12 bar in its first seconds, so a blind
// basket was left in, the solenoid did not open, or the sensor is stuck. Reached later, 12 bar is not an error
// (Skorch, 2026-12-23: a 12 bar profile gets there slowly, and the OPV holds it).
void watchSensor(int raw, uint32_t nowMs) {
  const bool high = raw >= config::kSensorStuckHighCount;
  if (!s_watching) {
    s_watching = true;
    s_watchSinceMs = nowMs;
  }
  if (high) {
    s_okSinceMs = 0;
    if (s_stuckSinceMs == 0) {
      s_stuckSinceMs = nowMs ? nowMs : 1;
      s_fromStart = nowMs - s_watchSinceMs <= config::kSensorWatchMs;
    }
    if (!s_stuck && s_fromStart && nowMs - s_stuckSinceMs >= config::kSensorStuckHighMs) {
      s_stuck = true;
      faults::raise(FaultCode::kPressureSensor);
    }
  } else {
    s_stuckSinceMs = 0;
    if (s_stuck) {
      if (s_okSinceMs == 0) s_okSinceMs = nowMs ? nowMs : 1;
      if (nowMs - s_okSinceMs >= config::kSensorOkClearMs) {
        s_stuck = false;
        s_okSinceMs = 0;
        faults::clear(FaultCode::kPressureSensor);
      }
    }
  }
}

// Forget the E2 count, and clear E2 (the shot that raised it is over).
void stopWatching() {
  s_watching = false;
  s_stuckSinceMs = 0;
  s_okSinceMs = 0;
  s_stuck = false;
  faults::clear(FaultCode::kPressureSensor);
}

}  // namespace

void begin() {
  s_bar = 0;
  s_stuckCheck = true;
  s_lastReadMs = 0;
  stopWatching();
}

void update(bool readable, uint32_t nowMs) {
  // Not during a shot: the pressure shown is zero, and E2 is not watched. Between
  // shots the sensor reads the closed boiler, which on a Gaggia Classic rises to
  // about 12 bar (the top of the scale) while it heats, so a high reading is normal.
  if (!readable) {
    s_bar = 0;
    stopWatching();
    return;
  }
  if (nowMs - s_lastReadMs >= config::kPressureIntervalMs) {
    s_lastReadMs = nowMs;
    s_raw = analogRead(pins::kPressureSensor);
    if (s_stuckCheck) watchSensor(s_raw, nowMs);
    s_bar = s_raw * (config::kPressureFullScaleBar / config::kAdcMaxCount);
    s_bar = round(s_bar * 100) / 100.0;          // two decimals
  }
}

double bar() { return s_bar; }

double boilerBarNow() {
  int sum = 0;
  for (int i = 0; i < 4; i++) sum += analogRead(pins::kPressureSensor);
  return round(sum / 4.0 * (config::kPressureFullScaleBar / config::kAdcMaxCount) * 100) / 100.0;
}

void setStuckCheck(bool on) {
  if (!on) stopWatching();
  s_stuckCheck = on;
}

}  // namespace pressure
