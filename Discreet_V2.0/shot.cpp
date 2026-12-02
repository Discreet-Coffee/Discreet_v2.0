// ============================================================================
//  shot.cpp  -  the pre-infusion, bloom and extraction logic is the prototype's.
// ============================================================================
#include "shot.h"

#include <Arduino.h>

#include "config.h"
#include "faults.h"
#include "pins.h"
#include "pressure.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "valve.h"

namespace shot {

namespace {

ShotState s_state = ShotState::kIdle;
bool      s_brewOn = false;
uint32_t  s_brewOnMs = 0;            // when the brew switch went on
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

bool switchIsOn() { return digitalRead(pins::kDimmerSync) == LOW; }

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

void startShot(uint32_t nowMs) {
  s_brewOn = true;
  s_brewOnMs = nowMs;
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

  scale::startShot(nowMs);
  if (scale::holding()) {
    s_state = ShotState::kHold;
    pump::stop();                                   // pump stays off while the scale is zeroed
  } else {
    s_state = ShotState::kPreinfusion;
  }
}

void endShot() {
  // The pump is left as it was, as in the prototype (the screen keeps showing the last pump power).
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

}  // namespace

void begin() { pinMode(pins::kDimmerSync, INPUT); }

void update(uint32_t nowMs) {
  // The brew switch has gone on.
  if (!s_brewOn && !settings::active().pidOnly && switchIsOn()) startShot(nowMs);
  if (!s_brewOn) return;

  if (!s_weightReached && !s_aborted) {
    // The load cell hold has finished: the pump starts and the shot clock starts.
    if (s_state == ShotState::kHold && !scale::holding()) {
      s_state = ShotState::kPreinfusion;
      s_clockStartMs = nowMs;
    }

    if (s_state != ShotState::kHold) {
      s_elapsedMs = nowMs - s_clockStartMs;
      s_seconds = s_elapsedMs / 1000;

      if (faults::isActive(FaultCode::kPressureSensor)) {
        abortShot(FaultCode::kPressureSensor, nowMs);
      } else if (nowMs - s_brewOnMs >= config::kMaxShotMs) {
        abortShot(FaultCode::kMaxShotTime, nowMs);
      } else {
        runPhases(nowMs);
        if (!s_aborted &&
            scale::cutOffReached(nowMs, settings::active().targetWeightG, settings::active().weightOffsetG)) {
          s_weightReached = true;
          s_valvePending = true;
          s_valveDueFromMs = nowMs;
          stopPumpAndEnd(ShotState::kWeightReached);
        }
      }
    }
  }

  // The valve releases a moment after the pump stops.
  if (s_valvePending && !valve::isReleased() && nowMs - s_valveDueFromMs >= config::kValveDelayMs) {
    valve::release();
  }

  // The brew switch going off: it must read off for a run of passes AND a minimum time.
  if (digitalRead(pins::kDimmerSync) == HIGH) {
    if (s_offPasses == 0) s_offSinceMs = nowMs;
    s_offPasses++;
  } else {
    s_offPasses = 0;
  }
  if (s_offPasses >= config::kBrewSwitchOffPasses && nowMs - s_offSinceMs >= config::kBrewSwitchOffMinMs) {
    endShot();
  }
}

ShotState state()     { return s_state; }
bool      brewSwitchOn() { return s_brewOn; }
uint32_t  shotSeconds() { return s_seconds; }

bool pressureReadable() {
  return s_brewOn && !valve::isReleased() && s_state != ShotState::kHold && s_elapsedMs >= config::kPressureIgnoreStartMs;
}

}  // namespace shot
