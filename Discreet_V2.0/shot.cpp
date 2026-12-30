// ============================================================================
//  shot.cpp  -  Classic (the pre-infusion, bloom and extraction logic is the
//  prototype's) and pressure profiles (runProfile). See shot.h.
// ============================================================================
#include "shot.h"

#include <Arduino.h>

#include "config.h"
#include "faults.h"
#include "pins.h"
#include "predict.h"
#include "pressure.h"
#include "profile.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "valve.h"

namespace shot {

namespace {

ShotState s_state = ShotState::kIdle;
bool      s_brewOn = false;
uint32_t  s_clockStartMs = 0;        // the shot clock. Starts when the pump is released
uint32_t  s_elapsedMs = 0;
uint32_t  s_seconds = 0;

bool     s_preinfusionStarted = false;   // the pre-infusion pump power has been set
bool     s_extractionStarted = false;

bool     s_weightReached = false;
bool     s_aborted = false;
bool     s_valvePending = false;
uint32_t s_valveDueFromMs = 0;           // the valve fires kValveDelayMs after this

uint32_t s_offPasses = 0;                // consecutive passes with the brew switch off
uint32_t s_offSinceMs = 0;

uint32_t s_noPressureSinceMs = 0;

// A pressure profile, if one was selected when the shot started (nullptr = Classic).
// It is copied, so changing or selecting profiles mid-shot cannot affect this shot.
profile::Profile s_shotProfile;
bool     s_useProfile = false;
uint8_t  s_step = 0;                     // the step running now (== stepCount: holding the last one)
uint32_t s_stepStartMs = 0;              // shot clock time when this step began
double   s_stepFromBar = 0;              // where a ramp starts
double   s_profileTargetBar = 0;         // the target pressure right now (0 when the pump is off)
bool     s_stepPumpStarted = false;      // startAt() has run for this step

// Flush mode (Skorch, 2026-12-03): the brew switch just runs the pump until it is
// turned off. No scale, profile, weight stop, E1 or 90 s limit. The pump still
// regulates to kFlushPressureBar with its overpressure cut, and E2 still stops it.
// Not saved: a restart turns it off.
RTC_NOINIT_ATTR uint32_t s_coffee;       // kCoffee while a coffee is running. This memory survives a crash
constexpr uint32_t kCoffee = 0xC0FFEE01;

bool     s_waitForOff = false;           // since start-up: the brew switch has not been seen off yet (shot.h)
bool     s_waitSaid = false;             // H9 has been given
uint32_t s_waitSinceMs = 0;              // (0 = the first pass has not come yet)

bool s_flushMode = false;
bool s_flushShot = false;                // this brew-switch-on is a flush
bool s_flushAsked = false;               // flush mode has just come on (looked at in update(), with its clock)
uint32_t s_switchOnMs = 0;               // when the brew switch went on

// The tests (the pump test, flow_lab.h; the OPV check, opv_check.h) that can take over the brew switch, if one is armed.
const TestRunner* s_testRunners[kMaxTestRunners] = {};
uint8_t           s_testRunnerCount = 0;
const TestRunner* s_testRunner = nullptr;   // the one running this brew-switch-on
bool s_testShot = false;                 // this brew-switch-on is a test run
uint32_t s_shotNumber = 0;               // counts brew-switch-ons, so a cup weight finds its own shot (flow_lab)
bool   s_tuneAsk = false;                // predicted weight tuning: ask what the cup weighed
double s_tuneAskTargetG = 0;

// Before a shot the pump can wait for an answer: in Maintenance, and when the tank may be nearly empty (shot.h).
enum class Ask : uint8_t { kNone, kMaintenance, kTank };
Ask  s_ask = Ask::kNone;
bool s_askGo = false;                    // the answer was to carry on (done in update(), with its clock)
bool (*s_mustAskTank)() = nullptr;       // tank::mustAsk (setWaterCheck)
bool     s_tankOpen = false;             // the brew switch went off before that question was answered: it stays on the screens
bool     s_tankOff = false;              // the brew switch went off while it was asking about the tank...
uint32_t s_tankOffMs = 0;                // ...at this time: on again soon after means carry on
bool     s_pidOnlyPump = false;          // PID only: the pump is at full power, and the brew switch alone works it

uint32_t s_testMaxMs = 0;                // its time limit (E8), fixed when it starts

bool (*s_steamIsOn)() = nullptr;         // temperature::steamMode (setSteamCheck)
bool s_heldForSteam = false;             // this brew-switch-on came while steam was on: no pump until the switch has been off

bool switchIsOn() { return digitalRead(pins::kDimmerSync) == LOW; }

// The weight offset stops a real scale early, for the drips still to come. Predicted weight
// already counts them (it was fitted to the cup's final weight), so it stops at the target.
double weightOffsetFor(ScaleSource source) {
  return source == ScaleSource::kPredict ? 0.0 : settings::active().weightOffsetG;
}

// Pre-infusion is lengthened to 8 s if bloom is on and it was set shorter than 5 s.
// The setting itself is left alone.
int effectivePreinfusionS() {
  const LiveSettings& l = settings::live();
  return (l.bloomS > 0 && l.preinfusionS < config::kBloomMinPreinfusionS) ? config::kBloomForcedPreinfusionS
                                                                          : l.preinfusionS;
}

void stopPumpAndEnd(ShotState why) {
  pump::stop();
  s_state = why;
}

// A fault has ended the shot. The pump stops; for E8 the valve also releases the pressure.
void abortShot(FaultCode code, uint32_t nowMs) {
  if (s_aborted) return;
  s_aborted = true;
  faults::raise(code);
  stopPumpAndEnd(ShotState::kAborted);
  if (code == FaultCode::kMaxShotTime) {
    s_valvePending = true;
    s_valveDueFromMs = nowMs;
  }
}

// The scale is chosen and zeroed, or the pump starts.
void beginPumping(uint32_t nowMs) {
  scale::startShot(nowMs);
  if (scale::holding()) {
    s_state = ShotState::kHold;
    pump::stop();                                   // pump stays off while the scale is zeroed
  } else {
    s_state = ShotState::kPreinfusion;
    predict::startShot(nowMs);                      // the pump starts now
  }
}

// The pump waits, and the screens ask.
void ask(Ask what) {
  s_ask = what;
  s_askGo = false;
  s_state = ShotState::kHold;
  pump::stop();
  faults::goodNews(what == Ask::kTank ? GoodNews::kTankAsk : GoodNews::kMaintenanceAsk);
}

// True if the tank may be nearly empty and the user has to be asked. Not when they have just turned the brew
// switch off and on again at the question: that is "carry on", for a machine with no touchscreen.
bool mustAskAboutTank(uint32_t nowMs) {
  const bool carryOn = s_tankOff && nowMs - s_tankOffMs < config::kTankAgainMs;
  s_tankOff = false;
  return !carryOn && s_mustAskTank != nullptr && s_mustAskTank();
}

// The brew switch going off: it must read off for a run of passes AND a minimum time.
bool switchWentOff(uint32_t nowMs) {
  if (digitalRead(pins::kDimmerSync) == HIGH) {
    if (s_offPasses == 0) s_offSinceMs = nowMs;
    s_offPasses++;
  } else {
    s_offPasses = 0;
  }
  return s_offPasses >= config::kBrewSwitchOffPasses && nowMs - s_offSinceMs >= config::kBrewSwitchOffMinMs;
}

// After a start-up the pump waits for the brew switch to be off once (Skorch, V2.3.17). With it off, as
// normal, this is over in about 0.1 s. (PID only too: the pump has full power there.)
void waitForOff(uint32_t nowMs) {
  if (s_waitSinceMs == 0) s_waitSinceMs = nowMs ? nowMs : 1;
  const bool cutOff = s_coffee == kCoffee;         // the pump was left on for a coffee
  if (cutOff && switchIsOn()) faults::raise(FaultCode::kCrashedMidCoffee);
  if (switchWentOff(nowMs)) {
    s_waitForOff = false;
    s_offPasses = 0;
    digitalWrite(pins::kDimmerThyristor, LOW);
    faults::clear(FaultCode::kCrashedMidCoffee);
  } else if (!cutOff && !s_waitSaid && nowMs - s_waitSinceMs >= config::kStartSwitchOnWarnMs) {
    s_waitSaid = true;
    faults::headsUp(HeadsUpCode::kBrewSwitchOnAtStart);
  }
}

void startFlush() {
  s_flushShot = true;
  s_useProfile = false;
  s_state = ShotState::kExtraction;
  pump::startAt(config::kFlushPressureBar);
  Serial.println("[shot] flush started");
}

// FLUSH was tapped, but the brew switch got here first (V2.3.15): the shot that has just started becomes the flush.
void turnIntoFlush(uint32_t nowMs) {
  s_ask = Ask::kNone;
  if (s_heldForSteam) valve::close();              // (normal again: the group valve opens for the flush)
  s_heldForSteam = false;
  s_aborted = false;
  s_profileTargetBar = 0;
  s_noPressureSinceMs = 0;
  s_clockStartMs = nowMs;
  s_elapsedMs = 0;
  s_seconds = 0;
  scale::endShot();                                // no waiting for the scale, no weight stop
  startFlush();
}

void startShot(uint32_t nowMs) {
  s_shotNumber++;
  s_brewOn = true;
  s_switchOnMs = nowMs;
  s_clockStartMs = nowMs;
  s_elapsedMs = 0;
  s_seconds = 0;
  s_weightReached = false;
  s_aborted = false;
  s_valvePending = false;
  s_preinfusionStarted = false;
  s_extractionStarted = false;
  s_noPressureSinceMs = 0;
  s_offPasses = 0;

  const profile::Profile* p = profile::active();
  s_useProfile = (p != nullptr);
  if (s_useProfile) s_shotProfile = *p;
  s_step = 0;
  s_stepStartMs = 0;
  s_stepFromBar = 0;
  s_profileTargetBar = 0;
  s_stepPumpStarted = false;

  s_ask = Ask::kNone;
  s_tankOpen = false;
  s_tuneAsk = false;                              // a new shot: the last one is not asked about any more
  s_flushShot = false;
  s_testShot = false;
  s_heldForSteam = s_steamIsOn != nullptr && s_steamIsOn();
  if (s_heldForSteam) {                           // the water is at steam heat (shot.h): nothing until the switch goes off
    s_useProfile = false;
    s_aborted = true;
    stopPumpAndEnd(ShotState::kAborted);
    valve::release();                             // the group valve stays shut too, where the relay is fitted: no steam out of the group
    faults::goodNews(GoodNews::kSteamHoldsPump);
    return;
  }
  s_flushShot = s_flushMode;
  if (s_flushShot) {
    startFlush();
    return;
  }

  s_testRunner = nullptr;
  for (uint8_t i = 0; i < s_testRunnerCount && !s_testRunner; i++)
    if (s_testRunners[i]->wants()) s_testRunner = s_testRunners[i];
  s_testShot = s_testRunner != nullptr;
  if (s_testShot) {
    s_useProfile = false;
    s_state = ShotState::kExtraction;
    s_testMaxMs = s_testRunner->maxMs();
    s_testRunner->start(nowMs);
    return;
  }

  if (s_useProfile && profile::isMaintenance(s_shotProfile.name)) {   // ask first (shot.h)
    ask(Ask::kMaintenance);
    return;
  }
  if (mustAskAboutTank(nowMs)) {
    ask(Ask::kTank);
    return;
  }
  beginPumping(nowMs);
}

void endShot() {
  // The cup question (shot.h): a logged shot (learning, LOG SHOTS on) with no scale to weigh it
  // (Skorch, 2026-12-21): the answer is its cup weight. A scale's shots are weighed by the scale.
  const ScaleSource src = scale::source();
  const bool noScale = src == ScaleSource::kPredict || (src == ScaleSource::kNone && !scale::anyScaleAnswering());
  if (!s_testShot && !s_flushShot && !s_aborted && s_state != ShotState::kHold && s_state != ShotState::kIdle &&
      s_elapsedMs >= config::kPredictAskMinPumpMs && noScale && settings::active().logShots) {
    s_tuneAsk = true;
    s_tuneAskTargetG = scale::predictedWeightG();   // the shot's prediction (with the scale's last weight, after a hand-over)
  }
  // The pump is left as it was, as in the prototype (the screen keeps showing the last pump power).
  if (s_testShot) {                                 // a test run: the test is told, and the pump stopped
    s_testRunner->end();
    pump::stop();
    s_testShot = false;
  }
  valve::close();
  scale::endShot();
  faults::clear(FaultCode::kNoPressure);
  faults::clear(FaultCode::kMaxShotTime);
  s_brewOn = false;
  s_state = ShotState::kIdle;
  s_weightReached = false;
  s_aborted = false;
  s_valvePending = false;
  s_preinfusionStarted = false;
  s_extractionStarted = false;
  s_offPasses = 0;
  s_noPressureSinceMs = 0;
  s_useProfile = false;
  s_step = 0;
  s_profileTargetBar = 0;
  s_stepPumpStarted = false;
  s_flushShot = false;
  s_ask = Ask::kNone;
  s_heldForSteam = false;
}

// A flush: just the pump, until the brew switch goes off or flush mode is stopped.
void runFlush(uint32_t nowMs) {
  s_elapsedMs = nowMs - s_clockStartMs;
  s_seconds = s_elapsedMs / 1000;
  if (!s_flushMode) {                              // stopped from the screen mid-flush
    s_aborted = true;
    stopPumpAndEnd(ShotState::kIdle);
  } else if (faults::isActive(FaultCode::kPressureSensor)) {
    abortShot(FaultCode::kPressureSensor, nowMs);
  } else {
    pump::regulate(pressure::bar(), nowMs);
  }
}

// A test run (flow_lab.h): the test drives the pump. E2 and the test's own time limit stop it.
// Once the test has finished, the pump is held off and the limit no longer applies (shot.h).
void runTest(uint32_t nowMs) {
  s_elapsedMs = nowMs - s_clockStartMs;
  s_seconds = s_elapsedMs / 1000;
  if (faults::isActive(FaultCode::kPressureSensor)) abortShot(FaultCode::kPressureSensor, nowMs);
  else if (s_testRunner->finished && s_testRunner->finished()) pump::stop();
  else if (s_elapsedMs >= s_testMaxMs)             abortShot(FaultCode::kMaxShotTime, nowMs);
  else                                              s_testRunner->run(nowMs);
}

// E1: the pump has been at half power or more for a while and no pressure has built.
// "No pressure" means under kNoPressureBelowBar, but never more than a fraction of
// the pressure this part of the shot is aiming for, so a gentle pre-infusion (1 or
// 2 bar) is not mistaken for no pressure. (With no portafilter the shower screen
// still reads about 1 bar, which is why the limit is above that.)
void watchForNoPressure(uint32_t nowMs, double pressureBar, double phaseTargetBar) {
  const bool pumping = s_state != ShotState::kBloom && pump::power() >= config::kNoPressurePumpMin;
  double limitBar = phaseTargetBar * config::kNoPressureTargetFraction;
  if (limitBar > config::kNoPressureBelowBar) limitBar = config::kNoPressureBelowBar;
  if (pumping && pressureBar < limitBar) {
    if (s_noPressureSinceMs == 0) s_noPressureSinceMs = nowMs ? nowMs : 1;
    else if (nowMs - s_noPressureSinceMs >= config::kNoPressureMs) abortShot(FaultCode::kNoPressure, nowMs);
  } else {
    s_noPressureSinceMs = 0;
  }
}

// One pass of the shot logic while the pump is running.
void runPhases(uint32_t nowMs) {
  const LiveSettings& live = settings::live();
  const double pressureBar = pressure::bar();
  const int preinfusionS = effectivePreinfusionS();
  const int seconds = static_cast<int>(s_seconds);

  if (preinfusionS > 0 && seconds < preinfusionS) {
    // --- PRE-INFUSION ---
    s_state = ShotState::kPreinfusion;
    if (pressureBar <= live.preinfusionPressureBar - config::kPreinfusionBoostBelowBar) {
      pump::boost();
      s_preinfusionStarted = false;
    } else if (!s_preinfusionStarted) {
      pump::startAt(live.preinfusionPressureBar);
      s_preinfusionStarted = true;                 // prevents running again
      pump::regulate(pressureBar, nowMs);
    } else {
      pump::regulate(pressureBar, nowMs);
    }
  } else if (live.bloomS > 0 && seconds < preinfusionS + live.bloomS) {
    // --- BLOOM ---
    s_state = ShotState::kBloom;
    pump::stop();
  } else {
    // --- EXTRACTION ---
    s_state = ShotState::kExtraction;
    if (pressureBar < live.extractionPressureBar - config::kExtractionBoostBelowBar) {
      pump::boost();
      s_extractionStarted = false;
    } else if (!s_extractionStarted) {
      pump::startAt(live.extractionPressureBar);   // runs once
      s_extractionStarted = true;
      pump::regulate(pressureBar, nowMs);
    } else {
      pump::regulate(pressureBar, nowMs);
    }
  }

  const double phaseTargetBar = (s_state == ShotState::kPreinfusion) ? live.preinfusionPressureBar
                                                                     : live.extractionPressureBar;
  watchForNoPressure(nowMs, pressureBar, phaseTargetBar);
}

// ---------------------------------------------------------------------------
//  Pressure profiles: one pass of the steps (instead of runPhases)
// ---------------------------------------------------------------------------
// The target along a ramp: a straight line from fromBar to the step's pressure over its time.
double rampTargetBar(const profile::Step& s, double fromBar, uint32_t inStepMs) {
  double f = static_cast<double>(inStepMs) / (static_cast<double>(s.seconds) * 1000.0);
  if (f > 1.0) f = 1.0;
  return fromBar + (s.pressureBar - fromBar) * f;
}

// Where a step leaves the target when it ends (the next step's ramp starts from here).
// A pump-off step: the real pressure. A ramp: wherever its line had got to, so a ramp cut
// short by its "until" setting hands on from there, with no jump (2026-12-03; before, the
// next ramp started from the step's full pressure). A step that runs its full time ends on
// its own pressure either way.
double stepEndBar(const profile::Step& s, double fromBar, uint32_t inStepMs, double pressureBar) {
  if (s.pumpOff) return pressureBar;
  return s.ramp ? rampTargetBar(s, fromBar, inStepMs) : s.pressureBar;
}

// True if the step running now is over: its time is up, or its early end has been met.
bool stepOver(const profile::Step& s, uint32_t inStepMs, double pressureBar) {
  if (inStepMs >= static_cast<uint32_t>(s.seconds) * 1000u) return true;
  if (s.untilPressureBar > 0 && pressureBar >= s.untilPressureBar) return true;
  if (s.untilWeightG > 0 && scale::trust() == ScaleTrust::kTrusted && scale::coffeeG() >= s.untilWeightG) return true;
  return false;
}

void runProfile(uint32_t nowMs) {
  const profile::Profile& p = s_shotProfile;
  const double pressureBar = pressure::bar();

  // Move on while the step is over (the last step is then held until the weight
  // stop, the brew switch or the 90 s limit).
  while (s_step < p.stepCount && stepOver(p.steps[s_step], s_elapsedMs - s_stepStartMs, pressureBar)) {
    s_stepFromBar = stepEndBar(p.steps[s_step], s_stepFromBar, s_elapsedMs - s_stepStartMs, pressureBar);
    s_step++;
    s_stepStartMs = s_elapsedMs;
    s_stepPumpStarted = false;
  }
  const bool holding = (s_step >= p.stepCount);
  const profile::Step& step = p.steps[holding ? p.stepCount - 1 : s_step];   // (the first ramp starts from 0 bar)

  if (step.pumpOff) {
    s_state = ShotState::kBloom;                  // pump off: no E1, as in a Classic bloom
    s_profileTargetBar = 0;
    pump::stop();
    s_noPressureSinceMs = 0;
    return;
  }

  // The target: the step's pressure, or a straight line to it from the step before.
  double target = step.pressureBar;
  if (step.ramp && !holding) target = rampTargetBar(step, s_stepFromBar, s_elapsedMs - s_stepStartMs);
  if (target < 0) target = 0;
  if (target > config::kProfileMaxBar) target = config::kProfileMaxBar;
  s_profileTargetBar = target;
  s_state = ShotState::kExtraction;

  // The same pump handling as Classic: full power while well below the target,
  // then the table power for the target, then trimming (with the overpressure cut).
  const double boostBelow = (target <= config::kProfileLowTargetBar) ? config::kPreinfusionBoostBelowBar
                                                                     : config::kExtractionBoostBelowBar;
  if (pressureBar < target - boostBelow) {
    pump::boost();
    pump::setTarget(target);
    s_stepPumpStarted = false;
  } else if (!s_stepPumpStarted) {
    pump::startAt(target);
    s_stepPumpStarted = true;
    pump::regulate(pressureBar, nowMs);
  } else {
    pump::setTarget(target);
    pump::regulate(pressureBar, nowMs);
  }

  watchForNoPressure(nowMs, pressureBar, target);
}

}  // namespace

void noteCoffee() {
  if (s_waitForOff) return;                         // still the one from before the crash
  const bool coffee = s_brewOn && !s_flushShot && !s_testShot && !s_aborted && !s_weightReached && s_state != ShotState::kHold;
  s_coffee = coffee || settings::active().pidOnly ? kCoffee : 0;
}

bool coffeeCutOff(bool crashed) {
  if (!crashed) s_coffee = 0;
  return s_coffee == kCoffee;
}

void begin() {
  pinMode(pins::kDimmerSync, INPUT);
  s_waitForOff = true;
  s_waitSaid = false;
  s_waitSinceMs = 0;
  s_offPasses = 0;
}

void update(uint32_t nowMs) {
  if (s_waitForOff) {
    waitForOff(nowMs);
    return;
  }
  // PID only (Skorch, 2026-12-23): full power all the time, so the brew switch works the pump as on a standard machine.
  // After a start-up not before the switch has been off once (above). Set on every pass: the loop guard may have cut it.
  if (!s_brewOn && settings::active().pidOnly) {
    pump::runAt(config::kPumpFull);
    s_pidOnlyPump = true;
    return;
  }
  if (s_pidOnlyPump) {                            // switched off again: the shot has the pump back
    pump::stop();
    s_pidOnlyPump = false;
  }
  // The brew switch has gone on.
  if (!s_brewOn && switchIsOn()) startShot(nowMs);
  const bool flushAsked = s_flushAsked;
  s_flushAsked = false;
  if (!s_brewOn) return;
  const bool justStarted = !s_flushShot && !s_testShot && !s_aborted && !s_weightReached && nowMs - s_switchOnMs < config::kFlushLateMs;
  if (flushAsked && (justStarted || s_heldForSteam)) turnIntoFlush(nowMs);   // (FLUSH is what the pump was held for: steam is off by then, control.cpp)

  if (s_flushShot) {
    if (!s_aborted) runFlush(nowMs);
  } else if (s_testShot) {
    if (!s_aborted) runTest(nowMs);
  } else if (s_ask != Ask::kNone) {
    // the pump stays off until the question is answered, or the switch goes off (below)
    if (s_askGo) {
      const bool wasMaintenance = s_ask == Ask::kMaintenance;
      s_ask = Ask::kNone;
      if (wasMaintenance && mustAskAboutTank(nowMs)) {
        ask(Ask::kTank);
      } else {
        s_clockStartMs = nowMs;
        beginPumping(nowMs);
      }
    }
  } else if (!s_weightReached && !s_aborted) {
    // The load cell hold has finished: the pump starts and the shot clock starts.
    if (s_state == ShotState::kHold && !scale::holding()) {
      s_state = ShotState::kPreinfusion;
      s_clockStartMs = nowMs;
      predict::startShot(nowMs);
    }

    if (s_state != ShotState::kHold) {
      s_elapsedMs = nowMs - s_clockStartMs;
      s_seconds = s_elapsedMs / 1000;

      // the predicted weight: the water the pump pushed since the last pass, at the power
      // it was driven at and the pressure it pushed against (predict.h)
      predict::update(nowMs, pump::appliedPower(), pressure::bar());

      if (faults::isActive(FaultCode::kPressureSensor)) {
        abortShot(FaultCode::kPressureSensor, nowMs);
      } else if (s_elapsedMs >= config::kMaxShotMs) {        // 90 s of pumping (the scale wait does not count)
        abortShot(FaultCode::kMaxShotTime, nowMs);
      } else {
        if (s_useProfile) runProfile(nowMs);
        else              runPhases(nowMs);
        // the weight stop: the profile's weight, or the Classic setting. A profile
        // with no stop weight runs on to the brew switch (or the 90 s limit).
        const double targetG = s_useProfile ? s_shotProfile.stopAtWeightG : settings::active().targetWeightG;
        const bool weightStop = !s_useProfile || s_shotProfile.stopAtWeightG > 0;
        // learning predicted weight (LOG SHOTS on, no scale): the prediction does not stop the
        // shot, the brew switch does, so the cup shows how far off it was (Skorch, 2026-12-21)
        const bool learning = scale::source() == ScaleSource::kPredict && settings::active().logShots;
        if (!s_aborted && weightStop && !learning &&
            scale::cutOffReached(nowMs, targetG, weightOffsetFor(scale::source()))) {
          s_weightReached = true;
          // a profile can choose to let the pressure fall by itself instead of releasing it
          s_valvePending = !(s_useProfile && s_shotProfile.rampDownAtWeight);
          s_valveDueFromMs = nowMs;
          s_profileTargetBar = 0;
          stopPumpAndEnd(ShotState::kWeightReached);
        }
      }
    }
  }

  // The valve releases a moment after the pump stops.
  if (s_valvePending && !valve::isReleased() && nowMs - s_valveDueFromMs >= config::kValveDelayMs) {
    valve::release();
  }

  if (switchWentOff(nowMs)) {
    s_tankOff = s_ask == Ask::kTank;
    s_tankOffMs = nowMs;
    s_tankOpen = tankAsk();
    endShot();
  }
}

void setFlushMode(bool on) {
  if (on == s_flushMode) return;
  s_flushMode = on;
  s_flushAsked = on;
  Serial.printf("[shot] flush mode %s\n", on ? "on" : "off");
}
bool flushMode() { return s_flushMode; }
bool flushing() { return s_brewOn && s_flushShot; }

bool   tuneAskPending() { return s_tuneAsk; }
double tuneAskTargetG() { return s_tuneAskTargetG; }
void   clearTuneAsk()   { s_tuneAsk = false; }

// The answers to the two questions (nothing if it is not being asked)
static void carryOn(Ask what) { if (s_ask == what) s_askGo = true; }
static void cancel(Ask what) {
  if (s_ask != what) return;
  s_ask = Ask::kNone;
  s_aborted = true;                               // nothing more until the brew switch goes off
  stopPumpAndEnd(ShotState::kAborted);
}
bool maintenanceAsk()        { return s_ask == Ask::kMaintenance && !s_askGo; }
void continueInMaintenance() { carryOn(Ask::kMaintenance); }
void cancelInMaintenance()   { cancel(Ask::kMaintenance); }
void setWaterCheck(bool (*mustAsk)())     { s_mustAskTank = mustAsk; }
void setSteamCheck(bool (*steamIsOn)())   { s_steamIsOn = steamIsOn; }
bool heldForSteam()          { return s_brewOn && s_heldForSteam; }
bool tankAsk()               { return s_tankOpen || (s_ask == Ask::kTank && !s_askGo); }
void continueAnyway() {
  carryOn(Ask::kTank);
  s_tankOpen = false;
}
void cancelForTank() {
  cancel(Ask::kTank);
  s_tankOpen = false;
  s_tankOff = false;                              // (the brew switch on again soon after this is not "carry on")
}

void addTestRunner(const TestRunner* runner) {
  if (runner && s_testRunnerCount < kMaxTestRunners) s_testRunners[s_testRunnerCount++] = runner;
}
bool testRunning() { return s_brewOn && s_testShot; }
uint32_t shotNumber() { return s_shotNumber; }

bool otherTestWaiting(const TestRunner* mine) {
  for (uint8_t i = 0; i < s_testRunnerCount; i++)
    if (s_testRunners[i] != mine && s_testRunners[i]->wants()) return true;
  return false;
}

bool     usingProfile()     { return s_brewOn && s_useProfile; }
uint8_t  profileStep()      { return usingProfile() ? (s_step < s_shotProfile.stepCount ? s_step + 1 : s_shotProfile.stepCount) : 0; }
uint8_t  profileStepCount() { return usingProfile() ? s_shotProfile.stepCount : 0; }
double   profileTargetBar() { return usingProfile() ? s_profileTargetBar : 0; }

ShotState state()     { return s_state; }
bool      brewSwitchOn() { return s_brewOn; }
uint32_t  shotSeconds() { return s_seconds; }

bool pressureReadable() {
  return s_brewOn && !valve::isReleased() && s_state != ShotState::kHold && s_elapsedMs >= config::kPressureIgnoreStartMs;
}

}  // namespace shot
