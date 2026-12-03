#include <Arduino.h>
#include <functional>
#include <vector>
#include "config.h"
#include "ble_scale.h"
#include "scale.h"
#include "settings.h"
namespace settings { void fakeSave(const Settings&); Settings& fakeActive(); }
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); int fakeLoadCellTares(); void fakeLoadCellReset();
void fakeBle(bool, float); void fakeBleEvent(ble_scale::Event); int fakeBleTares();
std::vector<HeadsUpCode>& fakeHeadsUps(); std::vector<GoodNews>& fakeGoodNews();
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
namespace C = config;
static uint32_t T0 = 2000000;
struct Result { long cutAtMs = -1; long pumpStartMs = -1; ScaleTrust trust; int heads = 0; HeadsUpCode firstHead = HeadsUpCode::kNone; long trustedAtMs = -1; };
// Runs a load-cell shot. truth(ms since shot start) is the real weight on the scale. Samples arrive every 100 ms.
static Result run(std::function<float(long)> truth, long durationMs, double target = 36, double offset = 1, std::function<void(long)> hook = nullptr) {
  fakeHeadsUps().clear(); fakeLoadCellReset(); fakeBle(false, 0); fakeLoadCellSample(0); settings::load();
  Result r; uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start); bool wasHolding = true;
  for (long ms = 0; ms < durationMs; ms++) {
    fakeNow() = start + ms;
    if (hook) hook(ms);
    if (ms % 100 == 50) fakeLoadCellSample(truth(ms));
    scale::update(fakeNow());
    if (wasHolding && !scale::holding()) { r.pumpStartMs = ms; wasHolding = false; }
    if (r.trustedAtMs < 0 && scale::trust() == ScaleTrust::kTrusted) r.trustedAtMs = ms;
    if (r.cutAtMs < 0 && scale::cutOffReached(fakeNow(), target, offset)) r.cutAtMs = ms;
  }
  scale::endShot(); r.trust = scale::trust(); r.heads = (int)fakeHeadsUps().size(); if (r.heads) r.firstHead = fakeHeadsUps()[0]; return r;
}
int main() {
  settings::load(); fakeLoadCellReset();

  printf("Load cell, normal shot:\n");
  { Result r = run([](long ms) { return ms < 11000 ? 0.0f : (ms - 11000) * 0.0015f; }, 60000);
    CHECK(scale::source() == ScaleSource::kLoadCell, "load cell chosen when Bluetooth is not connected and it is responding");
    CHECK(r.pumpStartMs >= 900 && r.pumpStartMs <= 1300, "hold: pump released about 1 second in (0.4 s settle + 0.5 s stable)");
    CHECK(r.trustedAtMs >= r.pumpStartMs + 2900 && r.trustedAtMs <= r.pumpStartMs + 3300, "trusted after the 3 second zero window");
    CHECK(r.cutAtMs > 0 && r.heads == 0 && r.trust == ScaleTrust::kTrusted, "cut-off reached, no heads-ups, scale still trusted");
    CHECK(r.cutAtMs >= 11000 + 23000 && r.cutAtMs <= 11000 + 23800 + 600, "cut-off when the weight reaches target minus offset (35 g) for 3 readings"); }

  printf("Load cell, hold cannot confirm zero:\n");
  { Result r = run([](long ms) { return (ms / 100) % 2 ? 3.0f : 0.0f; }, 15000);     // keeps jumping 0/3 g
    CHECK(r.pumpStartMs >= C::kHoldTimeoutMs - 5 && r.pumpStartMs <= C::kHoldTimeoutMs + 5, "pump released at the 2.5 second timeout, never left waiting");
    CHECK(r.firstHead == HeadsUpCode::kScaleFailedZeroCheck && r.trust == ScaleTrust::kIgnored && r.cutAtMs < 0, "H2 heads-up, scale ignored, no cut-off"); }

  printf("Load cell, jolt in the zero window:\n");
  { Result r = run([](long ms) { return ms < 3000 ? 0.0f : 4.0f; }, 20000);          // a 4 g step 3 s into the shot (about 2 s after pump start)
    CHECK(r.firstHead == HeadsUpCode::kScaleFailedZeroCheck && r.trust == ScaleTrust::kIgnored, "weight over 2 g inside the zero window: H2, ignored"); }

  printf("Load cell, spikes and implausible readings:\n");
  { Result r = run([](long ms) { return (ms >= 8000 && ms < 8200) ? 40.0f : 0.0f; }, 20000);   // a 2 sample spike once the lockout has passed
    CHECK(r.cutAtMs < 0 && r.heads == 0 && r.trust == ScaleTrust::kTrusted, "a 2 reading spike neither cuts the shot nor fails the scale"); }
  { Result r = run([](long ms) { return ms >= 8000 ? 40.0f : 0.0f; }, 20000);                  // sustained, and plausible by then
    CHECK(r.cutAtMs >= 8000 && r.cutAtMs <= 8400, "3 readings in a row over target do cut the shot (accepted as real)"); }
  { Result r = run([](long ms) { return (ms >= 4400 && ms < 4900) ? 80.0f : 0.0f; }, 20000);   // far above 3 + 10 g/s, for 5 samples
    CHECK(r.firstHead == HeadsUpCode::kScaleNotBelievable && r.trust == ScaleTrust::kIgnored && r.cutAtMs < 0, "reading above the flow limit for 3 readings: H3, ignored"); }
  { Result r = run([](long ms) { return ms < 5000 ? 0.0f : (ms < 7000 ? 20.0f : 10.0f); }, 20000, 90, 1);
    CHECK(r.firstHead == HeadsUpCode::kScaleNotBelievable, "weight falling more than 5 g below its peak: H3"); }
  { Result r = run([](long ms) { return ms < 4500 ? 0.0f : 36.0f; }, 20000);   // weight arrives after the zero window but before the 5 s lockout
    CHECK(r.cutAtMs >= 0 && r.cutAtMs >= (long)C::kLockoutMs + r.pumpStartMs - 20 && r.cutAtMs <= (long)C::kLockoutMs + r.pumpStartMs + 400, "no weight cut-off before the 5 second lockout, then it cuts at once"); }
  { Result r = run([](long) { return 0.0f; }, 20000, 36, 1, [](long ms) { if (ms == 6000) fakeLoadCellValid(false); });
    CHECK(r.firstHead == HeadsUpCode::kLoadCellNotResponding && r.trust == ScaleTrust::kIgnored, "load cell stops responding mid-shot: H4, ignored"); }
  { Result r = run([](long) { return 0.0f; }, 5000, 36, 1, [](long ms) { if (ms == 100) fakeLoadCellValid(false); });
    CHECK(r.firstHead == HeadsUpCode::kLoadCellNotResponding && r.pumpStartMs > 0 && r.pumpStartMs < 300, "load cell fails during the hold: H4, pump released at once"); }

  printf("Bluetooth scale (prototype behaviour):\n");
  { fakeHeadsUps().clear(); fakeLoadCellReset(); fakeBle(true, 0); settings::load(); uint32_t start = T0; T0 += 200000; fakeNow() = start; int bleTares0 = fakeBleTares(); scale::startShot(start);
    CHECK(scale::source() == ScaleSource::kBluetooth && !scale::holding() && fakeBleTares() == bleTares0 + 1, "Bluetooth chosen, no pump hold, scale zeroed at shot start");
    long trustedAt = -1, cutAt = -1;
    for (long ms = 0; ms < 5000; ms++) { fakeNow() = start + ms; fakeBle(true, ms < 3000 ? 0.0f : 40.0f); scale::update(fakeNow());
      if (trustedAt < 0 && scale::trust() == ScaleTrust::kTrusted) trustedAt = ms; if (cutAt < 0 && scale::cutOffReached(fakeNow(), 36, 1)) cutAt = ms; }
    CHECK(trustedAt >= 1500 && trustedAt <= 1502, "zero check passes at 1.5 seconds (0.5 s settle + 1 s hold)");
    CHECK(cutAt >= 3000 && cutAt <= 3002, "cut-off the moment the weight reaches 35 g (a single reading is enough, as before)");
    scale::endShot(); }
  { fakeHeadsUps().clear(); fakeBle(true, 0); settings::load(); uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    for (long ms = 0; ms < 3000; ms++) { fakeNow() = start + ms; fakeBle(true, ms < 600 ? 0.0f : 3.0f); scale::update(fakeNow()); }
    CHECK(scale::trust() == ScaleTrust::kIgnored && fakeHeadsUps().size() == 1 && fakeHeadsUps()[0] == HeadsUpCode::kScaleFailedZeroCheck, "3 g during the zero check: H2, ignored");
    CHECK(!scale::cutOffReached(fakeNow(), 1, 1), "an ignored scale never cuts the shot"); scale::endShot(); }
  { fakeHeadsUps().clear(); fakeBle(true, 0); settings::load(); uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    for (long ms = 0; ms < 3000; ms++) { fakeNow() = start + ms; fakeBle(ms < 800 ? true : false, 0); scale::update(fakeNow()); }
    CHECK(scale::trust() == ScaleTrust::kIgnored && fakeHeadsUps().empty(), "connection lost during the check: ignored, no extra heads-up (H1 comes from the connection event)"); scale::endShot(); }

  printf("No scale, events, display and tare:\n");
  { fakeHeadsUps().clear(); fakeLoadCellReset(); fakeLoadCellValid(false); fakeBle(false, 0); settings::load(); uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    CHECK(scale::source() == ScaleSource::kNone && !scale::holding() && scale::trust() == ScaleTrust::kIgnored, "no scale: none chosen, no hold");
    for (long ms = 0; ms < 20000; ms += 10) { fakeNow() = start + ms; scale::update(fakeNow()); CHECK(!scale::cutOffReached(fakeNow(), 0, 0), "no scale never cuts"); if (failures) break; }
    scale::endShot(); fakeLoadCellValid(true); }
  { fakeGoodNews().clear(); fakeHeadsUps().clear(); fakeBleEvent(ble_scale::Event::kConnected); scale::update(1); fakeBleEvent(ble_scale::Event::kLost); scale::update(2);
    CHECK(fakeGoodNews().size() == 1 && fakeGoodNews()[0] == GoodNews::kBluetoothScaleConnected, "connected event: 2 short beeps (good news)");
    CHECK(fakeHeadsUps().size() == 1 && fakeHeadsUps()[0] == HeadsUpCode::kBluetoothScaleLost, "lost event: heads-up H1"); }
  { fakeLoadCellReset(); fakeLoadCellSample(12.5f); fakeBle(true, 7.0f); CHECK(scale::available() && scale::weightG() == 7.0f, "display: Bluetooth scale wins when connected");
    fakeBle(false, 0); CHECK(scale::available() && scale::weightG() == 12.5f, "display: load cell weight when Bluetooth is off");
    fakeLoadCellValid(false); CHECK(!scale::available() && scale::weightG() == 0.0f, "display: nothing available"); fakeLoadCellValid(true);
    int l0 = fakeLoadCellTares(), b0 = fakeBleTares(); scale::tare(); CHECK(fakeLoadCellTares() == l0 + 1 && fakeBleTares() == b0 + 1, "tare button zeroes both scales"); }

  printf("Calibration:\n");
  { settings::load(); fakeLoadCellReset(); fakeBle(false, 0); fakeNow() = 5000000;
    auto feed = [&](float w, int n) { for (int i = 0; i < n; i++) { fakeNow() += 100; fakeLoadCellSample(w); scale::update(fakeNow()); } };
    CHECK(scale::startCalibration(100.0), "calibration starts"); feed(50.0f, 12);
    CHECK(scale::calibrationState() == scale::CalibrationState::kDone, "done after 10 readings");
    CHECK(fabsf(scale::calibrationFactor() - (-642.9802f * 0.5f)) < 0.01f && fabsf(settings::active().loadCellFactor - scale::calibrationFactor()) < 0.001f, "new factor = old factor x (reading / known weight), and it was stored");
    CHECK(scale::startCalibration(100.0), "can calibrate again"); settings::load(); fakeLoadCellReset(); fakeNow() += 100;
    float sw[] = {50, 52, 50, 50, 50, 50, 50, 50, 50, 50}; for (float x : sw) { fakeNow() += 100; fakeLoadCellSample(x); scale::update(fakeNow()); }
    CHECK(scale::calibrationState() == scale::CalibrationState::kFailed, "readings that do not agree (2 g spread): refused");
    settings::load(); CHECK(scale::startCalibration(100.0), "restarts"); feed(1.0f, 12); CHECK(scale::calibrationState() == scale::CalibrationState::kFailed, "no weight on the scale: refused");
    CHECK(scale::startCalibration(100.0), "restarts"); feed(-50.0f, 12); CHECK(scale::calibrationState() == scale::CalibrationState::kDone && scale::calibrationFactor() > 0, "a negative reading flips the factor's sign, which fixes a wrongly wired cell");
    // the real order: the loop takes nowMs, then the web request starts calibration a few ms later
    settings::load(); fakeLoadCellReset(); CHECK(scale::startCalibration(100.0), "restarts"); scale::update(fakeNow() - 5);
    CHECK(scale::calibrationState() == scale::CalibrationState::kRunning, "a start time a few ms after this pass is not a timeout"); feed(50.0f, 12);
    CHECK(scale::calibrationState() == scale::CalibrationState::kDone, "and it then completes");
    CHECK(!scale::startCalibration(2.0) && !scale::startCalibration(9000.0) && !scale::startCalibration(1500.0), "known weight outside 5 g to 1000 g refused (the load cell is 1 kg)");
    fakeLoadCellValid(false); CHECK(!scale::startCalibration(100.0), "refused when the load cell is not responding"); fakeLoadCellValid(true);
    CHECK(scale::startCalibration(100.0), "starts"); for (int i = 0; i < 80; i++) { fakeNow() += 100; scale::update(fakeNow()); } CHECK(scale::calibrationState() == scale::CalibrationState::kFailed, "no readings arriving: timed out");
    settings::load(); fakeBle(false, 0); fakeNow() += 200000; scale::startShot(fakeNow()); CHECK(!scale::startCalibration(100.0), "refused while a shot is running"); scale::endShot(); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All scale checks passed\n", failures); return failures ? 1 : 0;
}
