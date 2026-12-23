// ============================================================================
//  buzzer.cpp  -  see buzzer.h for what each function promises.
//
//  How it works: the beep that is sounding is held as a list of steps
//  (sound on for N ms, silence for N ms, ...). update() looks at the clock and
//  moves along that list. Nothing in this file ever waits.
// ============================================================================
#include "buzzer.h"

#include <Arduino.h>

#include "config.h"
#include "pins.h"

namespace buzzer {

namespace {

constexpr uint8_t kBeeps = 3;            // the values of Beep, the most serious last (types.h)

// Which beeps are waiting, and the one that is sounding. Shared with other tasks, so every change is
// made inside the lock.
portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
bool         s_waiting[kBeeps] = {};
bool         s_active = false;
Beep         s_current = Beep::kInfo;

// Only update() and silence() use these.
BeepStep     s_steps[kMaxBeepSteps];
size_t       s_stepCount = 0;
size_t       s_stepIndex = 0;
uint32_t     s_stepStartMs = 0;
uint32_t     s_nextStartAllowedMs = 0;   // beeps never run into each other
bool         s_outputOn = false;

uint8_t indexOf(Beep beep) { return static_cast<uint8_t>(beep); }

// True if a time has been reached, correct even when the clock wraps round.
bool reached(uint32_t now, uint32_t target) {
  return static_cast<int32_t>(now - target) >= 0;
}

void setOutput(bool on) {
  if (on == s_outputOn) return;
  s_outputOn = on;
  digitalWrite(pins::kBuzzer, on ? HIGH : LOW);
}

// The most serious beep that is waiting.
void startNext(uint32_t now) {
  bool found = false;
  portENTER_CRITICAL(&s_lock);
  for (uint8_t i = kBeeps; i > 0 && !found; i--) {
    if (!s_waiting[i - 1]) continue;
    s_waiting[i - 1] = false;
    s_current = static_cast<Beep>(i - 1);
    s_active = found = true;
  }
  portEXIT_CRITICAL(&s_lock);
  if (!found) return;
  s_stepCount = patternFor(s_current, s_steps);
  s_stepIndex = 0;
  s_stepStartMs = now;
  setOutput(s_steps[0].on);
}

void stopCurrent() {
  portENTER_CRITICAL(&s_lock);
  s_active = false;
  portEXIT_CRITICAL(&s_lock);
  setOutput(false);
}

}  // namespace

size_t patternFor(Beep beep, BeepStep* steps) {
  if (beep == Beep::kInfo) {
    steps[0] = {true, config::kBeepShortMs};
    return 1;
  }
  const uint32_t each = beep == Beep::kProblem ? config::kBeepLongMs : config::kBeepShortMs;
  steps[0] = {true, each};
  steps[1] = {false, config::kBeepGapMs};
  steps[2] = {true, each};
  return 3;
}

void begin() {
  pinMode(pins::kBuzzer, OUTPUT);
  s_outputOn = true;            // force the first write
  silence();
  s_nextStartAllowedMs = millis();
}

void play(Beep beep) {
  if (indexOf(beep) >= kBeeps) return;
  portENTER_CRITICAL(&s_lock);
  if (!(s_active && s_current == beep)) s_waiting[indexOf(beep)] = true;
  portEXIT_CRITICAL(&s_lock);
}

void update() {
  const uint32_t now = millis();

  // 1. Something is wrong and a lesser beep is sounding: cut in. The other one plays again afterwards.
  portENTER_CRITICAL(&s_lock);
  const bool cutIn = s_active && s_current != Beep::kProblem && s_waiting[indexOf(Beep::kProblem)];
  if (cutIn) s_waiting[indexOf(s_current)] = true;
  portEXIT_CRITICAL(&s_lock);
  if (cutIn) {
    stopCurrent();
    s_nextStartAllowedMs = now;
  }

  // 2. Move along the beep that is sounding.
  if (s_active) {
    while (s_active && reached(now, s_stepStartMs + s_steps[s_stepIndex].durationMs)) {
      s_stepStartMs += s_steps[s_stepIndex].durationMs;
      s_stepIndex++;
      if (s_stepIndex >= s_stepCount) {
        stopCurrent();
        s_nextStartAllowedMs = s_stepStartMs + config::kBeepQuietMs;
      }
    }
    if (s_active) setOutput(s_steps[s_stepIndex].on);
  }

  // 3. Nothing sounding: start the next one waiting, if the gap has passed.
  if (!s_active && reached(now, s_nextStartAllowedMs)) startNext(now);
}

void silence() {
  portENTER_CRITICAL(&s_lock);
  for (bool& waiting : s_waiting) waiting = false;
  portEXIT_CRITICAL(&s_lock);
  stopCurrent();
}

bool isBusy() {
  portENTER_CRITICAL(&s_lock);
  bool busy = s_active;
  for (const bool waiting : s_waiting) busy = busy || waiting;
  portEXIT_CRITICAL(&s_lock);
  return busy;
}

}  // namespace buzzer
