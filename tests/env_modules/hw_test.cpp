#include <Arduino.h>
#include <dimmable_light.h>
#include <stdlib.h>
#include "config.h"
#include "faults.h"
#include "buzzer.h"
#include "pins.h"
#include "pressure.h"
#include "pump.h"
#include "valve.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)

// ---- the prototype's code, copied as it was, for comparison ----
static double o_currentPressure = 0; static int o_PressureTarget = 9, o_pumppower = 0; static unsigned long o_DimlastUpdate = 0; static int o_brightness = 0;
static int o_basePump(double s) { if (s <= 3) return 140; if (s <= 4) return 143; if (s <= 5) return 147; if (s <= 6) return 149; if (s <= 7) return 153; if (s <= 8) return 155; if (s <= 9) return 160; if (s <= 10) return 170; return 190; }
static void o_SetPump(unsigned long now) {
  if (now - o_DimlastUpdate > 50) { o_DimlastUpdate = now; static int callCount = 0; callCount++;
    if (callCount >= 4) { callCount = 0;
      if (o_currentPressure < o_PressureTarget - 0.2) { o_pumppower = constrain(o_pumppower + 1, 120, 255); }
      else if (o_currentPressure > o_PressureTarget + 0.2) { o_pumppower = constrain(o_pumppower - 2, 120, 255); } }
    if (o_currentPressure > o_PressureTarget + 0.3) { o_brightness = 0; } else { o_brightness = o_pumppower; } } }
static double o_lastPress = 0; static unsigned long o_LastPressCall = 0; static bool o_acDetected = false, o_relayState = false; static unsigned long o_elapsed = 0;
static void o_GetPressure(unsigned long now, int raw) {
  if (!o_acDetected || o_relayState) { o_currentPressure = 0; return; }
  if (o_elapsed < 500) { o_currentPressure = 0; return; }
  if (now - o_LastPressCall >= 50) { o_LastPressCall = now; o_currentPressure = (raw * (12 / 4095.0)); o_currentPressure = round(o_currentPressure * 100) / 100.0; } }

int main() {
  srand(12345);
  printf("Valve:\n");
  { const int pin = pins::kValveRelay; valve::begin(); CHECK(pinModes()[pin] == INPUT && !pinLevels().count(pin) && !valve::isReleased(), "at start-up the pin is left alone: no signal, so the relay is off whichever way its jumper is");
    valve::close(); CHECK(pinModes()[pin] == INPUT && !pinLevels().count(pin), "and nothing drives it until the settings are read");
    valve::setOnHigh(false); CHECK(pinModes()[pin] == OUTPUT && pinLevels()[pin] == HIGH && !valve::isReleased(), "jumper on L: off = pin HIGH"); CHECK(pinDrivenAt()[pin] == HIGH, "and HIGH before the pin is made an output: no click at every start");
    valve::release(); CHECK(pinLevels()[pin] == LOW && valve::isReleased(), "released = pin LOW");
    valve::close(); CHECK(pinLevels()[pin] == HIGH && !valve::isReleased(), "closed = pin HIGH");
    valve::setOnHigh(true); CHECK(pinLevels()[pin] == LOW && !valve::isReleased(), "jumper on H (V2.4.8): off = pin LOW");
    valve::release(); CHECK(pinLevels()[pin] == HIGH && valve::isReleased(), "released = pin HIGH");
    valve::setOnHigh(false); CHECK(pinLevels()[pin] == LOW && valve::isReleased(), "the setting changed while it is released: still released"); valve::setOnHigh(true);
    valve::close(); CHECK(pinLevels()[pin] == LOW && !valve::isReleased(), "closed = pin LOW");
    valve::setFitted(false); valve::release(); CHECK(pinLevels()[pin] == LOW && !valve::isReleased(), "not fitted: it stays off that way round too"); valve::setFitted(true);
    pinLevels().erase(pin); valve::begin(); valve::setOnHigh(true); CHECK(pinModes()[pin] == OUTPUT && pinLevels()[pin] == LOW, "a start with the jumper on H: the first signal it ever gets is off"); }

  printf("Pump against the prototype's SetPump (random targets and pressures, 2 million ticks):\n");
  { pump::begin(); long compared = 0, mismatches = 0;
    for (int round_ = 0; round_ < 400; round_++) {
      int target = 3 + rand() % 11; double now0 = round_ * 100000.0;
      o_PressureTarget = target; o_pumppower = o_basePump(target); o_brightness = o_pumppower; o_DimlastUpdate = 0;
      pump::startAt(target); DimHistory::last() = pump::power();
      double p = (rand() % 1300) / 100.0;
      for (int ms = 0; ms < 5000; ms++) {
        unsigned long now = (unsigned long)now0 + ms; if (ms % 7 == 0) p += ((rand() % 41) - 20) / 100.0; if (p < 0) p = 0; if (p > 13) p = 13;
        double rp = round(p * 100) / 100.0; o_currentPressure = rp;
        o_SetPump(now); pump::regulate(rp, now);
        compared++; if (o_brightness != DimHistory::last() || o_pumppower != pump::power()) mismatches++;
        if (o_brightness != DimHistory::last()) { /* brightness only changes when regulate runs, mirror exactly */ }
      } }
    CHECK(mismatches == 0, "pump brightness and stored power identical to the prototype on every tick");
    printf("  %ld ticks compared, %ld differences\n", compared, mismatches); }
  { auto at = [](double target, double bar) { pump::startAt(target); fakeNow() += 100; pump::regulate(bar, fakeNow()); return DimHistory::last(); };   // the overpressure cut
    CHECK(at(9, 9.2) > 0 && at(9, 9.4) == 0, "9 bar: cut above 9.3"); CHECK(at(12, 12.0) > 0, "12 bar: the pump keeps going at the sensor's top, the OPV holds it (Skorch, 2026-12-23)"); pump::stop(); }
  { pump::startAt(9); CHECK(pump::power() == 160 && DimHistory::last() == 160, "startAt applies the table power (9 bar = 160)");
    pump::boost(); CHECK(pump::power() == 255 && DimHistory::last() == 255, "boost is 255");
    pump::stop(); CHECK(pump::power() == 0 && DimHistory::last() == 0, "stop is 0");
    pump::presetPowerFor(5); CHECK(pump::power() == 147 && DimHistory::last() == 0, "preset sets the stored power without applying it");
    CHECK(pump::appliedPower() == 0, "and the power shown (applied) stays 0: the pressure buttons no longer move it between shots");
    pump::startAt(9); CHECK(pump::appliedPower() == 160, "the power shown is the power applied"); pump::stop(); pump::presetPowerFor(5);
    pump::startAt(5); pump::pause(); CHECK(DimHistory::last() == 0 && pump::power() == 147, "pause (Wi-Fi update) drops the dimmer but keeps the stored power"); }

  printf("Pressure against the prototype's GetPressure:\n");
  { pressure::begin(); long compared = 0, mismatches = 0; o_acDetected = true; o_relayState = false;
    for (int t = 0; t < 200000; t++) {
      unsigned long now = 100000 + t; int raw = rand() % 4096; analogValues()[pins::kPressureSensor] = raw;
      o_elapsed = (t % 3000); bool readable = (t % 20000) < 15000; o_acDetected = readable; o_relayState = false; o_elapsed = readable ? ((t % 20000) < 400 ? 100 : 1000) : 0;
      bool newReadable = o_acDetected && !o_relayState && o_elapsed >= 500;
      o_GetPressure(now, raw); pressure::update(newReadable, now);
      compared++; if (fabs(o_currentPressure - pressure::bar()) > 1e-12) mismatches++; }
    CHECK(mismatches == 0, "pressure readings identical to the prototype");
    printf("  %ld readings compared, %ld differences\n", compared, mismatches); }

  printf("Pressure sensor fault (E2), during a shot only:\n");
  { faults::begin(); buzzer::begin(); pressure::begin(); analogValues()[pins::kPressureSensor] = 4095; uint32_t t0 = 5000000;
    // between shots the closed boiler reads up to 12 bar while it heats: never E2
    for (uint32_t t = 0; t < 60000; t++) pressure::update(false, t0 + t);
    CHECK(!faults::isActive(FaultCode::kPressureSensor), "12 bar for a minute between shots: no E2 (normal on a Gaggia Classic)");
    t0 += 60000;
    // a shot where the reading never drops: sensor stuck, or the solenoid did not dump the pressure
    for (uint32_t t = 0; t < 1900; t++) pressure::update(true, t0 + t);
    CHECK(!faults::isActive(FaultCode::kPressureSensor), "in a shot: not raised before 2 seconds");
    for (uint32_t t = 1900; t < 2200; t++) pressure::update(true, t0 + t);
    CHECK(faults::isActive(FaultCode::kPressureSensor), "in a shot: raised after 2 seconds still at the top");
    analogValues()[pins::kPressureSensor] = 800; for (uint32_t t = 2200; t < 3900; t++) pressure::update(true, t0 + t);
    CHECK(faults::isActive(FaultCode::kPressureSensor), "stays raised until the reading has been good for 2 seconds");
    for (uint32_t t = 3900; t < 4400; t++) pressure::update(true, t0 + t);
    CHECK(!faults::isActive(FaultCode::kPressureSensor), "cleared after 2 good seconds");
    // later in the shot (Skorch, 2026-12-23): a 12 bar profile gets there slowly, and the OPV holds it
    analogValues()[pins::kPressureSensor] = 4095; for (uint32_t t = 4400; t < 9500; t++) pressure::update(true, t0 + t);
    CHECK(!faults::isActive(FaultCode::kPressureSensor), "12 bar reached later in a shot, for 5 seconds: not an error");
    pressure::update(false, t0 + 9500); t0 += 9500;
    auto shotFrom = [&](uint32_t topAt, uint32_t untilMs) { pressure::update(false, t0); for (uint32_t t = 1; t < untilMs; t++) { analogValues()[pins::kPressureSensor] = t < topAt ? 1000 : 4095; pressure::update(true, t0 + t); } t0 += untilMs; };
    shotFrom(2800, 4700); CHECK(!faults::isActive(FaultCode::kPressureSensor), "a new shot, at the top after 2.8 seconds: not raised at once..."); shotFrom(2800, 5200); CHECK(faults::isActive(FaultCode::kPressureSensor), "...but after 2 seconds there: a blind basket left in");
    pressure::update(false, t0); CHECK(!faults::isActive(FaultCode::kPressureSensor), "the shot ends: E2 clears at once");
    for (uint32_t t = 1; t < 3000; t++) { analogValues()[pins::kPressureSensor] = 4090 + t % 3; pressure::update(true, t0 + t); } CHECK(faults::isActive(FaultCode::kPressureSensor), "a sensor at its top that reads 4090 to 4092, never quite 4095: E2 as well"); t0 += 3000; pressure::update(false, t0);
    shotFrom(3300, 9000); CHECK(!faults::isActive(FaultCode::kPressureSensor), "at the top after 3.3 seconds: not an error");
    shotFrom(1000, 2000); { for (uint32_t t = 0; t < 200; t++) { analogValues()[pins::kPressureSensor] = 1000; pressure::update(true, t0 + t); } } CHECK(!faults::isActive(FaultCode::kPressureSensor), "a short blip at the start is not one either"); analogValues()[pins::kPressureSensor] = 4095; t0 -= 9500;
    for (uint32_t t = 9500; t < 30000; t++) pressure::update(false, t0 + t);
    CHECK(!faults::isActive(FaultCode::kPressureSensor), "and stays clear between shots at 12 bar"); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All valve, pump and pressure checks passed\n", failures); return failures ? 1 : 0;
}
