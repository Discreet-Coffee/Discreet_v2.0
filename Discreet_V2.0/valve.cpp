#include "valve.h"

#include <Arduino.h>

#include "pins.h"

namespace valve {

namespace {
bool s_released = false;
bool s_fitted = true;
bool s_driven = false;    // setOnHigh() has been called: until then the pin is left alone
bool s_onHigh = false;
void drive() {
  if (s_driven) digitalWrite(pins::kValveRelay, s_released == s_onHigh ? HIGH : LOW);
}
}  // namespace

void begin() {
  pinMode(pins::kValveRelay, INPUT);
  s_driven = false;
  s_released = false;
}

void setOnHigh(bool onHigh) {
  if (s_driven && onHigh == s_onHigh) return;
  const bool first = !s_driven;
  s_onHigh = onHigh;
  s_driven = true;
  drive();                                            // the right level first ...
  if (first) pinMode(pins::kValveRelay, OUTPUT);      // ... then drive it
}

void release() {
  if (!s_fitted) return;
  s_released = true;
  drive();
}

void close() {
  s_released = false;
  drive();
}

bool isReleased() { return s_released; }

void setFitted(bool fitted) {
  if (!fitted && s_released) close();
  s_fitted = fitted;
}
bool fitted() { return s_fitted; }

}  // namespace valve
