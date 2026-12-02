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
uint32_t s_lastWatchMs = 0;      // when the sensor was last checked for E2
uint32_t s_stuckSinceMs = 0;      // 0 = not stuck
uint32_t s_okSinceMs = 0;         // 0 = not counting
bool     s_stuck = false;

// E2: reading pinned at the top of the scale for too long.
void watchSensor(int raw, uint32_t nowMs) {
  const bool high = raw >= config::kSensorStuckHighCount;
  if (high) {
    s_okSinceMs = 0;
    if (s_stuckSinceMs == 0) s_stuckSinceMs = nowMs ? nowMs : 1;
    if (!s_stuck && nowMs - s_stuckSinceMs >= config::kSensorStuckHighMs) {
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
}  // namespace

void begin() {
  s_bar = 0;
  s_lastReadMs = 0;
  s_lastWatchMs = 0;
}

void update(bool readable, uint32_t nowMs) {
  // Watch the raw sensor for error E2 every 50 ms, shot or no shot.
  if (nowMs - s_lastWatchMs >= config::kPressureIntervalMs) {
    s_lastWatchMs = nowMs;
    s_raw = analogRead(pins::kPressureSensor);
    watchSensor(s_raw, nowMs);
  }

  // The pressure that is shown: zero unless a shot is running.
  if (!readable) {
    s_bar = 0;
    return;
  }
  if (nowMs - s_lastReadMs >= config::kPressureIntervalMs) {
    s_lastReadMs = nowMs;
    s_raw = analogRead(pins::kPressureSensor);
    s_bar = s_raw * (config::kPressureFullScaleBar / config::kAdcMaxCount);
    s_bar = round(s_bar * 100) / 100.0;          // two decimals
  }
}

double bar() { return s_bar; }
int rawCount() { return s_raw; }

}  // namespace pressure
