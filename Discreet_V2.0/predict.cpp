// ============================================================================
//  predict.cpp  -  see predict.h.
// ============================================================================
#include "predict.h"

#include "config.h"
#include "settings.h"

namespace predict {

namespace {

Calibration makeBuiltIn() {
  Calibration c;
  c.rowCount = config::kPredictFlowTableRows;
  for (uint8_t i = 0; i < c.rowCount; i++) {
    c.rows[i].power = config::kPredictFlowTable[i].power;
    c.rows[i].gPerS = config::kPredictFlowTable[i].gPerS;
  }
  c.stallBar = config::kPredictStallBar;
  c.retainG = config::kPredictRetainG;
  c.highBar = config::kPredictHighBar;
  c.highLossGPerS = config::kPredictHighLossGPerS;
  return c;
}

const Calibration kBuiltIn = makeBuiltIn();
Calibration s_cal = kBuiltIn;
bool     s_builtIn = true;
double   s_pumpedG = 0;
double   s_highMs = 0;
uint32_t s_lastMs = 0;
bool     s_running = false;
bool     s_testReady = false;
float    s_trimG = 0;
bool     s_testOverride = false;

}  // namespace

const Calibration& builtIn() { return kBuiltIn; }
const Calibration& calibration() { return s_cal; }
bool usingBuiltIn() { return s_builtIn; }

bool valid(const Calibration& c) {
  if (c.rowCount < 2 || c.rowCount > kMaxRows) return false;
  for (uint8_t i = 0; i < c.rowCount; i++) {
    if (!(c.rows[i].gPerS >= 0 && c.rows[i].gPerS <= 20)) return false;
    if (i > 0 && c.rows[i].power <= c.rows[i - 1].power) return false;   // rising powers only
  }
  if (!(c.stallBar > config::kProfileMaxBar && c.stallBar <= 30)) return false;
  if (!(c.retainG >= 0 && c.retainG <= 80)) return false;
  if (!(c.highBar >= 1 && c.highBar < c.stallBar)) return false;
  if (!(c.highLossGPerS >= 0 && c.highLossGPerS <= 6)) return false;
  return true;
}

bool setCalibration(const Calibration& c) {
  if (!valid(c)) return false;
  s_cal = c;
  s_builtIn = false;
  return true;
}

void useBuiltIn() {
  s_cal = kBuiltIn;
  s_builtIn = true;
}

float openFlowGPerS(uint8_t power) {
  const FlowRow* t = s_cal.rows;
  const uint8_t n = s_cal.rowCount;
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
  double left = 1.0 - bar / s_cal.stallBar;
  if (left < 0) left = 0;
  return static_cast<float>(openFlowGPerS(power) * left);
}

void startShot(uint32_t nowMs) {
  s_pumpedG = 0;
  s_highMs = 0;
  s_lastMs = nowMs;
  s_running = true;
}

void update(uint32_t nowMs, uint8_t power, double pressureBar) {
  if (!s_running) return;
  const uint32_t dtMs = nowMs - s_lastMs;
  s_lastMs = nowMs;
  // The power has been on since the last pass (a slow pass, for example a card write,
  // still pumped water), but never for more than the loop guard allows: past
  // kLoopStallMs the guard has cut the pump (review 2026-12-20).
  const uint32_t onMs = dtMs < config::kLoopStallMs ? dtMs : config::kLoopStallMs;
  s_pumpedG += static_cast<double>(flowGPerS(power, pressureBar)) * onMs / 1000.0;
  if (pressureBar > s_cal.highBar) s_highMs += onMs;
}

void setTrimG(float trimG) { s_trimG = trimG; }

float pumpedG() { return static_cast<float>(s_pumpedG); }
float highSeconds() { return static_cast<float>(s_highMs / 1000.0); }

float rawWeightG() {
  const double heldBack = s_cal.retainG + s_cal.highLossGPerS * (s_highMs / 1000.0);
  return static_cast<float>(s_pumpedG - heldBack + s_trimG);
}

float weightG() {
  const float cup = rawWeightG();
  return cup > 0 ? cup : 0.0f;
}

bool ready() { return s_testOverride ? s_testReady : settings::active().predictOn; }

void overrideReadyForTests(bool r) {
  s_testOverride = true;
  s_testReady = r;
}

}  // namespace predict
