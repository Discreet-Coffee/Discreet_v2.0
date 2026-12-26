// Predicted weight (predict.h, 2026-12-11): the model on its own, then the scale module
// using it as the weight source with no scale, after Continue on E10, after a scale fails
// mid-shot, and the weight tile's switch (weighing off).
#include <Arduino.h>
#include <math.h>
#include <vector>
#include "ble_scale.h"
#include "config.h"
#include "faults.h"
#include "predict.h"
#include "scale.h"
#include "settings.h"
namespace settings { Settings& fakeActive(); }
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); void fakeLoadCellReset();
void fakeBle(bool, float);
std::vector<HeadsUpCode>& fakeHeadsUps();
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
static bool near(double a, double b, double tol) { return fabs(a - b) <= tol; }
namespace C = config;
static uint32_t T0 = 3000000;

// No scale at all: the load cell never answered and Bluetooth is off.
static void noScale() { fakeHeadsUps().clear(); fakeLoadCellReset(); fakeLoadCellValid(false); fakeBle(false, 0); scale::forgetLoadCell(); settings::load(); }

int main() {
  settings::load();

  printf("The model:\n");
  {
    const C::FlowStep* t = C::kPredictFlowTable;
    const uint8_t n = C::kPredictFlowTableRows;
    CHECK(predict::openFlowGPerS(0) == 0 && predict::openFlowGPerS(t[0].power - 1) == 0, "below the first row: no flow");
    for (uint8_t i = 0; i < n; i++) CHECK(near(predict::openFlowGPerS(t[i].power), t[i].gPerS, 1e-4), "each row gives its own flow");
    const uint8_t mid = (t[1].power + t[2].power) / 2;
    const double f = double(mid - t[1].power) / double(t[2].power - t[1].power);
    CHECK(near(predict::openFlowGPerS(mid), t[1].gPerS + (t[2].gPerS - t[1].gPerS) * f, 1e-4), "between two rows: a straight line");
    CHECK(near(predict::openFlowGPerS(255), t[n - 1].power == 255 ? t[n - 1].gPerS : t[n - 1].gPerS, 1e-4), "full power: the last row");
    CHECK(near(predict::flowGPerS(255, 0), predict::openFlowGPerS(255), 1e-4), "no pressure: open flow");
    CHECK(near(predict::flowGPerS(255, C::kPredictStallBar / 2), predict::openFlowGPerS(255 - C::kPredictPowerPerBar * C::kPredictStallBar / 2) / 2, 1e-3), "half the stall pressure: half the flow of the power that is left");
    CHECK(predict::flowGPerS(135, 9) == 0 && predict::flowGPerS(135, 3) > 1.5, "at 9 bar the pump needs more than about 136 to move any water; at 3 bar it does not");
    CHECK(predict::flowGPerS(175, 9) > 2.2 * predict::flowGPerS(152, 9), "at 9 bar a little more power moves a lot more water (Skorch's shots: about 0.6 g/s at 152, 2 g/s at 175)");
    CHECK(predict::flowGPerS(255, C::kPredictStallBar) == 0 && predict::flowGPerS(255, C::kPredictStallBar + 3) == 0, "at or above the stall pressure: none");
    CHECK(near(predict::flowGPerS(255, -1), predict::openFlowGPerS(255), 1e-4), "a negative pressure reading counts as none");
  }

  printf("Adding up the water:\n");
  {
    predict::startShot(1000);
    for (uint32_t ms = 1000; ms <= 11000; ms += 7) predict::update(ms, 255, 0);   // 10 s at full power, no pressure
    const double expect = predict::openFlowGPerS(255) * 10.0;
    CHECK(near(predict::pumpedG(), expect, expect * 0.01), "10 s at full power: open flow x 10 s");
    CHECK(near(predict::weightG(), expect - C::kPredictRetainG, expect * 0.01), "in the cup: pumped minus what the puck keeps");
    predict::startShot(20000);
    CHECK(predict::pumpedG() == 0 && predict::weightG() == 0, "a new shot starts from zero");
    for (uint32_t ms = 20000; ms <= 21500; ms += 10) predict::update(ms, 255, 0);   // 12.5 g: under the fixed amount held back
    CHECK(predict::pumpedG() > 0 && predict::weightG() == 0, "the first grams fill the puck: none in the cup yet");
    const float before = predict::pumpedG();
    for (uint32_t ms = 22000; ms <= 25000; ms += 10) predict::update(ms, 0, 9);
    CHECK(predict::pumpedG() == before, "pump off (a bloom, the overpressure cut): no water");
    predict::update(25500, 255, 0);
    CHECK(near(predict::pumpedG() - before, predict::openFlowGPerS(255) * 0.5, 0.01), "a slow pass still counts the whole gap");
  }

  printf("Only the fixed amount is held back, however long the shot (2026-12-23):\n");
  {
    predict::startShot(0);
    for (uint32_t ms = 0; ms <= 20000; ms += 10) predict::update(ms, 255, ms < 5000 ? 3.0 : 9.0);   // 5 s at 3 bar, then 15 s at 9
    const double water = predict::flowGPerS(255, 3) * 5.0 + predict::flowGPerS(255, 9) * 15.0, expect = predict::pumpedG() - C::kPredictRetainG;
    CHECK(near(predict::pumpedG(), water, water * 0.01), "each second counts with its own pressure");
    CHECK(near(predict::weightG(), expect, 0.1), "in the cup: all of it but the fixed amount");
    predict::setTrimG(2.0f);
    CHECK(near(predict::weightG(), expect + 2.0, 0.1), "the trim is added");
    predict::setTrimG(0);
  }

  printf("Saved numbers (predict.json, 2026-12-20):\n");
  {
    CHECK(predict::usingBuiltIn() && predict::calibration().rowCount == C::kPredictFlowTableRows, "the built-in numbers to start with");
    predict::Calibration c = predict::builtIn();
    c.rowCount = 3; c.rows[0] = {110, 0.5f}; c.rows[1] = {180, 6.0f}; c.rows[2] = {255, 8.0f}; c.retainG = 20;
    CHECK(predict::setCalibration(c) && !predict::usingBuiltIn(), "a builder's own numbers are used");
    CHECK(near(predict::openFlowGPerS(180), 6.0, 1e-4) && predict::openFlowGPerS(100) == 0, "their flow table");
    predict::Calibration bad = c; bad.rows[1].power = 100;
    CHECK(!predict::setCalibration(bad) && near(predict::openFlowGPerS(180), 6.0, 1e-4), "powers out of order: refused, nothing changes");
    bad = c; bad.rows[2].gPerS = 50; CHECK(!predict::setCalibration(bad), "a flow of 50 g/s: refused");
    bad = c; bad.retainG = -1; CHECK(!predict::setCalibration(bad), "a negative amount held back: refused");
    bad = c; bad.powerPerBar = -1; CHECK(!predict::setCalibration(bad), "no power per bar (a file from before 2026-12-23): refused");
    bad = c; bad.powerPerBar = 40; CHECK(!predict::setCalibration(bad), "40 a bar: refused");
    bad = c; bad.stallBar = 5; CHECK(!predict::setCalibration(bad), "a stall pressure below a shot's pressure: refused");
    predict::useBuiltIn();
    CHECK(predict::usingBuiltIn() && near(predict::openFlowGPerS(255), C::kPredictFlowTable[C::kPredictFlowTableRows - 1].gPerS, 1e-4), "BUILT-IN: back to Skorch's numbers");
  }

  printf("Off until the user switches it on (settings predictOn, Skorch 2026-12-20):\n");
  {
    CHECK(!settings::active().predictOn && !predict::ready(), "off by default");
    settings::fakeActive().predictOn = true;
    CHECK(predict::ready(), "switched on: ready");
    settings::fakeActive().predictOn = false;
  }

  printf("Not switched on (predictOn false): exactly as before:\n");
  {
    predict::overrideReadyForTests(false); noScale();
    CHECK(scale::sourceNow() == ScaleSource::kNone, "no scale: none");
    uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    CHECK(scale::source() == ScaleSource::kNone && scale::trust() == ScaleTrust::kIgnored, "no weight stop");
    predict::startShot(start);
    bool cut = false;
    for (long ms = 0; ms < 30000; ms += 10) { fakeNow() = start + ms; predict::update(fakeNow(), 255, 0); scale::update(fakeNow()); if (scale::cutOffReached(fakeNow(), 36, 1)) cut = true; }
    CHECK(!cut, "never cuts, however much the pump pushed"); scale::endShot();
  }

  predict::overrideReadyForTests(true);
  printf("No scale, set up: predicted weight stops the shot:\n");
  {
    noScale();
    CHECK(scale::sourceNow() == ScaleSource::kPredict, "no scale: predicted weight");
    uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    CHECK(scale::source() == ScaleSource::kPredict && !scale::holding() && scale::trust() == ScaleTrust::kTrusted, "no hold, trusted at once");
    CHECK(!faults::isActive(FaultCode::kScaleProblem), "no E10");
    predict::startShot(start);
    long cutAt = -1; float weightAtCut = 0;
    for (long ms = 0; ms < 60000 && cutAt < 0; ms += 10) {
      fakeNow() = start + ms; predict::update(fakeNow(), 200, 6.0); scale::update(fakeNow());
      if (scale::cutOffReached(fakeNow(), 36, 1)) { cutAt = ms; weightAtCut = scale::shotWeightG(); }
    }
    const double flow = predict::flowGPerS(200, 6.0);
    const double expectMs = (C::kPredictRetainG + 35.0) / flow * 1000.0;
    CHECK(cutAt > (long)C::kLockoutMs, "not during the lockout");
    CHECK(cutAt >= expectMs && cutAt <= expectMs + 400, "cut once the prediction reaches target minus offset, after 3 readings 100 ms apart");
    CHECK(weightAtCut >= 35.0f && weightAtCut < 35.0f + flow * 0.4, "the weight shown at the cut is the prediction (it rises for the 3 readings, 0.3 s)");
    CHECK(fakeHeadsUps().empty(), "no heads-ups"); scale::endShot();
  }
  {
    noScale(); uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start); predict::startShot(start);
    bool cut = false;
    for (long ms = 0; ms < (long)C::kLockoutMs - 10; ms += 10) { fakeNow() = start + ms; predict::update(fakeNow(), 255, 0); scale::update(fakeNow()); if (scale::cutOffReached(fakeNow(), 5, 0)) cut = true; }
    CHECK(!cut, "a small target is still not cut during the lockout"); scale::endShot();
  }

  printf("Weighing switched off (the weight tile switch):\n");
  {
    noScale(); settings::fakeActive().weightOn = false;
    CHECK(scale::sourceNow() == ScaleSource::kNone, "no predicted weight");
    fakeLoadCellReset(); fakeLoadCellSample(0);
    CHECK(scale::sourceNow() == ScaleSource::kNone, "and no load cell either, though it answers");
    uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    CHECK(!scale::holding() && scale::trust() == ScaleTrust::kIgnored && strcmp(scale::checkNote(), "weighing switched off") == 0, "no zeroing, no weight stop");
    scale::endShot(); settings::fakeActive().weightOn = true;
    CHECK(scale::sourceNow() == ScaleSource::kLoadCell, "switched on again: the load cell");
  }

  printf("E10, set up: Continue carries on with predicted weight:\n");
  {
    fakeHeadsUps().clear(); fakeLoadCellReset(); fakeBle(false, 0); settings::load();
    uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    long ms = 0; for (; ms < 5000; ms++) { fakeNow() = start + ms; if (ms % 100 == 50) fakeLoadCellSample((ms / 100) % 2 ? 3.0f : 0.0f); scale::update(fakeNow()); }
    CHECK(scale::waitingForContinue(), "E10 waiting");
    CHECK(scale::continueWithoutScale(fakeNow()), "continue accepted");
    CHECK(scale::source() == ScaleSource::kPredict && scale::trust() == ScaleTrust::kTrusted && !scale::holding(), "predicted weight, trusted, pump released");
    predict::startShot(fakeNow());
    bool cut = false;
    for (; ms < 60000 && !cut; ms += 10) { fakeNow() = start + ms; if (ms % 100 == 50) fakeLoadCellSample(99.0f); predict::update(fakeNow(), 255, 0); scale::update(fakeNow()); cut = scale::cutOffReached(fakeNow(), 36, 1); }
    CHECK(cut, "the shot stops on the prediction (the faulty scale's 99 g is ignored)"); scale::endShot();
  }

  printf("A scale that fails mid-shot hands over to predicted weight:\n");
  {
    fakeHeadsUps().clear(); fakeLoadCellReset(); fakeBle(false, 0); fakeLoadCellSample(0); settings::load();
    uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    long ms = 0, pumpAt = -1;
    for (; ms < 15000; ms++) {
      fakeNow() = start + ms;
      if (pumpAt < 0 && !scale::holding()) { pumpAt = ms; predict::startShot(fakeNow()); }
      if (pumpAt >= 0) predict::update(fakeNow(), 255, 0);
      if (ms % 100 == 50) fakeLoadCellSample(pumpAt >= 0 && ms > pumpAt + 3000 ? (ms - pumpAt - 3000) * 0.002f : 0.0f);   // 2 g/s once it starts dripping
      scale::update(fakeNow());
      scale::cutOffReached(fakeNow(), 36, 1);
    }
    CHECK(scale::source() == ScaleSource::kLoadCell && scale::trust() == ScaleTrust::kTrusted, "the load cell is in charge");
    const float scaleNow = scale::weightG();
    fakeLoadCellValid(false);
    fakeNow() = start + ms; predict::update(fakeNow(), 255, 0); scale::update(fakeNow());
    CHECK(!fakeHeadsUps().empty() && fakeHeadsUps()[0] == HeadsUpCode::kLoadCellNotResponding, "H4 for the lost load cell");
    CHECK(scale::source() == ScaleSource::kPredict && scale::trust() == ScaleTrust::kTrusted, "predicted weight takes over, still a weight stop");
    CHECK(near(scale::shotWeightG(), scaleNow, 0.6), "carrying on from the last weight the scale was sure of, not the raw prediction");
    bool cut = false; long cutAt = -1;
    for (ms++; ms < 90000 && !cut; ms += 10) { fakeNow() = start + ms; predict::update(fakeNow(), 255, 0); scale::update(fakeNow()); cut = scale::cutOffReached(fakeNow(), 36, 1); if (cut) cutAt = ms; }
    CHECK(cut && scale::shotWeightG() >= 35.0f, "and stops at the weight"); scale::endShot(); fakeLoadCellValid(true);
  }
  // a spoon left on the scale: after 8 s predicted weight takes over, from the coffee (not the spoon), with what came in those 8 s
  {
    fakeHeadsUps().clear(); fakeLoadCellReset(); fakeBle(false, 0); fakeLoadCellSample(0); settings::load();
    uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start); long pumpAt = -1, spoonAt = -1, overAt = -1; float coffee = 0;
    for (long ms = 0; ms < 40000 && overAt < 0; ms++) {
      fakeNow() = start + ms;
      if (pumpAt < 0 && !scale::holding()) { pumpAt = ms; spoonAt = ms + 9000; predict::startShot(fakeNow()); }
      if (pumpAt >= 0) predict::update(fakeNow(), 255, 0);
      coffee = pumpAt >= 0 && ms > pumpAt + 3000 ? (ms - pumpAt - 3000) * 0.001f : 0.0f;   // 1 g/s
      if (ms % 100 == 50) fakeLoadCellSample(coffee + (spoonAt >= 0 && ms >= spoonAt ? 25.0f : 0.0f));
      scale::update(fakeNow());
      if (scale::source() == ScaleSource::kPredict) overAt = ms;
    }
    CHECK(overAt >= spoonAt + 8000 && overAt <= spoonAt + 8500 && fakeHeadsUps().size() == 1 && fakeHeadsUps()[0] == HeadsUpCode::kScaleNotBelievable, "a spoon left on the scale: H3 after 8 s, and predicted weight takes over");
    CHECK(near(scale::shotWeightG(), coffee, 1.0), "from the coffee that is in the cup by then: not the spoon, and not the weight of 8 s ago"); scale::endShot();
  }
  {
    predict::overrideReadyForTests(false);
    fakeHeadsUps().clear(); fakeLoadCellReset(); fakeBle(false, 0); fakeLoadCellSample(0); settings::load();
    uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    for (long ms = 0; ms < 8000; ms++) { fakeNow() = start + ms; if (ms % 100 == 50) fakeLoadCellSample(0); scale::update(fakeNow()); }
    fakeLoadCellValid(false); fakeNow() += 1; scale::update(fakeNow());
    CHECK(scale::source() == ScaleSource::kLoadCell && scale::trust() == ScaleTrust::kIgnored, "not set up: as before, no weight stop"); scale::endShot(); fakeLoadCellValid(true);
  }

  if (failures) { printf("%d predicted weight check(s) FAILED\n", failures); return 1; }
  printf("All predicted weight checks passed\n");
  return 0;
}
