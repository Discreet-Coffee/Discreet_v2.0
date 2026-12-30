#include <Arduino.h>
#include <cstring>
#include <functional>
#include <vector>
#include "config.h"
#include "ble_scale.h"
#include "faults.h"
#include "scale.h"
#include "settings.h"
namespace settings { void fakeSave(const Settings&); Settings& fakeActive(); }
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); int fakeLoadCellTares(); void fakeLoadCellReset(); bool fakeLoadCellPouring();
void fakeBle(bool, float); void fakeBleEvent(ble_scale::Event); int fakeBleTares();
std::vector<HeadsUpCode>& fakeHeadsUps(); std::vector<GoodNews>& fakeGoodNews();
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
namespace C = config;
static uint32_t T0 = 2000000;
struct Result { long cutAtMs = -1; long pumpStartMs = -1; ScaleTrust trust; int heads = 0; HeadsUpCode firstHead = HeadsUpCode::kNone; long trustedAtMs = -1; long e10AtMs = -1; };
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
    if (r.e10AtMs < 0 && faults::isActive(FaultCode::kScaleProblem)) r.e10AtMs = ms;
    if (r.cutAtMs < 0 && scale::cutOffReached(fakeNow(), target, offset)) r.cutAtMs = ms;
  }
  scale::endShot(); r.trust = scale::trust(); r.heads = (int)fakeHeadsUps().size(); if (r.heads) r.firstHead = fakeHeadsUps()[0]; return r;
}
int main() {
  settings::load(); fakeLoadCellReset();

  // Rules from 2026-12-03 (scale.h): all checks before the pump; E10 if the scale will not zero.
  printf("Weighing is off:\n");
  { fakeHeadsUps().clear(); fakeLoadCellReset(); fakeBle(false, 0); settings::load(); settings::setWeighWith(ScaleSource::kNone); uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    CHECK(scale::source() == ScaleSource::kNone && !scale::holding() && scale::trust() == ScaleTrust::kIgnored, "no scale: none chosen, no hold, the pump starts at once");
    for (long ms = 0; ms < 20000; ms += 10) { fakeNow() = start + ms; scale::update(fakeNow()); CHECK(!scale::cutOffReached(fakeNow(), 0, 0), "no scale never cuts"); if (failures) break; }
    CHECK(!faults::isActive(FaultCode::kScaleProblem) && fakeHeadsUps().empty(), "no E10 and no heads-up"); scale::endShot(); fakeLoadCellValid(true); }

  printf("Load cell, normal shot:\n");
  { Result r = run([](long ms) { return ms < 11000 ? 0.0f : (ms - 11000) * 0.0015f; }, 60000);
    CHECK(scale::source() == ScaleSource::kLoadCell, "load cell chosen when Bluetooth is not connected");
    CHECK(r.pumpStartMs >= 1500 && r.pumpStartMs <= 1700, "hold: pump released about 1.5 s in (0.4 s settle, tare, then zero for 0.5 s and still 0.5 s later)");
    CHECK(r.trustedAtMs == r.pumpStartMs, "trusted from pump start (no zero window any more)");
    CHECK(r.cutAtMs > 0 && r.heads == 0 && r.e10AtMs < 0 && r.trust == ScaleTrust::kTrusted, "cut-off reached, no heads-ups, no E10");
    CHECK(r.cutAtMs >= 11000 + 23000 && r.cutAtMs <= 11000 + 23800 + 600, "cut-off when the weight reaches target minus offset (35 g) for 3 readings"); }

  printf("Load cell will not zero: E10, the pump waits:\n");
  { Result r = run([](long ms) { return (ms / 100) % 2 ? 3.0f : 0.0f; }, 15000);     // keeps jumping 0/3 g
    CHECK(r.pumpStartMs < 0 && r.heads == 0, "the pump never starts on its own, no heads-up");
    CHECK(r.e10AtMs >= 3100 && r.e10AtMs <= 3300, "E10 after two tries (about 3.2 s)"); }
  { Result r = run([](long ms) { return ms < 1700 ? ((ms / 100) % 2 ? 3.0f : 0.0f) : 0.0f; }, 8000);
    CHECK(r.pumpStartMs > 1800 && r.pumpStartMs < 3200 && r.e10AtMs < 0 && r.trust == ScaleTrust::kTrusted, "settles during the second try: pump starts, no E10"); }

  printf("E10: brew switch off, and continue without the scale:\n");
  { fakeHeadsUps().clear(); fakeLoadCellReset(); fakeBle(false, 0); settings::load(); uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    for (long ms = 0; ms < 5000; ms++) { fakeNow() = start + ms; if (ms % 100 == 50) fakeLoadCellSample((ms / 100) % 2 ? 3.0f : 0.0f); scale::update(fakeNow()); }
    CHECK(faults::isActive(FaultCode::kScaleProblem) && scale::waitingForContinue() && scale::holding(), "E10 active, waiting");
    scale::endShot(); CHECK(!faults::isActive(FaultCode::kScaleProblem) && !scale::waitingForContinue(), "brew switch off clears E10"); }
  { fakeHeadsUps().clear(); fakeLoadCellReset(); fakeBle(false, 0); settings::load(); uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    CHECK(!scale::continueWithoutScale(start), "continue does nothing when nothing is waiting");
    long ms = 0; for (; ms < 5000; ms++) { fakeNow() = start + ms; if (ms % 100 == 50) fakeLoadCellSample((ms / 100) % 2 ? 3.0f : 0.0f); scale::update(fakeNow()); }
    CHECK(scale::continueWithoutScale(fakeNow()), "continue accepted while E10 is waiting");
    CHECK(!scale::holding() && !faults::isActive(FaultCode::kScaleProblem) && scale::trust() == ScaleTrust::kIgnored, "pump released, E10 cleared, no weight stop");
    bool cut = false; for (; ms < 20000; ms++) { fakeNow() = start + ms; if (ms % 100 == 50) fakeLoadCellSample(50.0f); scale::update(fakeNow()); if (scale::cutOffReached(fakeNow(), 36, 1)) cut = true; }
    CHECK(!cut, "and the shot is never cut for weight"); scale::endShot(); }
  { Result r = run([](long) { return 0.0f; }, 5000, 36, 1, [](long ms) { if (ms == 100) fakeLoadCellValid(false); });
    CHECK(r.e10AtMs >= 100 && r.e10AtMs <= 110 && r.pumpStartMs < 0, "the load cell stops answering during the hold: E10 at once, the pump waits"); }

  printf("Once the pump runs: no zero checks, only unbelievable weight:\n");
  { Result r = run([](long ms) { return ms < 2000 ? 0.0f : 6.0f + (ms - 2000) * 0.004f; }, 30000);   // a fast shot: weight soon after the pump starts, 4 g/s
    CHECK(r.heads == 0 && r.trust == ScaleTrust::kTrusted && r.cutAtMs > 0, "weight straight after pump start is fine (no zero window); 4 g/s is believed"); }
  { Result r = run([](long ms) { return ms < 2000 ? 0.0f : (ms - 2000) * 0.012f; }, 10000);          // 12 g/s
    CHECK(r.firstHead == HeadsUpCode::kScaleNotBelievable && r.trust == ScaleTrust::kIgnored && r.cutAtMs < 0, "faster than 8 g/s: H3, weight stop off, no cut"); }
  { Result r = run([](long ms) { return (ms >= 8000 && ms < 8200) ? 40.0f : 0.0f; }, 20000);   // a 2 sample spike once the lockout has passed
    CHECK(r.cutAtMs < 0 && r.heads == 0 && r.trust == ScaleTrust::kTrusted, "a 2 reading spike neither cuts the shot nor fails the scale"); }
  { Result r = run([](long ms) { return ms < 2000 ? 0.0f : ms < 14000 ? fminf(34.0f, (ms - 2000) * 0.004f) : 36.0f; }, 20000);   // 34 g, and from 14 s 36 g
    CHECK(r.cutAtMs >= 14250 && r.cutAtMs <= 14260 && r.heads == 0, "3 readings in a row over target do cut the shot, at the third"); }
  printf("The cup being moved (Skorch, 2026-12-18):\n");
  // coffee from 3 s at 2 g/s (18 g at 12 s, 36 g at 21 s); pushed into place at 12 s: jumps about between 40 and 48 g for 0.6 s
  { Result r = run([](long ms) { return ms < 3000 ? 0.0f : (ms >= 12000 && ms < 12600) ? ((ms / 100) % 2 ? 48.0f : 40.0f) : (ms - 3000) * 0.002f; }, 30000);
    CHECK(r.heads == 0 && r.trust == ScaleTrust::kTrusted, "the cup pushed about for 0.6 s: no H3, the weight stop stays on");
    CHECK(r.cutAtMs >= 20500 && r.cutAtMs <= 21000, "readings over target while it was pushed do not stop the shot; it stops at 35 g as usual"); }
  // the same coffee, then from 13 s the reading jumps between 2 and 6 g (far below the 20 g it had) for 4 s
  { Result r = run([](long ms) { return ms < 3000 ? 0.0f : (ms >= 13000 && ms < 17000) ? ((ms / 100) % 2 ? 6.0f : 2.0f) : (ms - 3000) * 0.002f; }, 20000, 90, 1);
    CHECK(r.firstHead == HeadsUpCode::kScaleNotBelievable, "jumping about for longer than 1.5 s is judged as usual: H3"); }
  { Result r = run([](long ms) { return ms < 2000 ? 0.0f : (ms < 7000 ? (ms - 2000) * 0.004f : 10.0f); }, 20000, 90, 1);   // 20 g at 7 s, then 10 g
    CHECK(r.firstHead == HeadsUpCode::kScaleNotBelievable, "weight falling more than 5 g below its peak: H3"); }
  { Result r = run([](long ms) { return ms < 2000 ? 0.0f : fminf(30.0f, (ms - 2000) * 0.007f); }, 20000, 30, 1);   // 7 g/s: 29 g before the 5 s lockout ends
    CHECK(r.heads == 0 && r.cutAtMs >= r.pumpStartMs + (long)C::kLockoutMs - 20 && r.cutAtMs <= r.pumpStartMs + (long)C::kLockoutMs + 400, "no weight cut-off before the 5 second lockout, then it cuts"); }
  { Result r = run([](long) { return 0.0f; }, 20000, 36, 1, [](long ms) { if (ms == 6000) fakeLoadCellValid(false); });
    CHECK(r.firstHead == HeadsUpCode::kLoadCellNotResponding && r.trust == ScaleTrust::kIgnored && r.e10AtMs < 0, "load cell stops answering mid-shot: H4, weight stop off, the shot carries on"); }

  printf("A hand or a spoon on the scale (2026-12-25):\n");
  // coffee from 3 s at 2 g/s (35 g at 20.5 s). Something comes to rest on the scale and goes away again
  { auto coffee = [](long ms) { return ms < 3000 ? 0.0f : (ms - 3000) * 0.002f; }; bool allRight = true, allQuiet = true;
    for (float grams : {12.0f, 30.0f, 50.0f, 80.0f, 250.0f}) for (long len : {300, 700, 1500, 4000}) for (long at : {7000, 12000, 15500}) {
      Result r = run([&](long ms) { return coffee(ms) + (ms >= at && ms < at + len ? grams : 0.0f); }, 30000);
      if (r.cutAtMs < 20400 || r.cutAtMs > 21000) { allRight = false; printf("   %.0f g for %ld ms at %ld ms: stopped at %ld ms\n", grams, len, at, r.cutAtMs); }
      if (r.heads || r.trust != ScaleTrust::kTrusted) allQuiet = false; }
    CHECK(allRight, "12 to 250 g for up to 4 s, however still: the shot stops at 35 g of coffee as usual, not early"); CHECK(allQuiet, "and no H3: the weight stop stays on"); }
  { Result r = run([](long ms) { return (ms < 3000 ? 0.0f : (ms - 3000) * 0.002f) + (ms >= 18000 && ms < 25000 ? 60.0f : 0.0f); }, 30000);
    CHECK(r.cutAtMs >= 20400 && r.cutAtMs <= 21200, "a hand on the cup while the coffee gets to 35 g: it stops by the pace the coffee had"); }
  { Result r = run([](long ms) { return (ms < 3000 ? 0.0f : (ms - 3000) * 0.002f) + (ms >= 10000 && ms < 13000 ? ((ms / 100) % 2 ? 58.0f : 45.0f) : 0.0f); }, 30000);
    CHECK(r.cutAtMs >= 20400 && r.cutAtMs <= 21000 && r.heads == 0, "a hand that is not still, for 3 s: the same"); }
  { Result r = run([](long ms) { return (ms < 3000 ? 0.0f : (ms - 3000) * 0.002f) + (ms >= 11000 ? 50.0f : 0.0f); }, 40000);
    CHECK(r.cutAtMs < 0 && r.firstHead == HeadsUpCode::kScaleNotBelievable && r.heads == 1 && r.trust == ScaleTrust::kIgnored, "left on the scale for good: H3 and no weight stop, but never a shot stopped by a spoon"); }
  { long h3At = -1; Result r = run([](long ms) { return (ms < 3000 ? 0.0f : (ms - 3000) * 0.002f) + (ms >= 11000 ? 50.0f : 0.0f); }, 40000, 36, 1, [&](long ms) { if (h3At < 0 && !fakeHeadsUps().empty()) h3At = ms; });
    CHECK(h3At >= 11000 + (long)C::kRestMaxMs && h3At <= 11000 + (long)C::kRestMaxMs + 500 && strstr(scale::checkNote(), "not coffee"), "H3 after 8 s, not sooner, and /api/status says why"); }
  // a shaky scale (3 g up or down from one reading to the next, all the way) is not something left on it
  { Result r = run([](long ms) { return ms < 2000 ? 0.0f : (ms < 3000 ? 0.0f : (ms - 3000) * 0.002f) + ((ms / 100) % 3 == 0 ? 3.0f : (ms / 100) % 3 == 1 ? 0.0f : 1.0f); }, 30000);
    CHECK(r.heads == 0 && r.trust == ScaleTrust::kTrusted && r.cutAtMs >= 19000 && r.cutAtMs <= 21500, "a shaky scale: no H3, and it still stops at about the weight"); }
  { Result r = run([](long ms) { return ms < 5000 ? 0.0f : (ms - 5000) * 0.0095f; }, 20000);   // 9.5 g/s from 5 s: 35 g at 8.7 s
    CHECK(r.heads == 0 && r.cutAtMs >= 8700 && r.cutAtMs <= 9000, "a gush with hardly any coffee in the way (9.5 g/s, less than the pump can do): not taken for a hand, and stopped at the weight"); }
  { Result r = run([](long ms) { return ms < 3000 ? 0.0f : (ms - 3000) * 0.002f + (ms >= 12000 ? 3.0f : 0.0f); }, 30000);
    CHECK(r.heads == 0 && r.cutAtMs >= 18900 && r.cutAtMs <= 19500, "a cup that reads 3 g more once it is in the middle: believed, 35 g is 35 g"); }

  printf("The load cell chosen, and it does not answer:\n");
  { fakeHeadsUps().clear(); fakeLoadCellReset(); fakeLoadCellValid(false); fakeBle(false, 0); settings::load(); uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    CHECK(scale::source() == ScaleSource::kLoadCell && scale::holding(), "the choice is kept: pump held");
    for (long ms = 0; ms < 200; ms++) { fakeNow() = start + ms; scale::update(fakeNow()); }
    CHECK(faults::isActive(FaultCode::kScaleProblem), "and E10 straight away"); scale::endShot(); fakeLoadCellValid(true); }

  printf("Bluetooth scale (same rules since 2026-12-03):\n");
  { fakeHeadsUps().clear(); fakeLoadCellReset(); fakeBle(true, 0); settings::load(); settings::setWeighWith(ScaleSource::kBluetooth); uint32_t start = T0; T0 += 200000; fakeNow() = start; int bleTares0 = fakeBleTares(); scale::startShot(start);
    CHECK(scale::source() == ScaleSource::kBluetooth && scale::holding(), "Bluetooth chosen, pump held");
    long releasedAt = -1, cutAt = -1;
    for (long ms = 0; ms < 15000; ms++) { fakeNow() = start + ms; fakeBle(true, ms < 3000 ? 0.0f : ms < 10000 ? fminf(34.0f, (ms - 3000) * 0.006f) : 36.0f); scale::update(fakeNow());   // 34 g, and from 10 s 36 g
      if (releasedAt < 0 && !scale::holding()) releasedAt = ms; if (cutAt < 0 && scale::cutOffReached(fakeNow(), 36, 1)) cutAt = ms; }
    CHECK(fakeBleTares() == bleTares0 + 1, "the Bluetooth scale is zeroed once, after the settle");
    CHECK(releasedAt >= 2000 && releasedAt <= 2400, "pump released about 2.2 s in (0.4 s settle, 0.7 s for the scale to zero, 1 s at zero)");
    CHECK(cutAt >= 10200 && cutAt <= 10300 && fakeHeadsUps().empty(), "cut-off after 3 readings over target, not a single one");
    scale::endShot(); }
  // the link hangs: the scale repeats its last weight, then catches up in one go. 3 g/s from 3 s: 35 g at 14.7 s
  { fakeHeadsUps().clear(); fakeLoadCellReset(); fakeBle(true, 0); settings::load(); settings::setWeighWith(ScaleSource::kBluetooth); uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start); long cutAt = -1; float shown = 0;
    for (long ms = 0; ms < 20000 && cutAt < 0; ms++) { fakeNow() = start + ms; if (!(ms >= 9000 && ms < 11000)) shown = ms < 3000 ? 0.0f : (ms - 3000) * 0.003f; fakeBle(true, shown); scale::update(fakeNow()); if (scale::cutOffReached(fakeNow(), 36, 1)) cutAt = ms; }
    CHECK(cutAt >= 14600 && cutAt <= 15000 && fakeHeadsUps().empty() && scale::trust() == ScaleTrust::kTrusted, "a link that hangs for 2 s and catches up by 6 g at once: that is coffee, no H3, and it stops at the weight"); scale::endShot(); }
  { fakeHeadsUps().clear(); fakeBle(true, 0); settings::load(); settings::setWeighWith(ScaleSource::kBluetooth); uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start); long e10 = -1;
    for (long ms = 0; ms < 8000; ms++) { fakeNow() = start + ms; fakeBle(true, ms < 1000 ? 0.0f : 3.0f); scale::update(fakeNow()); if (e10 < 0 && faults::isActive(FaultCode::kScaleProblem)) e10 = ms; }
    CHECK(e10 >= 4500 && e10 <= 4700 && scale::holding(), "3 g on the Bluetooth scale after zeroing: E10 after two tries (about 4.6 s), pump waits"); scale::endShot(); }
  { fakeHeadsUps().clear(); fakeBle(true, 0); settings::load(); settings::setWeighWith(ScaleSource::kBluetooth); uint32_t start = T0; T0 += 200000; fakeNow() = start; scale::startShot(start);
    for (long ms = 0; ms < 1000; ms++) { fakeNow() = start + ms; fakeBle(ms < 800, 0); scale::update(fakeNow()); }
    CHECK(faults::isActive(FaultCode::kScaleProblem) && scale::holding(), "Bluetooth lost during the hold: E10"); scale::endShot(); }

  printf("The displays are told when a shot is pouring (V2.4.8):\n");
  { settings::setWeighWith(ScaleSource::kLoadCell); fakeLoadCellReset(); fakeBle(false, 0); fakeHeadsUps().clear(); uint32_t t = 900000; auto go = [&](uint32_t ms) { for (uint32_t e = t + ms; t < e;) { t += 20; if (t % 100 == 0) fakeLoadCellSample(0); scale::update(t); } };
    go(500); CHECK(!fakeLoadCellPouring(), "no shot: no"); scale::startShot(t); go(300); CHECK(scale::holding() && !fakeLoadCellPouring(), "the pump waits for the scale: not yet");
    go(3000); CHECK(!scale::holding() && fakeLoadCellPouring(), "the pump runs: yes"); scale::endShot(); go(100); CHECK(!fakeLoadCellPouring(), "the brew switch is off: no"); }

  printf("Events, display and tare:\n");
  { settings::setWeighWith(ScaleSource::kBluetooth); fakeGoodNews().clear(); fakeHeadsUps().clear(); fakeBleEvent(ble_scale::Event::kConnected); scale::update(1); fakeBleEvent(ble_scale::Event::kLost); scale::update(2);
    CHECK(fakeGoodNews().size() == 1 && fakeGoodNews()[0] == GoodNews::kBluetoothScaleConnected, "connected event: good news");
    CHECK(fakeHeadsUps().size() == 1 && fakeHeadsUps()[0] == HeadsUpCode::kBluetoothScaleLost, "lost event: heads-up H1"); }
  { fakeLoadCellReset(); fakeLoadCellSample(12.5f); fakeBle(true, 7.0f); CHECK(scale::available() && scale::weightG() == 7.0f, "display: the Bluetooth scale, when that is chosen"); fakeBle(false, 0); CHECK(!scale::available() && scale::weightG() == 0.0f, "not connected: nothing, though a load cell answers"); fakeBle(true, 7.0f);
    settings::setWeighWith(ScaleSource::kLoadCell); CHECK(scale::available() && scale::weightG() == 12.5f, "display: the load cell, when that is chosen, though Bluetooth is connected");
    CHECK(scale::shownG() == 12.75f && scale::noiseG() > 0, "the displays get the load cell's own steady number (V2.4.8), and how noisy it is");
    settings::setWeighWith(ScaleSource::kBluetooth); CHECK(scale::shownG() == 7.0f, "a Bluetooth scale is shown as it is: it does that itself"); fakeBle(false, 0); settings::setWeighWith(ScaleSource::kLoadCell);
    fakeLoadCellValid(false); CHECK(!scale::available() && scale::weightG() == 0.0f && scale::shownG() == 0.0f && scale::noiseG() == 0.0f, "display: nothing available"); fakeLoadCellValid(true);
    int l0 = fakeLoadCellTares(), b0 = fakeBleTares(); scale::tare(); CHECK(fakeLoadCellTares() == l0 + 1 && fakeBleTares() == b0, "tare button zeroes the one that is chosen"); }

  printf("Not chosen yet (a new machine):\n");
  { settings::load(); settings::setWeighWith(ScaleSource::kNotChosen); fakeLoadCellReset(); fakeLoadCellValid(false); scale::update(3); CHECK(scale::sourceNow() == ScaleSource::kNone && settings::active().weighWith == ScaleSource::kNotChosen, "no load cell: weighs with nothing");
    fakeLoadCellValid(true); scale::update(4); CHECK(settings::active().weighWith == ScaleSource::kLoadCell && scale::sourceNow() == ScaleSource::kLoadCell, "a load cell answers: it is chosen, and saved");
    for (ScaleSource w : {ScaleSource::kNone, ScaleSource::kPredict, ScaleSource::kBluetooth}) { settings::setWeighWith(w); scale::update(5); CHECK(settings::active().weighWith == w, "once the user has chosen, it never changes by itself"); }
    settings::load(); }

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
