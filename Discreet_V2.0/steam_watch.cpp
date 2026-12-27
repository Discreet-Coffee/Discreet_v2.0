#include "steam_watch.h"

#include <Arduino.h>
#include <math.h>

#include "config.h"

namespace steam_watch {

namespace {

SteamState s_state = SteamState::kOff;
bool       s_justStarted = false;        // STEAM was tapped since the last reading. Its time is the next reading's: a command comes in the
                                         // middle of a pass of the main loop, when millis() is already past the time that pass goes by
bool       s_wasReady = false;           // it has been at steam heat since STEAM was tapped
uint32_t   s_idleSinceMs = 0;            // STEAM, ready, or the valve last opened or shut: nothing has happened since then

// The model: three temperatures where the real boiler only shows one. The sensor sits in the metal.
bool     s_following = false;            // false: it starts again from the next reading
uint32_t s_lastMs = 0;
uint32_t s_heaterWas = 0;                // the heater at the last 32 readings, the newest in bit 0
double   s_elementC = 0, s_metalC = 0, s_waterC = 0;
double   s_missing = 0;                  // degrees a second going missing from the water
double   s_strength = 1;                 // this heater against the model's; kept until power-off

// The valve
bool     s_open = false;
uint32_t s_overFor = 0;                  // readings in a row over the "open" limit...
uint32_t s_underFor = 0;                 // ...and under the "shut" one
uint32_t s_openFor = 0;                  // readings since it opened
double   s_noticedSum = 0;               // the missing heat since that was noticed, for its average
uint32_t s_noticedFor = 0;

uint32_t msOf(uint32_t readings) { return readings * config::kPidIntervalMs; }

// The next step of the model, then put right by what the sensor says. The surprise in each reading is
// shared out over the element, the metal and the water, and over the one thing that is not known: how
// strong the heater is while it is learning, and the missing heat after that.
void followBoiler(double sensorC, bool heaterOn, bool learning, uint32_t nowMs) {
  if (nowMs - s_lastMs > config::kSteamGapMs) s_following = false;   // no readings for a while (E3, a file upload)
  s_lastMs = nowMs;
  s_heaterWas = (s_heaterWas << 1) | (heaterOn ? 1u : 0u);
  if (!s_following) {
    s_following = true;
    s_elementC = s_metalC = s_waterC = sensorC;
    s_missing = 0;
  }

  const double dt = config::kPidIntervalMs / 1000.0;
  const bool heat = ((s_heaterWas >> config::kSteamLagReadings) & 1u) != 0;   // what the sensor feels now left the heater a while ago
  const double toMetal = s_elementC - s_metalC;
  const double toWater = s_metalC - s_waterC;
  const double element = s_elementC + dt * ((heat ? config::kBoilerHeat * s_strength : 0.0) - config::kBoilerElementLoses * toMetal);
  const double metal   = s_metalC + dt * (config::kBoilerMetalGains * toMetal - config::kBoilerMetalLoses * toWater);
  const double water   = s_waterC + dt * (config::kBoilerWaterGains * toWater - s_missing);

  const double surprise = sensorC - metal;
  const double* share = learning ? config::kSteamLearnShare : config::kSteamWatchShare;
  s_elementC = element + share[0] * surprise;
  s_metalC   = metal + share[1] * surprise;
  s_waterC   = water + share[2] * surprise;
  if (!learning) {
    s_missing += share[3] * surprise;
    return;
  }
  s_missing = 0;
  if (heat) s_strength = constrain(s_strength + share[3] * surprise, config::kSteamStrengthMin, config::kSteamStrengthMax);
}

void shutValve() {
  s_open = false;
  s_overFor = 0;
  s_underFor = 0;
}

// Is the valve open? True once it has been shut again after some real steaming (or the boiler is empty:
// then nothing goes missing any more either).
bool valveShutAfterSteaming() {
  if (!s_open) {
    s_overFor = s_missing > config::kSteamOpenOver * s_strength ? s_overFor + 1 : 0;
    if (msOf(s_overFor) >= config::kSteamOpenMs) {
      s_open = true;
      s_openFor = s_overFor;
      s_underFor = 0;
      s_noticedSum = 0;
      s_noticedFor = 0;
    }
    return false;
  }

  s_openFor++;
  s_noticedSum += s_missing;
  s_noticedFor++;
  const double usual = fmax(s_noticedSum / s_noticedFor, config::kSteamUsualMin * s_strength);
  s_underFor = s_missing < config::kSteamShutPart * usual ? s_underFor + 1 : 0;
  if (msOf(s_underFor) < config::kSteamShutMs) return false;
  const bool wasSteaming = msOf(s_openFor - s_underFor) >= config::kSteamRealMs;   // or was it just a purge?
  shutValve();
  return wasSteaming;
}

}  // namespace

void begin() {
  s_state = SteamState::kOff;
  s_following = false;
  s_heaterWas = 0;
  s_missing = 0;
  s_strength = 1;
  shutValve();
}

void start() {
  s_state = SteamState::kHeating;
  s_justStarted = true;
  s_wasReady = false;
  s_missing = 0;
  shutValve();
}

void stop() { s_state = SteamState::kOff; }

void dismiss() {
  if (s_state == SteamState::kFinished || s_state == SteamState::kTimedOut) s_state = SteamState::kOff;
}

Event update(double sensorC, double steamTargetC, bool heaterOn, uint32_t nowMs) {
  const bool steamMode = s_state == SteamState::kHeating || s_state == SteamState::kReady || s_state == SteamState::kSteaming;
  // Learning stops a little before steam heat, so opening the valve early is noticed too.
  const bool learning = steamMode && !s_wasReady && sensorC < steamTargetC - config::kSteamLearnBelowC;
  followBoiler(sensorC, heaterOn, learning, nowMs);
  if (!steamMode) return Event::kNone;
  if (s_justStarted) s_idleSinceMs = nowMs;
  s_justStarted = false;

  const bool wasOpen = s_open;
  if (!learning && valveShutAfterSteaming()) {
    s_state = SteamState::kFinished;
    return Event::kFinished;
  }
  if (s_open != wasOpen) s_idleSinceMs = nowMs;        // (not all the while it is open: a mistake must not keep steam on for ever)

  Event event = Event::kNone;
  if (!s_wasReady && sensorC > steamTargetC - config::kSteamReadyBelowC) {
    s_wasReady = true;
    s_idleSinceMs = nowMs;
    if (!s_open) event = Event::kReady;                                // (already steaming: no beep)
  }
  s_state = s_open ? SteamState::kSteaming : s_wasReady ? SteamState::kReady : SteamState::kHeating;

  if (nowMs - s_idleSinceMs >= config::kSteamIdleMs) {
    s_state = SteamState::kTimedOut;
    return Event::kTimedOut;
  }
  return event;
}

SteamState state() { return s_state; }
double missingHeat() { return s_missing; }
double heaterStrength() { return s_strength; }

}  // namespace steam_watch
