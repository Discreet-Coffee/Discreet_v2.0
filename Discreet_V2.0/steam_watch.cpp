#include "steam_watch.h"

#include <Arduino.h>
#include <math.h>

#include "config.h"

namespace steam_watch {

namespace {

SteamState s_state = SteamState::kOff;
bool       s_justStarted = false;        // STEAM was tapped since the last reading. Its time is the next reading's: a command comes in the
                                         // middle of a pass of the main loop, when millis() is already past the time that pass goes by
bool       s_wasReady = false;           // at steam heat, and told so
bool       s_everReady = false;          // it has been since STEAM was tapped
bool       s_brewSwitch = false;
uint32_t   s_idleSinceMs = 0;            // STEAM, ready, or the valve last opened or shut: nothing has happened since then

// The valve
bool     s_open = false;
double   s_openBar = 0;                  // the pressure while it is open
uint32_t s_lowFor = 0;                   // readings with the pressure down since it opened, or since the beep if that came later
uint32_t s_doubledFor = 0;               // readings in a row with it back up
float    s_bars[config::kSteamHighReadings] = {0};   // shut: the last few seconds of it
uint8_t  s_barCount = 0;
uint8_t  s_barNext = 0;

uint32_t msOf(uint32_t readings) { return readings * config::kPidIntervalMs; }

// The valve is shut, or taken to be. The next opening is a fall from what the pressure is from here on.
void setShut() {
  s_open = false;
  s_barCount = 0;
  s_barNext = 0;
}

// Shut until now: has the pressure just dropped?
void watchForOpening(double bar) {
  double highest = 0;
  for (uint8_t i = 0; i < s_barCount; i++) highest = fmax(highest, s_bars[i]);
  s_bars[s_barNext] = static_cast<float>(bar);
  s_barNext = (s_barNext + 1) % config::kSteamHighReadings;
  if (s_barCount < config::kSteamHighReadings) s_barCount++;
  if (highest - bar < config::kSteamOpensByBar || bar >= config::kSteamOpensTo * highest) return;
  s_open = true;
  s_openBar = bar;
  s_lowFor = 0;
  s_doubledFor = 0;
}

// Open until now: true once the pressure has doubled, after enough steaming.
bool shutAfterSteaming(double bar) {
  if (bar < config::kSteamStillLowTimes * s_openBar) {                   // still down: this is its pressure, followed quickly down and slowly up
    s_openBar += (bar < s_openBar ? config::kSteamFollowDown : config::kSteamFollowUp) * (bar - s_openBar);
    s_lowFor++;
  }
  const bool doubled = bar >= config::kSteamShutTimes * s_openBar && bar - s_openBar >= config::kSteamShutByBar;
  s_doubledFor = doubled ? s_doubledFor + 1 : 0;
  if (msOf(s_doubledFor) < config::kSteamShutMs) return false;
  setShut();
  watchForOpening(bar);                                                  // (the next jug can start straight away)
  return s_everReady && msOf(s_lowFor) >= config::kSteamRealMs;          // or was it just a purge?
}

}  // namespace

void begin() {
  s_state = SteamState::kOff;
  s_brewSwitch = false;
  s_wasReady = false;
  s_everReady = false;
  setShut();
}

void start() {
  s_state = SteamState::kHeating;
  s_justStarted = true;
  s_wasReady = false;
  s_everReady = false;
  setShut();
}

void stop() { s_state = SteamState::kOff; }

void dismiss() {
  if (s_state == SteamState::kFinished || s_state == SteamState::kTimedOut) s_state = SteamState::kOff;
}

void brewSwitch(bool on) { s_brewSwitch = on; }

Event update(double sensorC, double steamTargetC, double boilerBar, uint32_t nowMs) {
  if (!steamMode()) return Event::kNone;
  if (s_justStarted) s_idleSinceMs = nowMs;
  s_justStarted = false;

  const bool wasOpen = s_open;
  if (s_brewSwitch || boilerBar < 0) {
    setShut();
  } else if (!s_open) {
    watchForOpening(boilerBar);
  } else if (shutAfterSteaming(boilerBar)) {
    s_state = SteamState::kFinished;
    return Event::kFinished;
  }
  if (s_open != wasOpen) s_idleSinceMs = nowMs;        // (not all the while it is open: a mistake must not keep steam on for ever)

  Event event = Event::kNone;
  if (!s_wasReady && sensorC > steamTargetC - config::kSteamReadyBelowC) {
    s_wasReady = true;
    if (!s_open || !s_everReady) event = Event::kReady;   // (cooled down while steaming, and back up: no beep)
    if (!s_everReady) {                                // the first beep (not each time it comes back, or it would never time out)
      s_everReady = true;
      s_idleSinceMs = nowMs;
      s_lowFor = 0;                                    // a valve that is still open was only purging until now: steaming counts from here
    }
  }
  if (s_wasReady && !s_open && sensorC < steamTargetC - config::kSteamAgainBelowC) s_wasReady = false;   // cooled down: it says so, and beeps again
  const bool steaming = s_open && s_everReady && s_lowFor > 0;   // (after a purge just before the beep the pressure can still be on its way back up)
  s_state = steaming ? SteamState::kSteaming : s_wasReady ? SteamState::kReady : SteamState::kHeating;

  if (nowMs - s_idleSinceMs >= config::kSteamIdleMs) {
    s_state = SteamState::kTimedOut;
    return Event::kTimedOut;
  }
  return event;
}

SteamState state() { return s_state; }
bool steamMode() { return s_state == SteamState::kHeating || s_state == SteamState::kReady || s_state == SteamState::kSteaming; }
bool beenReady() { return s_everReady; }

}  // namespace steam_watch
