// Runs the new shot code and a copy of the prototype's loop side by side on random shots and compares them every millisecond.
#include <Arduino.h>
#include <dimmable_light.h>
#include <stdlib.h>
#include <string>
#include "ble_scale.h"
#include "config.h"
#include "pins.h"
#include "pressure.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "valve.h"
namespace settings { Settings& fakeActive(); LiveSettings& fakeLive(); }
void fakeLoadCellValid(bool); void fakeLoadCellReset(); void fakeBle(bool, float);

// ================= the prototype, copied from the old firmware =================
struct Old {
  double currentPressure = 0; int pumppower = 0; int PressureTarget = 9; int pressuresetpoint = 9, PrePressureSetpoint = 3, preinftime = 8, bloomtime = 0; double targetWeight = 36, weightOffset = 4;
  unsigned long DimlastUpdate = 0, LastPressCall = 0, acDetectedTime = 0, elapsedTime = 0, weightReachedTime = 0; int actime = 0, offcount = 0, brightness = 0, callCount = 0;
  bool acDetected = false, shotStarted = false, pumpPowerSetPreinf = false, pumpPowerSetExtraction = false, weightReached = false, relayState = false, scaleChecked = false, scaleFailed = false, scaleConnected = false;
  int weightSource = 0; float scaleWeight = 0;
  static constexpr unsigned long SCALE_SETTLE_MS = 500, SCALE_CHECK_MS = 1000, VALVE_DELAY_MS = 100; static constexpr float SCALE_ZERO_TOL = 1.0;
  int basePump(double s) { if (s <= 3) return 140; if (s <= 4) return 143; if (s <= 5) return 147; if (s <= 6) return 149; if (s <= 7) return 153; if (s <= 8) return 155; if (s <= 9) return 160; if (s <= 10) return 170; return 190; }
  void SetPump(unsigned long now) {
    if (now - DimlastUpdate > 50) { DimlastUpdate = now; callCount++;
      if (callCount >= 4) { callCount = 0; if (currentPressure < PressureTarget - 0.2) { pumppower = constrain(pumppower + 1, 120, 255); } else if (currentPressure > PressureTarget + 0.2) { pumppower = constrain(pumppower - 2, 120, 255); } }
      if (currentPressure > PressureTarget + 0.3) { brightness = 0; } else { brightness = pumppower; } } }
  void GetPressure(unsigned long now, int raw) {
    if (!acDetected || relayState) { currentPressure = 0; return; }
    if (elapsedTime < 500) { currentPressure = 0; return; }
    if (now - LastPressCall >= 50) { LastPressCall = now; currentPressure = (raw * (12 / 4095.0)); currentPressure = round(currentPressure * 100) / 100.0; } }
  void loopPass(unsigned long now, int raw, bool syncLow) {
    GetPressure(now, raw);
    if (syncLow && !acDetected) { acDetectedTime = now; acDetected = true; }
    if (acDetected) {
      if (!shotStarted) { shotStarted = true; preinftime = (bloomtime > 0 && preinftime < 5) ? 8 : preinftime; weightSource = scaleConnected ? 1 : 0; scaleChecked = false; scaleFailed = false; }
      if (!weightReached) {
        elapsedTime = now - acDetectedTime; actime = elapsedTime / 1000;
        if (weightSource != 0 && !scaleChecked && !scaleFailed) { float w = scaleWeight;
          if (weightSource == 1 && !scaleConnected) { scaleFailed = true; }
          else if (elapsedTime >= SCALE_SETTLE_MS) { if (fabsf(w) > SCALE_ZERO_TOL) { scaleFailed = true; } else if (elapsedTime >= SCALE_SETTLE_MS + SCALE_CHECK_MS) { scaleChecked = true; } } }
        if (preinftime > 0 && actime < preinftime) {
          if (currentPressure <= PrePressureSetpoint - 1) { pumppower = 255; brightness = pumppower; pumpPowerSetPreinf = false; }
          else if (!pumpPowerSetPreinf) { PressureTarget = PrePressureSetpoint; pumppower = basePump(PressureTarget); brightness = pumppower; pumpPowerSetPreinf = true; SetPump(now); }
          else SetPump(now); }
        else if (bloomtime > 0 && actime < preinftime + bloomtime) { pumppower = 0; brightness = pumppower; }
        else {
          if (currentPressure < pressuresetpoint - 2) { pumppower = 255; brightness = pumppower; pumpPowerSetExtraction = false; }
          else if (!pumpPowerSetExtraction) { PressureTarget = pressuresetpoint; pumppower = basePump(PressureTarget); brightness = pumppower; pumpPowerSetExtraction = true; SetPump(now); }
          else SetPump(now); }
        float activeWeight = scaleWeight;
        if (scaleChecked && (weightSource == 1) && elapsedTime > 1500 && activeWeight >= targetWeight - weightOffset) { weightReached = true; weightReachedTime = now; pumppower = 0; brightness = pumppower; } }
      if (weightReached && !relayState && now - weightReachedTime >= VALVE_DELAY_MS) { relayState = true; }
      if (syncLow == false) offcount++; else offcount = 0;
      if (offcount >= 100) { acDetected = false; shotStarted = false; pumpPowerSetPreinf = false; pumpPowerSetExtraction = false; offcount = 0; weightReached = false; relayState = false; } } }
};

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)

int main() {
  srand(777);
  settings::load(); pump::begin(); valve::begin(); pressure::begin(); shot::begin(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone);
  long passes = 0, mismatches = 0, shots = 0, weightStops = 0, reachedShots = 0, valvePasses = 0, boostPasses = 0, bloomPasses = 0; bool printed = false, reachedThisShot = false;
  for (int scenario = 0; scenario < 600; scenario++) {
    Old o; Settings& a = settings::fakeActive(); LiveSettings& l = settings::fakeLive();
    int preinfs[] = {0, 3, 5, 8, 12, 20}; int blooms[] = {0, 0, 2, 5, 10};
    o.preinftime = preinfs[rand() % 6]; o.bloomtime = blooms[rand() % 5]; o.pressuresetpoint = 3 + rand() % 11; o.PrePressureSetpoint = 1 + rand() % 9; o.PressureTarget = o.pressuresetpoint;
    o.targetWeight = 15 + rand() % 50; o.weightOffset = rand() % 8;
    l.preinfusionS = o.preinftime; l.bloomS = o.bloomtime; l.extractionPressureBar = o.pressuresetpoint; l.preinfusionPressureBar = o.PrePressureSetpoint;
    a.targetWeightG = (float)o.targetWeight; a.weightOffsetG = (float)o.weightOffset; a.pidOnly = false;
    // fresh new-side state: leave any previous shot, with the pump at the old model's starting value
    pump::begin(); pressure::begin(); valve::begin();
    pinInputs()[pins::kDimmerSync] = 1; for (int i = 0; i < 300; i++) { fakeNow()++; pressure::update(shot::pressureReadable(), fakeNow()); shot::update(fakeNow()); }
    pump::startAt(o.PressureTarget); o.pumppower = pump::power(); fakeBle(false, 0);
    int kind = rand() % 4;      // 0 healthy, 1 bad zero, 2 no scale, 3 scale lost mid-shot
    // Since 2026-12-03 (approved) a Bluetooth shot waits about 2 s for the scale to zero before the
    // pump starts, which the prototype never did, so only shots with no scale are compared now.
    // The weight stop and valve are covered by scale_test and shot_test instead.
    kind = 2;
    int nShots = 1 + rand() % 2; double p = 1 + (rand() % 1000) / 100.0; double w = 0; int raw = 0;
    for (int sh = 0; sh < nShots; sh++) {
      long onMs = 3000 + rand() % 40000, offMs = 500 + rand() % 3000; double flow = 0.5 + (rand() % 40) / 10.0; long flowStart = 2000 + rand() % 12000; long lostAt = 1500 + rand() % 20000;
      bool bleOn = kind != 2; o.scaleConnected = bleOn; shots++; reachedThisShot = false;
      for (long ms = 0; ms < onMs + offMs; ms++) {
        fakeNow()++; unsigned long now = fakeNow(); bool brewOn = ms < onMs;
        // pressure never below 2 bar: E1 (no pressure, a V2-only fault the prototype does not have, limit
        // at most 1.8 bar since 2026-12-02) is tested in shot_test, not compared here
        if (ms % 9 == 0) p += ((rand() % 61) - 30) / 100.0; if (p < 2) p = 2; if (p > 12) p = 12; raw = (int)(p / 12.0 * 4095); analogValues()[pins::kPressureSensor] = raw;
        bool connected = bleOn && !(kind == 3 && ms > lostAt);
        w = (kind == 1 && ms < 2000) ? 2.5 : (ms < flowStart ? 0.0 : (ms - flowStart) * flow / 1000.0);
        float bw = connected ? (float)w : 0.0f; if (!bleOn) bw = 0;
        o.scaleConnected = connected; o.scaleWeight = bw; fakeBle(connected, bw);
        bool syncLow = brewOn && (ms % 10 != 9);                   // the real signal pulses high once every half cycle while the switch is on
        pinInputs()[pins::kDimmerSync] = syncLow ? 0 : 1;
        // new code, in the same order as the real main loop
        scale::update(now); pressure::update(shot::pressureReadable(), now); shot::update(now);
        // the prototype
        o.loopPass(now, raw, syncLow);
        passes++; if (o.weightReached) reachedThisShot = true; if (o.relayState) valvePasses++; if (o.acDetected && o.brightness == 255) boostPasses++; if (o.acDetected && o.brightness == 0 && !o.weightReached && o.bloomtime > 0 && o.actime >= o.preinftime) bloomPasses++;
        bool relayNew = valve::isReleased();
        bool same = fabs(o.currentPressure - pressure::bar()) < 1e-12 && o.relayState == relayNew && o.weightReached == (shot::state() == ShotState::kWeightReached) && o.acDetected == shot::brewSwitchOn();
        if (o.acDetected) same = same && o.brightness == DimHistory::last() && o.pumppower == pump::power() && o.actime == (int)shot::shotSeconds();
        if (!same) { mismatches++; if (!printed) { printed = true; printf("first difference: scenario %d shot %d ms %ld: old brightness %d power %d actime %d ac %d weightReached %d relay %d P %.2f | new brightness %d power %d actime %u on %d state %d relay %d P %.2f\n", scenario, sh, ms, o.brightness, o.pumppower, o.actime, o.acDetected, o.weightReached, o.relayState, o.currentPressure, DimHistory::last(), pump::power(), shot::shotSeconds(), shot::brewSwitchOn(), (int)shot::state(), relayNew, pressure::bar()); } }
        if (o.weightReached && ms > 0 && o.relayState && ms % 1000 == 0) weightStops += 0;
      }
      if (reachedThisShot) reachedShots++;
    }
  }
  CHECK(mismatches == 0, "new shot code identical to the prototype on every pass");
  printf("  %ld shots, %ld loop passes compared, %ld differences\n", shots, passes, mismatches);
  printf("  coverage: %ld shots stopped by weight, %ld passes with the valve released, %ld passes at full pump power, %ld bloom passes\n", reachedShots, valvePasses, boostPasses, bloomPasses);
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "Shot logic matches the prototype\n", failures); return failures ? 1 : 0;
}
