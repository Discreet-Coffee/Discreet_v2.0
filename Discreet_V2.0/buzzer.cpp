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

constexpr uint8_t kMaxCount = kHighestFaultCode;   // the biggest code number (E10)

// The beeps that are waiting. Errors are kept first, then heads-ups, then good
// news. Shared with other tasks, so every change is made inside the lock.
portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
BeepRequest  s_queue[config::kBeepQueueLength];
uint8_t      s_queueLength = 0;

// The beep that is sounding. Only update() and silence() change these (and only
// inside the lock when a beep starts or ends).
bool         s_active = false;
BeepRequest  s_current = {BeepKind::kGoodNews, 0};
BeepStep     s_steps[kMaxBeepSteps];
size_t       s_stepCount = 0;
size_t       s_stepIndex = 0;
uint32_t     s_stepStartMs = 0;
uint32_t     s_nextStartAllowedMs = 0;   // beeps never run into each other
bool         s_outputOn = false;

uint8_t priorityOf(BeepKind kind) {
  switch (kind) {
    case BeepKind::kError:   return 2;
    case BeepKind::kHeadsUp: return 1;
    case BeepKind::kGoodNews: break;
  }
  return 0;
}

bool sameRequest(const BeepRequest& a, const BeepRequest& b) {
  return a.kind == b.kind && a.count == b.count;
}

// True if a time has been reached, correct even when the clock wraps round.
bool reached(uint32_t now, uint32_t target) {
  return static_cast<int32_t>(now - target) >= 0;
}

void setOutput(bool on) {
  if (on == s_outputOn) return;
  s_outputOn = on;
  digitalWrite(pins::kBuzzer, on ? HIGH : LOW);
}

// Adds a request to the waiting list, in priority order. The lock must be held.
// atFrontOfGroup puts it ahead of others of the same priority (used when a beep
// that was cut off goes back to waiting). Returns false if there was no room.
bool insertByPriority(const BeepRequest& request, bool atFrontOfGroup) {
  const uint8_t p = priorityOf(request.kind);
  uint8_t index = 0;
  while (index < s_queueLength &&
         (atFrontOfGroup ? priorityOf(s_queue[index].kind) > p : priorityOf(s_queue[index].kind) >= p)) {
    index++;
  }
  if (s_queueLength == config::kBeepQueueLength) {
    // Full. Make room only by dropping a beep that matters less than this one.
    if (priorityOf(s_queue[s_queueLength - 1].kind) >= p) return false;
    s_queueLength--;
    if (index > s_queueLength) index = s_queueLength;
  }
  for (uint8_t i = s_queueLength; i > index; i--) s_queue[i] = s_queue[i - 1];
  s_queue[index] = request;
  s_queueLength++;
  return true;
}

void startNext(uint32_t now) {
  BeepRequest next;
  portENTER_CRITICAL(&s_lock);
  if (s_queueLength == 0) {
    portEXIT_CRITICAL(&s_lock);
    return;
  }
  next = s_queue[0];
  for (uint8_t i = 1; i < s_queueLength; i++) s_queue[i - 1] = s_queue[i];
  s_queueLength--;
  portEXIT_CRITICAL(&s_lock);

  s_stepCount = patternFor(next, s_steps, kMaxBeepSteps);
  if (s_stepCount == 0) return;                // not a valid beep, skip it

  portENTER_CRITICAL(&s_lock);
  s_current = next;
  s_active = true;
  portEXIT_CRITICAL(&s_lock);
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

// ---------------------------------------------------------------------------
//  The shape of each beep
// ---------------------------------------------------------------------------
size_t patternFor(BeepRequest request, BeepStep* steps, size_t maxSteps) {
  if (steps == nullptr || request.count == 0 || request.count > kMaxCount) return 0;

  size_t n = 0;
  bool ok = true;
  auto add = [&](bool on, uint32_t ms) {
    if (n < maxSteps) steps[n++] = {on, ms};
    else ok = false;
  };
  auto shorts = [&](uint8_t count) {
    for (uint8_t i = 0; i < count; i++) {
      add(true, config::kBeepShortMs);
      if (i + 1 < count) add(false, config::kBeepGapMs);
    }
  };

  switch (request.kind) {
    case BeepKind::kGoodNews:
      shorts(request.count);
      break;
    case BeepKind::kHeadsUp:                 // short beeps, then one long
      shorts(request.count);
      add(false, config::kBeepHeadsUpPauseMs);
      add(true, config::kBeepLongMs);
      break;
    case BeepKind::kError:                   // two long, then short beeps
      add(true, config::kBeepLongMs);
      add(false, config::kBeepErrorLongGapMs);
      add(true, config::kBeepLongMs);
      add(false, config::kBeepErrorPauseMs);
      shorts(request.count);
      break;
  }
  return ok ? n : 0;
}

// ---------------------------------------------------------------------------
//  Public functions
// ---------------------------------------------------------------------------
void begin() {
  pinMode(pins::kBuzzer, OUTPUT);
  s_outputOn = true;            // force the first write
  setOutput(false);
  portENTER_CRITICAL(&s_lock);
  s_queueLength = 0;
  s_active = false;
  portEXIT_CRITICAL(&s_lock);
  s_nextStartAllowedMs = millis();
}

void play(BeepRequest request) {
  if (request.count == 0 || request.count > kMaxCount) return;

  portENTER_CRITICAL(&s_lock);
  bool duplicate = s_active && sameRequest(s_current, request);
  for (uint8_t i = 0; i < s_queueLength && !duplicate; i++) {
    if (sameRequest(s_queue[i], request)) duplicate = true;
  }
  if (!duplicate) insertByPriority(request, false);
  portEXIT_CRITICAL(&s_lock);
}

void update() {
  const uint32_t now = millis();

  // 1. An error is waiting and something less important is sounding: cut in.
  if (s_active && priorityOf(s_current.kind) < 2) {
    portENTER_CRITICAL(&s_lock);
    bool errorWaiting = s_queueLength > 0 && priorityOf(s_queue[0].kind) == 2;
    portEXIT_CRITICAL(&s_lock);
    if (errorWaiting) {
      BeepRequest cutOff = s_current;
      stopCurrent();
      portENTER_CRITICAL(&s_lock);
      insertByPriority(cutOff, true);     // it plays again after the error
      portEXIT_CRITICAL(&s_lock);
      s_nextStartAllowedMs = now;
    }
  }

  // 2. Move along the beep that is sounding.
  if (s_active) {
    while (s_active && reached(now, s_stepStartMs + s_steps[s_stepIndex].durationMs)) {
      s_stepStartMs += s_steps[s_stepIndex].durationMs;
      s_stepIndex++;
      if (s_stepIndex >= s_stepCount) {
        stopCurrent();
        s_nextStartAllowedMs = s_stepStartMs + config::kBeepErrorPauseMs;   // quiet gap before the next one
      }
    }
    if (s_active) setOutput(s_steps[s_stepIndex].on);
  }

  // 3. Nothing sounding: start the next one waiting, if the gap has passed.
  if (!s_active && reached(now, s_nextStartAllowedMs)) startNext(now);
}

void silence() {
  portENTER_CRITICAL(&s_lock);
  s_queueLength = 0;
  portEXIT_CRITICAL(&s_lock);
  stopCurrent();
}

bool isBusy() {
  portENTER_CRITICAL(&s_lock);
  bool busy = s_active || s_queueLength > 0;
  portEXIT_CRITICAL(&s_lock);
  return busy;
}

}  // namespace buzzer
