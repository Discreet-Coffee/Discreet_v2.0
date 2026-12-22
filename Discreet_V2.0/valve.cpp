#include "valve.h"

#include <Arduino.h>

#include "pins.h"

namespace valve {

namespace {
bool s_released = false;
bool s_fitted = true;
int levelFor(bool released) {
  const bool high = pins::kValveRelayActiveLow ? !released : released;
  return high ? HIGH : LOW;
}
}  // namespace

void begin() {
  digitalWrite(pins::kValveRelay, levelFor(false));   // off level first ...
  pinMode(pins::kValveRelay, OUTPUT);                 // ... then drive it
  s_released = false;
}

void release() {
  if (!s_fitted) return;
  s_released = true;
  digitalWrite(pins::kValveRelay, levelFor(true));
}

void close() {
  s_released = false;
  digitalWrite(pins::kValveRelay, levelFor(false));
}

bool isReleased() { return s_released; }

void setFitted(bool fitted) {
  if (!fitted && s_released) close();
  s_fitted = fitted;
}
bool fitted() { return s_fitted; }

}  // namespace valve
