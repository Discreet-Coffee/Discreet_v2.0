#include "steam_watch.h"

#include <Arduino.h>
#include <math.h>

#include "config.h"

namespace steam_watch {

namespace {

SteamState s_state = SteamState::kOff;
bool       s_justStarted = false;        // STEAM was tapped since the last reading. Its time is the next reading's: a command comes in the
                                         // middle of a pass of the main loop, when millis() is already past the time that pass goes by
bool       s_learning = false;           // on the way up for the first time since STEAM was tapped
bool       s_wasReady = false;           // at steam heat, and told so
bool       s_everReady = false;          // it has been since STEAM was tapped
bool       s_brewSwitch = false;
uint32_t   s_idleSinceMs = 0;            // STEAM, ready, or the valve last opened or shut: nothing has happened since then

// The model: three temperatures where the real boiler only shows one. The sensor sits in the metal.
struct Boiler { double elementC, metalC, waterC; };
Boiler   s_boiler = {0, 0, 0};
bool     s_following = false;            // false: it starts again from the next reading
uint32_t s_lastMs = 0;
uint32_t s_heaterWas = 0;                // the heater at the last 32 readings, the newest in bit 0
double   s_missing = 0;                  // degrees a second going missing from the water
double   s_strength = 1;                 // this heater against the model's; kept until power-off

// The valve
bool     s_open = false;
bool     s_openByPressure = false;       // that is how it was noticed
bool     s_heatAgrees = false;           // heat has gone missing since it opened
uint32_t s_overFor = 0;                  // readings in a row with heat going missing...
uint32_t s_underFor = 0;                 // ...and, once open, with hardly any going missing
uint32_t s_risenFor = 0;                 // readings in a row with the pressure back up...
uint32_t s_upFor = 0;                    // ...and on its way there
uint32_t s_openFor = 0;                  // readings since it opened...
uint32_t s_steamedFor = 0;               // ...and those with the pressure down: really open
double   s_noticedSum = 0;               // the missing heat since that was noticed, for its average
uint32_t s_noticedFor = 0;
double   s_steamingBar = 0;              // the pressure while it is open
bool     s_seesBoiler = false;           // the pressure sensor reads the boiler: it has shown some pressure since STEAM was tapped
float    s_bars[config::kSteamHighReadings] = {0};   // the last few seconds of it
uint8_t  s_barCount = 0;
uint8_t  s_barNext = 0;

uint32_t msOf(uint32_t readings) { return readings * config::kPidIntervalMs; }

// The heater a while ago: what the sensor feels now.
bool heaterWas(uint8_t readingsAgo) { return ((s_heaterWas >> readingsAgo) & 1u) != 0; }

// The model, one reading further. heatC: what the heater gives the element (degrees a second).
void step(Boiler& b, double heatC, double missing) {
  const double dt = config::kPidIntervalMs / 1000.0;
  const double toMetal = b.elementC - b.metalC;
  const double toWater = b.metalC - b.waterC;
  b.elementC += dt * (heatC - config::kBoilerElementLoses * toMetal);
  b.metalC   += dt * (config::kBoilerMetalGains * toMetal - config::kBoilerMetalLoses * toWater);
  b.waterC   += dt * (config::kBoilerWaterGains * toWater - missing);
}

// The next step of the model, then put right by what the sensor says. The surprise in each reading is
// shared out over the element, the metal and the water, and over the one thing that is not known: how
// strong the heater is while it is learning, and the missing heat after that.
void followBoiler(double sensorC, bool heaterOn, uint32_t nowMs) {
  if (nowMs - s_lastMs > config::kSteamGapMs) s_following = false;   // no readings for a while (E3, a file upload)
  s_lastMs = nowMs;
  s_heaterWas = (s_heaterWas << 1) | (heaterOn ? 1u : 0u);
  if (!s_following) {
    s_following = true;
    s_boiler = {sensorC, sensorC, sensorC};
    s_missing = 0;
  }

  const bool heat = heaterWas(config::kSteamLagReadings);
  step(s_boiler, heat ? config::kBoilerHeat * s_strength : 0.0, s_missing);
  const double surprise = sensorC - s_boiler.metalC;
  const double* share = s_learning ? config::kSteamLearnShare : config::kSteamWatchShare;
  s_boiler.elementC += share[0] * surprise;
  s_boiler.metalC   += share[1] * surprise;
  s_boiler.waterC   += share[2] * surprise;
  if (!s_learning) {
    s_missing += share[3] * surprise;
    return;
  }
  s_missing = 0;
  if (heat) s_strength = constrain(s_strength + share[3] * surprise, config::kSteamStrengthMin, config::kSteamStrengthMax);
}

// The highest pressure of the last few seconds.
double highestBar() {
  double highest = 0;
  for (uint8_t i = 0; i < s_barCount; i++) highest = fmax(highest, s_bars[i]);
  return highest;
}
void rememberBar(double bar) {
  s_bars[s_barNext] = static_cast<float>(bar);
  s_barNext = (s_barNext + 1) % config::kSteamHighReadings;
  if (s_barCount < config::kSteamHighReadings) s_barCount++;
}

// The valve is shut, or taken to be. The next opening is a fall from what the pressure is from here on.
void setShut() {
  s_open = false;
  s_overFor = 0;
  s_barCount = 0;
  s_barNext = 0;
}

void setOpen(bool byPressure, double bar) {
  s_open = true;
  s_openByPressure = byPressure;
  s_heatAgrees = !byPressure;
  s_openFor = byPressure ? 1 : s_overFor;
  s_steamedFor = s_openFor;
  s_overFor = 0;
  s_underFor = 0;
  s_risenFor = 0;
  s_upFor = 0;
  s_noticedSum = 0;
  s_noticedFor = 0;
  s_steamingBar = bar;
  s_learning = false;                    // what the heater does now says nothing about its strength
}

// The pressure of the open valve, followed quickly down and slowly up. True when it is back up: far up, or
// some way up and the heat that went missing has stopped doing so (a valve that is only turned down still takes heat).
bool pressureIsBack(double bar, bool heatIsBack) {
  if (bar < s_steamingBar) s_steamingBar += config::kSteamFollowDown * (bar - s_steamingBar);
  else if (bar < config::kSteamRiseTimes * s_steamingBar) s_steamingBar += config::kSteamFollowUp * (bar - s_steamingBar);
  if (bar - s_steamingBar < config::kSteamShutByBar) return false;
  return bar >= config::kSteamShutSureTimes * s_steamingBar || (heatIsBack && bar >= config::kSteamShutTimes * s_steamingBar);
}

// Is the valve open? True once it has been shut again after some real steaming (or the boiler is empty:
// then no heat goes missing any more either).
bool valveShutAfterSteaming(double bar) {
  const bool noBar = bar < 0;
  if (bar >= config::kSteamSeenBar) s_seesBoiler = true;
  s_overFor = s_missing > config::kSteamOpenOver * s_strength ? s_overFor + 1 : 0;
  const bool heatSaysOpen = msOf(s_overFor) >= config::kSteamOpenMs;

  if (!s_open) {
    if (!noBar && s_seesBoiler) {
      const double highest = highestBar();
      rememberBar(bar);
      if (highest - bar >= config::kSteamOpensByBar && bar < config::kSteamOpensTo * highest) setOpen(true, bar);
    } else if (heatSaysOpen) {
      setOpen(false, bar);
    }
    return false;
  }

  s_openFor++;
  s_noticedSum += s_missing;
  s_noticedFor++;
  if (heatSaysOpen) s_heatAgrees = true;
  const double usual = fmax(s_noticedSum / s_noticedFor, config::kSteamUsualMin * s_strength);
  s_underFor = s_heatAgrees && s_missing < config::kSteamShutPart * usual ? s_underFor + 1 : 0;
  if (s_openByPressure && !noBar) {
    s_risenFor = pressureIsBack(bar, s_heatAgrees && s_missing < config::kSteamShutHeatPart * usual) ? s_risenFor + 1 : 0;
    if (bar >= config::kSteamRiseTimes * s_steamingBar) {
      s_upFor++;
    } else {
      s_upFor = 0;
      s_steamedFor++;
    }
    if (s_risenFor == 0 && msOf(s_upFor) >= config::kSteamTurnedDownMs && s_missing >= config::kSteamShutPart * usual) {   // only turned down: from here on this is its pressure
      s_steamingBar = bar;
      s_steamedFor += s_upFor;
      s_upFor = 0;
      s_heatAgrees = true;
    }
  }

  if (msOf(s_risenFor) < config::kSteamRisenMs && msOf(s_underFor) < config::kSteamShutMs) return false;
  const bool wasSteaming = s_openByPressure ? msOf(s_steamedFor) >= config::kSteamRealByPressureMs
                                            : msOf(s_openFor - s_underFor) >= config::kSteamRealMs;   // or was it just a purge?
  setShut();
  if (!noBar) rememberBar(bar);
  return wasSteaming;
}

}  // namespace

void begin() {
  s_state = SteamState::kOff;
  s_learning = false;
  s_brewSwitch = false;
  s_following = false;
  s_heaterWas = 0;
  s_missing = 0;
  s_strength = 1;
  setShut();
}

void start() {
  s_state = SteamState::kHeating;
  s_justStarted = true;
  s_learning = true;
  s_wasReady = false;
  s_everReady = false;
  s_missing = 0;
  s_seesBoiler = false;
  setShut();
}

void stop() {
  s_state = SteamState::kOff;
  s_learning = false;
}

void dismiss() {
  if (s_state == SteamState::kFinished || s_state == SteamState::kTimedOut) s_state = SteamState::kOff;
}

void brewSwitch(bool on) { s_brewSwitch = on; }

Event update(double sensorC, double steamTargetC, bool heaterOn, double boilerBar, uint32_t nowMs) {
  // Learning stops a little before steam heat, so opening the valve early is noticed too.
  if (sensorC >= steamTargetC - config::kSteamLearnBelowC) s_learning = false;
  followBoiler(sensorC, heaterOn, nowMs);
  if (!steamMode()) return Event::kNone;
  if (s_justStarted) s_idleSinceMs = nowMs;
  s_justStarted = false;

  const bool wasOpen = s_open;
  if (s_brewSwitch) {
    setShut();
  } else if (!s_learning || boilerBar >= 0) {
    if (valveShutAfterSteaming(boilerBar)) {
      stop();
      s_state = SteamState::kFinished;
      return Event::kFinished;
    }
  }
  if (s_open != wasOpen) s_idleSinceMs = nowMs;        // (not all the while it is open: a mistake must not keep steam on for ever)

  Event event = Event::kNone;
  if (!s_wasReady && sensorC > steamTargetC - config::kSteamReadyBelowC) {
    s_wasReady = true;
    if (!s_everReady) s_idleSinceMs = nowMs;                           // (not each time it comes back, or it would never time out)
    s_everReady = true;
    if (!s_open) event = Event::kReady;                                // (already steaming: no beep)
  }
  if (s_wasReady && !s_open && sensorC < steamTargetC - config::kSteamAgainBelowC) s_wasReady = false;   // cooled down: it says so, and beeps again
  s_state = s_open ? SteamState::kSteaming : s_wasReady ? SteamState::kReady : SteamState::kHeating;

  if (nowMs - s_idleSinceMs >= config::kSteamIdleMs) {
    stop();
    s_state = SteamState::kTimedOut;
    return Event::kTimedOut;
  }
  return event;
}

SteamState state() { return s_state; }
bool steamMode() { return s_state == SteamState::kHeating || s_state == SteamState::kReady || s_state == SteamState::kSteaming; }

// The model runs on from where it is: first the heat that has already left the heater, then none. It never takes
// the heater for weaker than the model's: that would stop it too late.
double peakAheadC() {
  Boiler b = s_boiler;
  double highest = b.metalC;
  const double heatC = config::kBoilerHeat * fmax(s_strength, 1.0);
  for (uint8_t i = 1; i <= config::kSteamPeakReadings; i++) {
    const bool heat = i <= config::kSteamLagReadings && heaterWas(config::kSteamLagReadings - i);
    step(b, heat ? heatC : 0.0, 0);
    highest = fmax(highest, b.metalC);
  }
  return highest;
}

// While the valve is open the steam takes heat, so a little more is all right, until the pressure starts to come back.
bool enoughHeat(double steamTargetC) {
  const bool steaming = s_open && s_upFor == 0;
  return peakAheadC() >= steamTargetC + (steaming ? config::kSteamPeakOpenOverC : config::kSteamPeakOverC);
}

double missingHeat() { return s_missing; }
double heaterStrength() { return s_strength; }

}  // namespace steam_watch
