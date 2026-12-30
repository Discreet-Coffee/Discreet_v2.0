#include <Arduino.h>
#include <dimmable_light.h>
#include <vector>
#include "ble_scale.h"
#include "config.h"
#include "faults.h"
#include "pins.h"
#include "pressure.h"
#include "profile.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "valve.h"
namespace settings { Settings& fakeActive(); LiveSettings& fakeLive(); }
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); void fakeLoadCellReset(); void fakeBle(bool, float);
void fakeProfile(const profile::Profile* p);
std::vector<HeadsUpCode>& fakeHeadsUps(); std::vector<GoodNews>& fakeGoodNews();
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
  scale::update(now); pressure::update(shot::pressureReadable(), now); shot::update(now);
}
static void run(long ms) { for (long i = 0; i < ms; i++) pass(); }
static void freshShot() { g_switchOn = false; run(300); faults::begin(); settings::load(); fakeLoadCellReset(); fakeBle(false, 0); fakeLoadCellSample(0); g_weight = 0; setPressure(5.0); pump::begin(); pressure::begin(); valve::begin(); }
int main() {
  settings::load(); shot::begin(); pump::begin(); pressure::begin(); valve::begin();

  printf("Start-up with the brew switch on (V2.3.17):\n");
  { auto h9 = []() { int n = 0; for (HeadsUpCode c : fakeHeadsUps()) if (c == HeadsUpCode::kBrewSwitchOnAtStart) n++; return n; };
    fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; fakeHeadsUps().clear(); run(500); CHECK(!shot::brewSwitchOn() && DimHistory::last() == 0 && h9() == 0, "nothing starts");
    run(120000); CHECK(!shot::brewSwitchOn() && DimHistory::last() == 0 && h9() == 1, "however long: no pump, and H9 once");
    shot::setFlushMode(true); run(500); CHECK(!shot::flushing() && DimHistory::last() == 0, "nor does FLUSH start it"); shot::setFlushMode(false);
    g_switchOn = false; run(200); CHECK(!shot::brewSwitchOn(), "switch off"); g_switchOn = true; run(50); CHECK(shot::brewSwitchOn() && shot::state() == ShotState::kPreinfusion && DimHistory::last() > 0, "and on: a normal shot");
    g_switchOn = false; run(200); shot::begin(); fakeHeadsUps().clear(); run(150); g_switchOn = true; run(50); CHECK(shot::brewSwitchOn() && h9() == 0, "started with it off: ready 0.15 s later, nothing said"); g_switchOn = false; run(200);
    shot::begin(); pump::stop(); settings::fakeActive().pidOnly = true; g_switchOn = true; run(3000); CHECK(h9() == 1 && !shot::brewSwitchOn() && DimHistory::last() == 0, "PID only: H9 too, and no pump until the switch has been off once"); g_switchOn = false; run(200); CHECK(DimHistory::last() == 255, "then it is ready at full power");
    settings::fakeActive().pidOnly = false; run(50); fakeLoadCellValid(true); }

  printf("Brew switch on while steam is on (V2.4.2):\n");
  { static bool steamOn; steamOn = true; shot::setSteamCheck([]() { return steamOn; }); freshShot(); fakeGoodNews().clear(); g_switchOn = true; run(5000);
    CHECK(shot::brewSwitchOn() && shot::heldForSteam() && DimHistory::last() == 0 && pump::power() == 0 && !shot::pressureReadable() && shot::shotSeconds() == 0, "the pump stays off"); CHECK(valve::isReleased(), "and the relay keeps the group valve shut: no steam out of the group");
    CHECK(fakeGoodNews().size() == 1 && fakeGoodNews()[0] == GoodNews::kSteamHoldsPump && beepFor(fakeGoodNews()[0]) == Beep::kLook && !faults::isActive(FaultCode::kNoPressure), "said once, two short beeps, and no error");
    steamOn = false; run(5000); CHECK(shot::heldForSteam() && DimHistory::last() == 0, "steam switched off with the brew switch still on: the pump does not start by itself");
    g_switchOn = false; run(200); CHECK(!shot::heldForSteam() && !shot::brewSwitchOn() && shot::state() == ShotState::kIdle && !shot::tuneAskPending(), "switch off: over"); CHECK(!valve::isReleased(), "the relay is back to normal");
    setPressure(1.0); g_switchOn = true; run(2500); CHECK(!shot::heldForSteam() && shot::state() == ShotState::kPreinfusion && DimHistory::last() > 0, "and on again: a normal shot"); steamOn = true; run(1000); CHECK(!shot::heldForSteam() && shot::state() != ShotState::kAborted && shot::shotSeconds() >= 1, "STEAM tapped during a shot: the shot runs on"); g_switchOn = false; run(200);
    freshShot(); g_switchOn = true; run(20000); CHECK(shot::heldForSteam(), "held for 20 s"); steamOn = false; shot::setFlushMode(true); run(50); CHECK(shot::flushing() && !shot::heldForSteam() && !valve::isReleased() && DimHistory::last() > 0, "FLUSH (which switches steam off, control.cpp): the pump runs, the switch is on already"); g_switchOn = false; run(200); shot::setFlushMode(false);
    freshShot(); steamOn = true; settings::fakeActive().pidOnly = true; run(100); g_switchOn = true; run(1000); CHECK(DimHistory::last() == 255 && !shot::heldForSteam(), "PID only: the switch works the pump by itself, as on a standard machine"); g_switchOn = false; run(200); settings::fakeActive().pidOnly = false; run(50); shot::setSteamCheck(nullptr); }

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
    CHECK(releasedMs < 0 && shot::state() == ShotState::kHold && pump::power() == 0, "pump stays off while the scale cannot be zeroed");
    CHECK(!shot::pressureReadable() && !faults::isActive(FaultCode::kNoPressure), "no E1 while waiting");
    CHECK(faults::isActive(FaultCode::kScaleProblem) && scale::waitingForContinue(), "E10 raised, waiting for continue");
    g_switchOn = false; run(200); CHECK(!faults::isActive(FaultCode::kScaleProblem) && shot::state() == ShotState::kIdle, "brew switch off: E10 cleared, idle"); }
  { freshShot(); g_switchOn = true; for (long ms = 0; ms < 5000; ms++) { g_weight = ((ms / 100) % 2) ? 3.0f : 0.0f; pass(); }
    scale::continueWithoutScale(fakeNow()); run(100);
    CHECK(shot::state() != ShotState::kHold && shot::shotSeconds() == 0 && !faults::isActive(FaultCode::kScaleProblem), "continue: the pump starts and the shot clock starts from 0");
    run(91000); CHECK(shot::state() == ShotState::kAborted && faults::isActive(FaultCode::kMaxShotTime), "no weight stop, so the 90 s limit (counted from pump start) ends it");
    g_switchOn = false; run(200); }

  printf("Flush mode:\n");
  { freshShot(); shot::setFlushMode(true); g_switchOn = true; setPressure(0.9); run(50);
    CHECK(shot::state() == ShotState::kExtraction && !scale::holding() && DimHistory::last() > 0, "the pump starts at once: no scale hold");
    run(100000);
    CHECK(shot::brewSwitchOn() && DimHistory::last() > 0 && !faults::isActive(FaultCode::kNoPressure) && !faults::isActive(FaultCode::kMaxShotTime), "100 s with no pressure: still pumping, no E1, no E8");
    shot::setFlushMode(false); run(50); CHECK(DimHistory::last() == 0 && pump::power() == 0, "stopping flush mode mid-flush stops the pump");
    g_switchOn = false; run(200); CHECK(!shot::brewSwitchOn(), "brew switch off ends it");
    g_switchOn = true; run(50); CHECK(shot::state() == ShotState::kHold, "flush mode off: the next shot is a normal one (scale hold)"); g_switchOn = false; run(200); }

  printf("FLUSH tapped, but the brew switch got there first (V2.3.15):\n");
  { freshShot(); g_switchOn = true; setPressure(0.9); run(1000); CHECK(shot::state() == ShotState::kHold && !shot::flushing(), "it started as a shot, zeroing the scale");
    shot::setFlushMode(true); run(50); CHECK(shot::flushing() && shot::state() == ShotState::kExtraction && !scale::holding() && DimHistory::last() > 0 && shot::shotSeconds() == 0, "FLUSH arrives: it is a flush, the pump on, counting from 0");
    run(100000); CHECK(DimHistory::last() > 0 && !faults::isActive(FaultCode::kNoPressure) && !faults::isActive(FaultCode::kMaxShotTime), "a real flush: no E1, no 90 s limit");
    shot::setFlushMode(false); run(50); CHECK(DimHistory::last() == 0, "and STOP stops it"); g_switchOn = false; run(200); CHECK(!shot::flushing(), "over"); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; setPressure(0.9); run(2000); CHECK(shot::state() == ShotState::kPreinfusion, "already pumping");
    shot::setFlushMode(true); run(50); CHECK(shot::flushing(), "still becomes a flush"); shot::setFlushMode(false); g_switchOn = false; run(200); }
  { freshShot(); g_switchOn = true; setPressure(5.0); run(6000); shot::setFlushMode(true); run(500); CHECK(!shot::flushing() && shot::state() != ShotState::kIdle, "over 5 s into a shot: the shot carries on");
    g_switchOn = false; run(200); g_switchOn = true; run(50); CHECK(shot::flushing(), "and the next one is a flush"); g_switchOn = false; run(200); shot::setFlushMode(false); }
  { freshShot(); shot::setFlushMode(true); run(20); shot::setFlushMode(false); g_switchOn = true; run(50); CHECK(!shot::flushing() && shot::state() == ShotState::kHold, "on and off again before the switch: a normal shot"); g_switchOn = false; run(200); fakeLoadCellValid(true); }

  printf("E1 no pressure:\n");
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; setPressure(0.2); settings::fakeLive().preinfusionS = 0;
    run(3500); CHECK(!faults::isActive(FaultCode::kNoPressure) && shot::state() != ShotState::kAborted, "no error before 4 seconds");
    run(1000); CHECK(faults::isActive(FaultCode::kNoPressure) && shot::state() == ShotState::kAborted && pump::power() == 0 && DimHistory::last() == 0, "pump at full, pressure under the limit for 4 s: E1, shot aborted, pump off");
    CHECK(!valve::isReleased(), "E1 does not fire the valve");
    g_switchOn = false; run(200); CHECK(!faults::isActive(FaultCode::kNoPressure) && shot::state() == ShotState::kIdle, "E1 clears when the brew switch goes off"); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; setPressure(0.2); settings::fakeLive().preinfusionS = 0; run(3000); setPressure(6.0); run(2000);
    CHECK(!faults::isActive(FaultCode::kNoPressure), "pressure building in time: no error"); g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; setPressure(0.2); settings::fakeLive().preinfusionS = 20; settings::fakeLive().preinfusionPressureBar = 3; run(5000);
    CHECK(faults::isActive(FaultCode::kNoPressure), "pre-infusion also counts (pump at full while pressure builds)"); g_switchOn = false; run(200); }
  // A flush with no portafilter: the shower screen still reads about 1.2 bar (measured on the machine)
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; setPressure(1.2); settings::fakeLive().preinfusionS = 0; settings::fakeLive().extractionPressureBar = 9;
    run(3500); CHECK(!faults::isActive(FaultCode::kNoPressure), "flush, straight to extraction: no error before 4 s");
    run(1000); CHECK(faults::isActive(FaultCode::kNoPressure) && shot::state() == ShotState::kAborted, "flush at 1.2 bar against a 9 bar target: E1 after 4 s (limit 1.8 bar)"); g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; setPressure(1.2); settings::fakeLive().preinfusionS = 20; settings::fakeLive().preinfusionPressureBar = 3; run(5000);
    CHECK(faults::isActive(FaultCode::kNoPressure), "flush during a 3 bar pre-infusion: E1 (limit 1.5 bar)"); g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; setPressure(0.8); settings::fakeLive().preinfusionS = 20; settings::fakeLive().preinfusionPressureBar = 1; run(8000);
    CHECK(!faults::isActive(FaultCode::kNoPressure) && shot::state() == ShotState::kPreinfusion, "gentle 1 bar pre-infusion holding 0.8 bar: no E1 (limit 0.5 bar)"); g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; setPressure(1.2); settings::fakeLive().preinfusionS = 20; settings::fakeLive().preinfusionPressureBar = 2; run(8000);
    CHECK(!faults::isActive(FaultCode::kNoPressure), "2 bar pre-infusion at 1.2 bar: no E1 (limit 1.0 bar)"); g_switchOn = false; run(200); }

  printf("E2 pressure sensor fault during a shot:\n");
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; run(1000); faults::raise(FaultCode::kPressureSensor); run(50);
    CHECK(shot::state() == ShotState::kAborted && pump::power() == 0, "E2 active: shot aborted, pump off"); g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); shot::setFlushMode(true); g_switchOn = true; setPressure(5.0); run(700); CHECK(shot::flushing() && DimHistory::last() > 0, "a flush is running");
    setPressure(12.0); run(1000); CHECK(!faults::isActive(FaultCode::kPressureSensor), "at the top of the sensor for a second: no E2 yet"); CHECK(DimHistory::last() == 0, "but the pump is cut already, well over its 9 bar");
    run(1500); CHECK(faults::isActive(FaultCode::kPressureSensor) && shot::state() == ShotState::kAborted, "a flush into a blind basket: E2 stops it, as it stops a shot");
    setPressure(0.5); run(60000); CHECK(DimHistory::last() == 0 && pump::power() == 0, "and the pump stays off for as long as the brew switch is on"); g_switchOn = false; run(200); shot::setFlushMode(false); fakeLoadCellValid(true); }

  printf("A test run (the pump test, the OPV check): the shot code stops it whatever the test does:\n");
  { static bool on; static int ended; on = true; ended = 0; static const shot::TestRunner stuck = {[]() { return on; }, [](uint32_t) {}, [](uint32_t) { pump::runAt(200); }, []() { ended++; }, []() -> uint32_t { return 5000; }, []() { return false; }};
    shot::addTestRunner(&stuck); freshShot(); setPressure(1.0); g_switchOn = true; run(4900); CHECK(shot::testRunning() && DimHistory::last() == 200, "a test that never ends, 4.9 s in: pumping");
    run(200); CHECK(faults::isActive(FaultCode::kMaxShotTime) && DimHistory::last() == 0, "its own time limit, 5 s: E8, pump off"); run(20000); CHECK(DimHistory::last() == 0, "and off it stays"); g_switchOn = false; run(200); CHECK(ended == 1 && !faults::isActive(FaultCode::kMaxShotTime), "the test is told, once");
    freshShot(); setPressure(12.0); g_switchOn = true; run(3000); CHECK(faults::isActive(FaultCode::kPressureSensor) && DimHistory::last() == 0 && shot::state() == ShotState::kAborted, "12 bar from the start: E2 stops a test run too"); g_switchOn = false; run(200); on = false; }

  printf("The pump keeps its last power when a shot ends, so whatever waits next has to switch it off:\n");
  { auto leftOn = []() { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); setPressure(2.9); g_switchOn = true; run(3000); g_switchOn = false; run(200); CHECK(DimHistory::last() > 0 && !shot::brewSwitchOn(), "(left on by the shot before)"); };
    leftOn(); fakeLoadCellValid(true); settings::setWeighWith(ScaleSource::kLoadCell); g_switchOn = true; run(100); CHECK(shot::state() == ShotState::kHold && DimHistory::last() == 0, "zeroing the scale: pump off"); g_switchOn = false; run(200);
    leftOn(); shot::setWaterCheck([]() { return true; }); T += 60000; g_switchOn = true; run(100); CHECK(shot::tankAsk() && DimHistory::last() == 0, "a question before the shot: pump off"); g_switchOn = false; run(200); shot::cancelForTank(); shot::setWaterCheck(nullptr);
    leftOn(); shot::setSteamCheck([]() { return true; }); g_switchOn = true; run(100); CHECK(shot::heldForSteam() && DimHistory::last() == 0, "steam on: pump off"); g_switchOn = false; run(200); shot::setSteamCheck(nullptr); fakeLoadCellValid(true); }

  printf("E8 maximum shot time:\n");
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; settings::fakeLive().bloomS = 0; setPressure(9.0); long endMs = -1;
    for (long ms = 0; ms < 95000; ms++) { pass(); if (endMs < 0 && shot::state() == ShotState::kAborted) endMs = ms; }
    CHECK(endMs >= 89990 && endMs <= 90010 && faults::isActive(FaultCode::kMaxShotTime), "90 seconds with the brew switch on: E8");
    CHECK(pump::power() == 0 && valve::isReleased(), "E8: pump stopped and the valve releases the pressure");
    g_switchOn = false; run(200); CHECK(!faults::isActive(FaultCode::kMaxShotTime) && !valve::isReleased(), "E8 clears and the valve closes when the switch goes off"); }

  printf("Brew switch off needs a run of passes AND a minimum time:\n");
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; run(500); pinInputs()[pins::kDimmerSync] = 1; uint32_t base = T;
    for (int i = 0; i < 300; i++) shot::update(base);       // 300 passes inside the same millisecond
    CHECK(shot::brewSwitchOn(), "300 passes in one millisecond do not end the shot");
    for (int i = 0; i < 20; i++) { fakeNow() = ++T; shot::update(fakeNow()); }
    CHECK(!shot::brewSwitchOn(), "after 10 ms (and 100 passes) it does"); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); g_switchOn = true; run(500); int ends = 0; for (int i = 0; i < 5000; i++) { pass(); if (!shot::brewSwitchOn()) ends++; }
    CHECK(ends == 0, "the zero-cross pulses while the switch is on never end the shot"); g_switchOn = false; run(200); }

  printf("PID only mode:\n");
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); settings::fakeActive().pidOnly = true; g_switchOn = true; run(1000); CHECK(!shot::brewSwitchOn() && shot::state() == ShotState::kIdle, "no shot starts in PID only mode");
    CHECK(DimHistory::last() == 255, "the pump has full power, so the brew switch works it as on a standard machine (Skorch, 2026-12-23)"); pump::offNow(); run(5); CHECK(DimHistory::last() == 255, "and gets it back after the loop guard cut it");
    g_switchOn = false; run(200); settings::fakeActive().pidOnly = false; run(5); CHECK(DimHistory::last() == 0, "PID only off again: the pump stops, and shots have it back"); g_switchOn = true; run(100); CHECK(shot::brewSwitchOn(), "a normal shot"); g_switchOn = false; run(200); }

  printf("Pre-infusion override no longer changes the setting:\n");
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); settings::fakeLive().preinfusionS = 3; settings::fakeLive().bloomS = 4; g_switchOn = true; setPressure(6.0); run(6000);
    CHECK(shot::state() == ShotState::kPreinfusion, "bloom on and pre-infusion 3 s: still pre-infusion at 6 s (used 8 s)");
    run(5000); CHECK(settings::live().preinfusionS == 3, "the setting is still 3, not rewritten to 8"); g_switchOn = false; run(200); }

  // ---------------------------------------------------------------- profiles
  static profile::Profile P;
  auto start = [](std::initializer_list<profile::Step> steps, float stopG, bool rampDown) {
    memset(&P, 0, sizeof(P)); strcpy(P.name, "Test"); P.temperatureC = 93; P.stopAtWeightG = stopG; P.rampDownAtWeight = rampDown;
    for (const profile::Step& s : steps) P.steps[P.stepCount++] = s;
    fakeProfile(&P); };
  auto pressureStep = [](float bar, int seconds, bool ramp, float untilBar, float untilG) {
    profile::Step s; memset(&s, 0, sizeof(s)); s.pressureBar = bar; s.seconds = seconds; s.ramp = ramp; s.untilPressureBar = untilBar; s.untilWeightG = untilG; return s; };
  auto pumpOffStep = [](int seconds) { profile::Step s; memset(&s, 0, sizeof(s)); s.pumpOff = true; s.seconds = seconds; return s; };

  printf("Profile: steps follow each other by time, then the last one holds:\n");
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); start({pressureStep(3, 4, false, 0, 0), pumpOffStep(3), pressureStep(9, 5, false, 0, 0)}, 0, false);
    setPressure(3.0); g_switchOn = true; run(2000);
    CHECK(shot::usingProfile() && shot::profileStep() == 1 && shot::profileStepCount() == 3 && shot::profileTargetBar() == 3 && shot::state() == ShotState::kExtraction, "2 s: step 1, aiming for 3 bar");
    CHECK(pump::targetBar() == 3 && DimHistory::last() > 0, "the pump works towards 3 bar");
    run(3000); CHECK(shot::profileStep() == 2 && shot::state() == ShotState::kBloom && shot::profileTargetBar() == 0 && DimHistory::last() == 0, "5 s: step 2, pump off");
    run(3000); CHECK(shot::profileStep() == 3 && shot::profileTargetBar() == 9 && pump::targetBar() == 9, "8 s: step 3, aiming for 9 bar");
    run(10000); CHECK(shot::profileStep() == 3 && shot::profileTargetBar() == 9 && shot::state() == ShotState::kExtraction && !faults::isActive(FaultCode::kNoPressure), "18 s: the last step holds (no weight stop in this profile)");
    g_switchOn = false; run(200); CHECK(!shot::usingProfile() && shot::profileStep() == 0, "brew switch off: back to idle"); }

  printf("Profile: a step can end early when the pressure is reached:\n");
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); start({pressureStep(3, 10, false, 3, 0), pressureStep(9, 10, false, 0, 0)}, 0, false);
    setPressure(1.5); g_switchOn = true; run(2000); CHECK(shot::profileStep() == 1, "1.5 bar: still step 1");
    setPressure(3.2); run(100); CHECK(shot::profileStep() == 2 && shot::profileTargetBar() == 9, "3.2 bar: step 2 straight away (not after 10 s)");
    g_switchOn = false; run(200); }

  printf("Profile: ramps:\n");
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); start({pressureStep(9, 2, false, 0, 0), pressureStep(6, 4, true, 0, 0)}, 0, false);
    setPressure(9.0); g_switchOn = true; run(4000);
    CHECK(shot::profileStep() == 2 && fabs(shot::profileTargetBar() - 7.5) < 0.05 && fabs(pump::targetBar() - 7.5) < 0.05, "halfway down a 9 to 6 bar ramp the target is 7.5 bar");
    run(2500); CHECK(shot::profileTargetBar() == 6, "after the ramp it holds 6 bar"); g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); start({pressureStep(9, 4, true, 0, 0)}, 0, false);
    setPressure(5.0); g_switchOn = true; run(2000); CHECK(fabs(shot::profileTargetBar() - 4.5) < 0.05, "a first step ramps up from 0 bar (4.5 bar at the halfway point)");
    g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); start({pressureStep(9, 2, true, 0, 0), pressureStep(6, 4, true, 0, 0)}, 0, false);
    setPressure(9.0); g_switchOn = true; run(4000);
    CHECK(shot::profileStep() == 2 && fabs(shot::profileTargetBar() - 7.5) < 0.05, "a ramp that runs its full time hands on its own pressure: 9 to 6 bar, 7.5 at the halfway point (unchanged)");
    g_switchOn = false; run(200); }

  printf("Profile: a ramp cut short carries on from where it got to (2026-12-03):\n");
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone);
    start({pressureStep(3, 2, false, 0, 0), pressureStep(9, 10, true, 6, 0), pressureStep(4, 4, true, 0, 0)}, 0, false);
    setPressure(3.0); g_switchOn = true; run(2000); setPressure(5.0); run(5000);
    CHECK(shot::profileStep() == 2 && fabs(shot::profileTargetBar() - 6.0) < 0.05, "5 s into a 3 to 9 bar ramp over 10 s the target is 6 bar");
    setPressure(6.1); run(100);
    CHECK(shot::profileStep() == 3 && fabs(shot::profileTargetBar() - 6.0) < 0.15, "it ends early at 6 bar, and the next ramp starts from 6 bar, not 9 (no jump)");
    run(1900); CHECK(fabs(shot::profileTargetBar() - 5.0) < 0.1, "halfway down to 4 bar the target is 5 bar (it was 6.5 when the ramp started from 9)");
    g_switchOn = false; run(200); }

  printf("Profile: the safety checks still apply:\n");
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); start({pressureStep(9, 30, false, 0, 0)}, 0, false);
    setPressure(0.2); g_switchOn = true; run(5000); CHECK(faults::isActive(FaultCode::kNoPressure) && shot::state() == ShotState::kAborted && pump::power() == 0, "no pressure while aiming for 9 bar: E1");
    g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); start({pumpOffStep(20)}, 0, false);
    setPressure(0.0); g_switchOn = true; run(10000); CHECK(!faults::isActive(FaultCode::kNoPressure) && shot::state() == ShotState::kBloom, "a pump-off step with no pressure: no E1");
    g_switchOn = false; run(200); }
  { freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); start({pressureStep(9, 30, false, 0, 0)}, 0, false);
    setPressure(9.6); g_switchOn = true; run(1000); CHECK(DimHistory::last() == 0, "above the target plus 0.3 bar: the pump is cut, as in Classic");
    g_switchOn = false; run(200); }
  { static profile::Profile other; freshShot(); fakeLoadCellValid(false); settings::setWeighWith(ScaleSource::kNone); start({pressureStep(3, 10, false, 0, 0), pressureStep(9, 10, false, 0, 0)}, 0, false);
    setPressure(3.0); g_switchOn = true; run(1000);
    memset(&other, 0, sizeof(other)); other.stepCount = 1; other.steps[0] = pumpOffStep(5); fakeProfile(&other);
    run(1000); CHECK(shot::profileStepCount() == 2 && shot::profileTargetBar() == 3, "selecting another profile mid-shot does not change the running shot");
    g_switchOn = false; run(200); }

  printf("Profile: early end on weight, and the profile's own weight stop:\n");
  { freshShot(); start({pressureStep(9, 60, false, 0, 10), pressureStep(6, 60, false, 0, 0)}, 0, false);
    g_switchOn = true; int stepAt12 = 0, stepAt16 = 0;
    for (long ms = 0; ms < 17000; ms++) { g_weight = ms < 9000 ? 0.0f : (ms - 9000) * 0.002f; pass(); if (ms == 12000) stepAt12 = shot::profileStep(); if (ms == 16000) stepAt16 = shot::profileStep(); }
    CHECK(stepAt12 == 1 && stepAt16 == 2, "the step ends once the cup holds 10 g (load cell)");
    g_switchOn = false; run(200); }
  // the same step with a knock at 10 s (one reading of 40 g) and a hand of 50 g from 11 to 12.5 s: the coffee gets to 10 g at 14 s
  { freshShot(); start({pressureStep(9, 60, false, 0, 10), pressureStep(6, 60, false, 0, 0)}, 0, false);
    g_switchOn = true; long nextMs = -1;
    for (long ms = 0; ms < 17000; ms++) { g_weight = (ms < 9000 ? 0.0f : (ms - 9000) * 0.002f) + (ms >= 10000 && ms < 10100 ? 40.0f : 0.0f) + (ms >= 11000 && ms < 12500 ? 50.0f : 0.0f); pass(); if (nextMs < 0 && shot::profileStep() == 2) nextMs = ms; }
    CHECK(nextMs >= 13900 && nextMs <= 14300, "a knock and a hand on the scale do not end the step: only the coffee does");
    g_switchOn = false; run(200); }
  { freshShot(); start({pressureStep(9, 60, false, 0, 0)}, 30, true); g_switchOn = true; long stopMs = -1;
    for (long ms = 0; ms < 40000; ms++) { g_weight = ms < 9000 ? 0.0f : (ms - 9000) * 0.002f; pass(); if (stopMs < 0 && shot::state() == ShotState::kWeightReached) stopMs = ms; if (stopMs >= 0 && ms > stopMs + 300) break; }
    CHECK(stopMs >= 9000 + 14000 && stopMs <= 9000 + 14000 + 1500, "the profile's 30 g stop (less the 1 g offset) is used, not the 36 g setting");
    CHECK(pump::power() == 0 && DimHistory::last() == 0 && !valve::isReleased(), "ramp down: pump off and the valve stays shut");
    g_switchOn = false; run(200); }
  { freshShot(); start({pressureStep(9, 60, false, 0, 0)}, 30, false); g_switchOn = true; long stopMs = -1;
    for (long ms = 0; ms < 40000; ms++) { g_weight = ms < 9000 ? 0.0f : (ms - 9000) * 0.002f; pass(); if (stopMs < 0 && shot::state() == ShotState::kWeightReached) stopMs = ms; if (stopMs >= 0 && ms > stopMs + 300) break; }
    CHECK(stopMs > 0 && valve::isReleased(), "dump: the valve releases the pressure, as in Classic");
    g_switchOn = false; run(200); }
  { freshShot(); start({pressureStep(9, 60, false, 0, 0)}, 0, false); g_switchOn = true;
    for (long ms = 0; ms < 40000; ms++) { g_weight = ms < 9000 ? 0.0f : (ms - 9000) * 0.002f; pass(); }
    CHECK(shot::state() == ShotState::kExtraction && !valve::isReleased(), "no stop weight in the profile: 60 g in the cup and still brewing");
    g_switchOn = false; run(200); }
  fakeProfile(nullptr);

  printf("A shot in Maintenance asks first (V2.4.0):\n");
  { static profile::Profile m; m = profile::Profile(); strcpy(m.name, "Maintenance"); m.temperatureC = 30; m.stepCount = 1; m.steps[0].pressureBar = 9; m.steps[0].seconds = 90;
    auto begin = [&]() { freshShot(); settings::setWeighWith(ScaleSource::kNone); fakeProfile(&m); g_switchOn = true; run(100); };
    begin(); CHECK(shot::maintenanceAsk() && shot::state() == ShotState::kHold && DimHistory::last() == 0, "brew switch on: it asks, with the pump off");
    run(120000); CHECK(shot::maintenanceAsk() && DimHistory::last() == 0 && !faults::isActive(FaultCode::kMaxShotTime) && !faults::isActive(FaultCode::kNoPressure), "it waits as long as it takes: no pump, no E1, no E8");
    shot::continueInMaintenance(); run(100); CHECK(!shot::maintenanceAsk() && DimHistory::last() > 0 && shot::shotSeconds() == 0 && shot::usingProfile(), "continue: the pump starts, the shot clock from 0");
    run(3000); CHECK(shot::shotSeconds() == 3 && !faults::isActive(FaultCode::kMaxShotTime), "and the shot runs as normal"); g_switchOn = false; run(200);
    begin(); shot::cancelInMaintenance(); run(5000); CHECK(!shot::maintenanceAsk() && DimHistory::last() == 0 && shot::brewSwitchOn(), "cancel: the pump stays off with the brew switch on");
    shot::continueInMaintenance(); run(100); CHECK(DimHistory::last() == 0, "too late to continue"); g_switchOn = false; run(200); CHECK(shot::state() == ShotState::kIdle, "switch off: idle");
    g_switchOn = true; run(100); CHECK(shot::maintenanceAsk(), "the next shot asks again"); g_switchOn = false; run(200); CHECK(!shot::maintenanceAsk() && DimHistory::last() == 0, "the brew switch off answers it too");
    freshShot(); fakeLoadCellValid(false); fakeProfile(&m); shot::setFlushMode(true); g_switchOn = true; run(100); CHECK(!shot::maintenanceAsk() && DimHistory::last() > 0, "flush mode does not ask"); g_switchOn = false; run(200); shot::setFlushMode(false);
    begin(); shot::setFlushMode(true); run(50); CHECK(!shot::maintenanceAsk() && shot::flushing() && DimHistory::last() > 0, "FLUSH just after the switch: no question, it flushes"); g_switchOn = false; run(200); shot::setFlushMode(false);
    begin(); shot::cancelInMaintenance(); shot::setFlushMode(true); run(500); CHECK(!shot::flushing() && DimHistory::last() == 0, "cancelled, then FLUSH: the pump stays off until the switch has gone off"); g_switchOn = false; run(200); shot::setFlushMode(false);
    freshShot(); fakeProfile(&m); g_switchOn = true; run(100); shot::continueInMaintenance(); run(20);
    CHECK(shot::state() == ShotState::kHold && scale::holding() && DimHistory::last() == 0, "with a scale, continue zeroes it first"); run(2500); CHECK(shot::state() != ShotState::kHold && DimHistory::last() > 0, "then the pump starts"); g_switchOn = false; run(200);
    strcpy(m.name, "maintenance 2"); begin(); CHECK(!shot::maintenanceAsk() && DimHistory::last() > 0, "another name does not ask"); g_switchOn = false; run(200); fakeProfile(nullptr); fakeLoadCellValid(true); }

  printf("The water tank may be nearly empty: a shot asks first (2026-12-23):\n");
  { static bool low; low = true; shot::setWaterCheck([]() { return low; });
    auto begin = [&]() { freshShot(); settings::setWeighWith(ScaleSource::kNone); fakeProfile(nullptr); fakeNow() += 60000; g_switchOn = true; run(100); };
    auto off = []() { g_switchOn = false; run(200); };
    begin(); CHECK(shot::tankAsk() && !shot::maintenanceAsk() && shot::state() == ShotState::kHold && DimHistory::last() == 0, "brew switch on: it asks, with the pump off");
    run(120000); CHECK(shot::tankAsk() && DimHistory::last() == 0 && !faults::isActive(FaultCode::kMaxShotTime) && !faults::isActive(FaultCode::kNoPressure), "it waits as long as it takes: no pump, no E1, no E8");
    shot::continueInMaintenance(); shot::cancelInMaintenance(); run(100); CHECK(shot::tankAsk() && DimHistory::last() == 0, "the Maintenance answers are not answers to this");
    shot::continueAnyway(); run(100); CHECK(!shot::tankAsk() && DimHistory::last() > 0 && shot::shotSeconds() == 0, "continue: the pump starts, the shot clock from 0");
    run(3000); CHECK(shot::shotSeconds() == 3 && !shot::tankAsk(), "and the shot runs as normal, with no second question"); off();
    fakeNow() += 60000; g_switchOn = true; run(100); CHECK(shot::tankAsk(), "still low: the next shot asks again");
    shot::cancelForTank(); run(5000); CHECK(!shot::tankAsk() && DimHistory::last() == 0 && shot::brewSwitchOn(), "cancel: the pump stays off with the brew switch on");
    shot::continueAnyway(); run(100); CHECK(DimHistory::last() == 0, "too late to continue"); off();
    g_switchOn = true; run(100); CHECK(shot::tankAsk() && DimHistory::last() == 0, "after a cancel, straight on again asks again"); off(); run(60000); CHECK(shot::tankAsk() && shot::state() == ShotState::kIdle && !shot::brewSwitchOn() && DimHistory::last() == 0, "the brew switch off: the question stays open, with no shot waiting (Skorch, 2026-12-27)");
    shot::continueAnyway(); CHECK(!shot::tankAsk(), "answered then: it closes"); run(100); CHECK(DimHistory::last() == 0, "and nothing starts by itself"); g_switchOn = true; run(100); CHECK(shot::tankAsk() && DimHistory::last() == 0, "(the tank decides whether the next one asks: tank_test)"); off();
    shot::cancelForTank(); CHECK(!shot::tankAsk(), "CLOSE: it closes"); run(1000); g_switchOn = true; run(100); CHECK(shot::tankAsk() && DimHistory::last() == 0, "and the brew switch on again soon after that is not carry on: it asks"); off();
    run(3000); g_switchOn = true; run(100); CHECK(!shot::tankAsk() && DimHistory::last() > 0, "off at the question and on again within 10 s: carry on, no touchscreen needed"); run(1000); off(); CHECK(!shot::tankAsk(), "and the question does not come back by itself");
    g_switchOn = true; run(100); CHECK(shot::tankAsk(), "that was for one shot only"); off(); run(11000); g_switchOn = true; run(100); CHECK(shot::tankAsk() && DimHistory::last() == 0, "on again after more than 10 s: it asks"); off();
    fakeNow() += 60000; shot::setFlushMode(true); g_switchOn = true; run(100); CHECK(!shot::tankAsk() && DimHistory::last() > 0, "a flush does not ask"); off(); shot::setFlushMode(false);
    begin(); shot::setFlushMode(true); run(50); CHECK(!shot::tankAsk() && shot::flushing() && DimHistory::last() > 0, "FLUSH just after the switch: no question, it flushes"); off(); shot::setFlushMode(false);
    static profile::Profile m; m = profile::Profile(); strcpy(m.name, "Maintenance"); m.temperatureC = 30; m.stepCount = 1; m.steps[0].pressureBar = 9; m.steps[0].seconds = 90;
    freshShot(); settings::setWeighWith(ScaleSource::kNone); fakeProfile(&m); fakeNow() += 60000; g_switchOn = true; run(100); CHECK(shot::maintenanceAsk() && !shot::tankAsk(), "in Maintenance, that question comes first");
    shot::continueInMaintenance(); run(100); CHECK(!shot::maintenanceAsk() && shot::tankAsk() && DimHistory::last() == 0, "then the tank"); shot::continueAnyway(); run(100); CHECK(DimHistory::last() > 0, "then the pump"); off();
    low = false; begin(); CHECK(!shot::tankAsk() && DimHistory::last() > 0, "plenty of water: no question"); off(); shot::setWaterCheck(nullptr); begin(); CHECK(!shot::tankAsk() && DimHistory::last() > 0, "nothing to check with: no question"); off(); }

  printf("No valve relay fitted (V2.4.0): it is never driven, and the pressure is not blanked:\n");
  { freshShot(); fakeLoadCellValid(false); valve::setFitted(false); valve::release(); CHECK(!valve::isReleased(), "release does nothing");
    valve::setFitted(true); valve::release(); CHECK(valve::isReleased(), "fitted: it releases"); valve::setFitted(false); CHECK(!valve::isReleased(), "switched off while released: back to normal"); valve::setFitted(true); fakeLoadCellValid(true); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All shot checks passed\n", failures); return failures ? 1 : 0;
}
