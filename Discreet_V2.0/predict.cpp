// ============================================================================
//  predict.cpp  -  see predict.h.
// ============================================================================
#include "predict.h"

#include "config.h"

namespace predict {

namespace {
double   s_pumpedG = 0;
uint32_t s_lastMs = 0;
bool     s_running = false;
bool     s_testReady = false;
float    s_trimG = 0;
bool     s_testOverride = false;
}  // namespace

float openFlowGPerS(uint8_t power) {
  const config::FlowStep* t = config::kPredictFlowTable;
  const uint8_t n = config::kPredictFlowTableRows;
  if (power <= t[0].power) return power == t[0].power ? t[0].gPerS : 0.0f;   // below the first row the pump moves nothing
  for (uint8_t i = 1; i < n; i++) {
    if (power <= t[i].power) {
      const float f = static_cast<float>(power - t[i - 1].power) / static_cast<float>(t[i].power - t[i - 1].power);
      return t[i - 1].gPerS + (t[i].gPerS - t[i - 1].gPerS) * f;
    }
  }
  return t[n - 1].gPerS;
}

float flowGPerS(uint8_t power, double pressureBar) {
  double bar = pressureBar < 0 ? 0 : pressureBar;
  double left = 1.0 - bar / config::kPredictStallBar;
  if (left < 0) left = 0;
  return static_cast<float>(openFlowGPerS(power) * left);
}

void startShot(uint32_t nowMs) {
  s_pumpedG = 0;
  s_lastMs = nowMs;
  s_running = true;
}

void update(uint32_t nowMs, uint8_t power, double pressureBar) {
  if (!s_running) return;
  const uint32_t dtMs = nowMs - s_lastMs;
  s_lastMs = nowMs;
  // The power has been on for the whole gap since the last pass (a slow pass, for
  // example a card write, still pumped water), so the whole gap counts.
  s_pumpedG += static_cast<double>(flowGPerS(power, pressureBar)) * dtMs / 1000.0;
}

void setTrimG(float trimG) { s_trimG = trimG; }

float pumpedG() { return static_cast<float>(s_pumpedG); }

float weightG() {
  const double cup = s_pumpedG - config::kPredictRetainG + s_trimG;
  return cup > 0 ? static_cast<float>(cup) : 0.0f;
}

bool ready() { return s_testOverride ? s_testReady : config::kPredictReady; }

void overrideReadyForTests(bool r) {
  s_testOverride = true;
  s_testReady = r;
}

}  // namespace predict
