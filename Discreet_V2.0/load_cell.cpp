#include "load_cell.h"

#include <Arduino.h>
#include <HX711.h>
#include <math.h>

#include "config.h"
#include "pins.h"
#include "settings.h"

namespace load_cell {

namespace {

TaskHandle_t s_task = NULL;   // for the spare stack reading

HX711 s_hx;

volatile float    s_weightG = 0;
volatile bool     s_valid = false;
volatile uint32_t s_sampleCount = 0;
volatile bool     s_tareRequested = false;

// Only the task touches these.
bool     s_first = true;          // the one-off boot tare has not happened yet
float    s_smoothed = 0;
float    s_tareOffset = 0;
uint32_t s_lastSampleMs = 0;
float    s_factor = 0;
uint32_t s_lastRevision = 0xFFFFFFFFu;

// The calibration factor can change from the web page or screen. When it does,
// the smoothed value and the tare are rescaled so the weight does not jump.
void followCalibration() {
  if (settings::revision() == s_lastRevision) return;
  s_lastRevision = settings::revision();
  const float factor = settings::active().loadCellFactor;
  if (factor == s_factor || factor == 0.0f) return;
  if (s_factor != 0.0f) {
    const float ratio = s_factor / factor;
    s_smoothed *= ratio;
    s_tareOffset *= ratio;
  }
  s_factor = factor;
  s_hx.set_scale(s_factor);
}

void task(void*) {
  for (;;) {
    step(millis());
    vTaskDelay(pdMS_TO_TICKS(config::kLoadCellTaskPeriodMs));
  }
}

}  // namespace

void begin() {
  s_hx.begin(pins::kLoadCellData, pins::kLoadCellClock);
  followCalibration();
  xTaskCreatePinnedToCore(task, "loadcell", config::kLoadCellTaskStackBytes, NULL, 1, &s_task,
                          config::kLoadCellTaskCore);
}

void step(uint32_t nowMs) {
  followCalibration();

  if (s_hx.is_ready()) {
    if (s_first) {
      s_hx.tare(config::kLoadCellBootTareSamples);    // blocks this task only (about 1 second)
      s_first = false;
      s_smoothed = 0;
    } else {
      const float raw = s_hx.get_units(1);
      s_smoothed = config::kLoadCellSmoothing * raw + (1.0f - config::kLoadCellSmoothing) * s_smoothed;
      if (s_tareRequested) {
        s_tareOffset = s_smoothed;
        s_tareRequested = false;
      }
      s_weightG = s_smoothed - s_tareOffset;
      s_lastSampleMs = nowMs;
      s_sampleCount = s_sampleCount + 1;
    }
  }
  s_valid = !s_first && (nowMs - s_lastSampleMs < config::kLoadCellValidMs);
}

float    weightG()     { return s_weightG; }
bool     valid()       { return s_valid; }
uint32_t sampleCount() { return s_sampleCount; }
void     requestTare() { s_tareRequested = true; }

// The least stack the task has had spare since it started, in bytes (-1 if not running).
int32_t stackSpareBytes() { return s_task ? static_cast<int32_t>(uxTaskGetStackHighWaterMark(s_task)) : -1; }

}  // namespace load_cell
