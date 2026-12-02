#include <Arduino.h>
#include <dimmable_light.h>
#include "ble_scale.h"
#include "config.h"
#include "faults.h"
#include "pins.h"
#include "pressure.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "valve.h"
namespace settings { Settings& fakeActive(); LiveSettings& fakeLive(); }
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); void fakeLoadCellReset(); void fakeBle(bool, float);
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
namespace C = config;
static uint32_t T = 50000000;
static double g_pressure = 5.0; static float g_weight = 0; static bool g_switchOn = false;
static void setPressure(double bar) { g_pressure = bar; analogValues()[pins::kPressureSensor] = (int)(bar / 12.0 * 4095); }
static void pass() {   // one pass of the real main loop, 1 ms
  fakeNow() = ++T; uint32_t now = fakeNow();
  pinInputs()[pins::kDimmerSync] = (g_switchOn && T % 10 != 9) ? 0 : 1;
  if (T % 100 == 50) fakeLoadCellSample(g_weight);
  scale::update(now); pressure::update(shot::pressureReadable(), now); shot::update(now); faults::update(now);
}
static void run(long ms) { for (long i = 0; i < ms; i++) pass(); }
static void freshShot() { g_switchOn = false; run(300); faults::begin(); settings::load(); fakeLoadCellReset(); fakeBle(false, 0); fakeLoadCellSample(0); g_weight = 0; setPressure(5.0); pump::begin(); pressure::begin(); valve::begin(); }
int main() {
  settings::load(); shot::begin(); pump::begin(); pressure::begin(); valve::begin();

  printf("Load cell shot: hold, then pump, with the shot clock restarting:\n");
  { freshShot(); g_switchOn = true; run(50);
    CHECK(shot::state() == ShotState::kHold && shot::brewSwitchOn(), "brew switch on: state is HOLD");
    CHECK(DimHistory::last() == 0 && pump::power() == 0 && !shot::pressureReadable(), "pump held at zero, pressure not read during the hold");
    run(2000); CHECK(shot::state() != ShotState::kHold, "the hold has ended within 2 seconds");
    CHECK(shot::state() == ShotState::kPreinfusion && shot::shotSeconds() <= 1, "pre-infusion starts and the shot clock was restarted when the pump was released");
    CHECK(DimHistory::last() == 255 || DimHistory::last() == 0 || DimHistory::last() >= 120, "pump running");
    CHECK(scale::trust() == ScaleTrust::kChecking || scale::trust() == ScaleTrust::kTrusted, "scale not ignored"); }

  printf("Load cell shot stopped by weight:\n");
  { freshShot(); g_switchOn = true; long weightStopMs = -1;
    settings::fakeLive().preinfusionS = 0; settings::fakeLive().bloomS = 0; settings::fakeActive().targetWeightG = 36; settings::fakeActive().weightOffsetG = 1;
    for (long ms = 0; ms < 60000; ms++) { g_weight = ms < 9000 ? 0.0f : (ms - 9000) * 0.002f; pass(); if (weightStopMs < 0 && shot::state() == ShotState::kWeightReached) weightStopMs = ms; if (weightStopMs >= 0 && ms > weightStopMs + 150) break; }
    CHECK(weightStopMs > 0 && pump::power() == 0 && DimHistory::last() == 0, "weight reached: pump off");
    CHECK(valve::isReleased(), "valve released 100 ms after the pump stopped");
    CHECK(weightStopMs >= 9000 + 17500 && weightStopMs <= 9000 + 17500 + 1500, "stopped at about 35 g");
    g_switchOn = false; run(200); CHECK(!shot::brewSwitchOn() && shot::state() == ShotState::kIdle && !valve::isReleased(), "brew switch off: idle, valve closed again"); }

  printf("Load cell hold cannot confirm zero:\n");
  { freshShot(); g_switchOn = true; long releasedMs = -1; for (long ms = 0; ms < 5000; ms++) { g_weight = ((ms / 100) % 2) ? 3.0f : 0.0f; pass(); if (releasedMs < 0 && shot::state() != ShotState::kHold) releasedMs = ms; }
    CHECK(releasedMs >= 2490 && releasedMs <= 2510, "shot starts at the 2.5 second timeout, not stuck waiting");
    CHECK(scale::trust() == ScaleTrust::kIgnored && !scale::cutOffReached(fakeNow(), 0, 0), "scale ignored");
    g_switchOn = false; run(200); }

  printf("E1 no pressure:\n");
  { freshShot(); fakeLoadCellValid(false); g_switchOn = true; setPressure(0.2); settings::fakeLive().preinfusionS = 0;
    run(3500); CHECK(!faults::isActive(FaultCode::kNoPressure) && shot::state() != ShotState::kAborted, "no error before 4 seconds");
    run(1000); CHECK(faults::isActive(FaultCode::kNoPressure) && shot::state() == ShotState::kAborted && pump::power() == 0 && DimHistory::last() == 0, "pump at full, pressure under the limit for 4 s: E1, shot aborted, pump off");
    CHECK(!valve::isReleased(), "E1 does not fire the valve");
    g_switchOn = false; run(200); CHECK(!faults::isActive(FaultCode::kNoPressure) && shot::state() == ShotState::kIdle, "E1 clears when the brew switch goes off"); }
  { freshShot(); fakeLoadCellValid(false); g_switchOn = true; setPressure(0.2); settings::fakeLive().preinfusionS = 0; run(3000); setPressure(6.0); run(2000);
    CHECK(!faults::isActive(FaultCode::kNoPressure), "pressure building in time: no error"); g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); g_switchOn = true; setPressure(0.2); settings::fakeLive().preinfusionS = 20; settings::fakeLive().preinfusionPressureBar = 3; run(5000);
    CHECK(faults::isActive(FaultCode::kNoPressure), "pre-infusion also counts (pump at full while pressure builds)"); g_switchOn = false; run(200); }
  // A flush with no portafilter: the shower screen still reads about 1.2 bar (measured on the machine)
  { freshShot(); fakeLoadCellValid(false); g_switchOn = true; setPressure(1.2); settings::fakeLive().preinfusionS = 0; settings::fakeLive().extractionPressureBar = 9;
    run(3500); CHECK(!faults::isActive(FaultCode::kNoPressure), "flush, straight to extraction: no error before 4 s");
    run(1000); CHECK(faults::isActive(FaultCode::kNoPressure) && shot::state() == ShotState::kAborted, "flush at 1.2 bar against a 9 bar target: E1 after 4 s (limit 1.8 bar)"); g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); g_switchOn = true; setPressure(1.2); settings::fakeLive().preinfusionS = 20; settings::fakeLive().preinfusionPressureBar = 3; run(5000);
    CHECK(faults::isActive(FaultCode::kNoPressure), "flush during a 3 bar pre-infusion: E1 (limit 1.5 bar)"); g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); g_switchOn = true; setPressure(0.8); settings::fakeLive().preinfusionS = 20; settings::fakeLive().preinfusionPressureBar = 1; run(8000);
    CHECK(!faults::isActive(FaultCode::kNoPressure) && shot::state() == ShotState::kPreinfusion, "gentle 1 bar pre-infusion holding 0.8 bar: no E1 (limit 0.5 bar)"); g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); g_switchOn = true; setPressure(1.2); settings::fakeLive().preinfusionS = 20; settings::fakeLive().preinfusionPressureBar = 2; run(8000);
    CHECK(!faults::isActive(FaultCode::kNoPressure), "2 bar pre-infusion at 1.2 bar: no E1 (limit 1.0 bar)"); g_switchOn = false; run(200); }

  printf("E2 pressure sensor fault during a shot:\n");
  { freshShot(); fakeLoadCellValid(false); g_switchOn = true; run(1000); faults::raise(FaultCode::kPressureSensor); run(50);
    CHECK(shot::state() == ShotState::kAborted && pump::power() == 0, "E2 active: shot aborted, pump off"); g_switchOn = false; run(200); }

  printf("E8 maximum shot time:\n");
  { freshShot(); fakeLoadCellValid(false); g_switchOn = true; settings::fakeLive().bloomS = 0; setPressure(9.0); long endMs = -1;
    for (long ms = 0; ms < 95000; ms++) { pass(); if (endMs < 0 && shot::state() == ShotState::kAborted) endMs = ms; }
    CHECK(endMs >= 89990 && endMs <= 90010 && faults::isActive(FaultCode::kMaxShotTime), "90 seconds with the brew switch on: E8");
    CHECK(pump::power() == 0 && valve::isReleased(), "E8: pump stopped and the valve releases the pressure");
    g_switchOn = false; run(200); CHECK(!faults::isActive(FaultCode::kMaxShotTime) && !valve::isReleased(), "E8 clears and the valve closes when the switch goes off"); }

  printf("Brew switch off needs a run of passes AND a minimum time:\n");
  { freshShot(); fakeLoadCellValid(false); g_switchOn = true; run(500); pinInputs()[pins::kDimmerSync] = 1; uint32_t base = T;
    for (int i = 0; i < 300; i++) shot::update(base);       // 300 passes inside the same millisecond
    CHECK(shot::brewSwitchOn(), "300 passes in one millisecond do not end the shot");
    for (int i = 0; i < 20; i++) { fakeNow() = ++T; shot::update(fakeNow()); }
    CHECK(!shot::brewSwitchOn(), "after 10 ms (and 100 passes) it does"); }
  { freshShot(); fakeLoadCellValid(false); g_switchOn = true; run(500); int ends = 0; for (int i = 0; i < 5000; i++) { pass(); if (!shot::brewSwitchOn()) ends++; }
    CHECK(ends == 0, "the zero-cross pulses while the switch is on never end the shot"); g_switchOn = false; run(200); }

  printf("PID only mode:\n");
  { freshShot(); fakeLoadCellValid(false); settings::fakeActive().pidOnly = true; g_switchOn = true; run(1000); CHECK(!shot::brewSwitchOn() && shot::state() == ShotState::kIdle, "no shot starts in PID only mode"); settings::fakeActive().pidOnly = false; g_switchOn = false; run(200); }

  printf("Pre-infusion override no longer changes the setting:\n");
  { freshShot(); fakeLoadCellValid(false); settings::fakeLive().preinfusionS = 3; settings::fakeLive().bloomS = 4; g_switchOn = true; setPressure(6.0); run(6000);
    CHECK(shot::state() == ShotState::kPreinfusion, "bloom on and pre-infusion 3 s: still pre-infusion at 6 s (used 8 s)");
    run(5000); CHECK(settings::live().preinfusionS == 3, "the setting is still 3, not rewritten to 8"); g_switchOn = false; run(200); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All shot checks passed\n", failures); return failures ? 1 : 0;
}
