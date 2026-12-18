// loop_guard.cpp  -  see loop_guard.h
#include "loop_guard.h"

#include <Arduino.h>

#include "config.h"
#include "pump.h"
#include "temperature.h"

namespace loop_guard {

namespace {

// Written by the loop, read by the guard's task: each is a single 32-bit value
volatile uint32_t s_lastAliveMs = 0;
volatile bool     s_started = false;
volatile bool     s_stepped = false;       // stepped in during this stall
volatile uint32_t s_stallFromMs = 0;       // the last pass before it
volatile uint32_t s_trips = 0;

void task(void*) {
  for (;;) {
    check(millis());
    vTaskDelay(pdMS_TO_TICKS(config::kLoopGuardCheckMs));
  }
}

}  // namespace

void begin() {
  s_lastAliveMs = millis();
  s_started = true;
  xTaskCreatePinnedToCore(task, "guard", config::kLoopGuardStackBytes, NULL, config::kLoopGuardPriority, NULL,
                          config::kLoopGuardCore);
}

void alive(uint32_t nowMs) {
  s_lastAliveMs = nowMs;
  if (s_stepped) {
    s_stepped = false;
    Serial.printf("[guard] the main loop was stuck for %lu ms: heater and pump were switched off\n",
                  static_cast<unsigned long>(nowMs - s_stallFromMs));
  }
}

bool check(uint32_t nowMs) {
  if (!s_started) return false;
  const uint32_t last = s_lastAliveMs;
  // Signed: the loop may have moved on between millis() and this read
  if (static_cast<int32_t>(nowMs - last) <= static_cast<int32_t>(config::kLoopStallMs)) return false;
  if (!s_stepped) {
    s_stallFromMs = last;
    s_trips = s_trips + 1;
    s_stepped = true;
  }
  temperature::heaterOffNow();
  pump::offNow();
  return true;
}

uint32_t trips() { return s_trips; }

}  // namespace loop_guard
