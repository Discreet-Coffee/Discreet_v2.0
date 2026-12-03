// ============================================================================
//  buzzer.h  -  the beeper
//
//  Plays the three families of beeps from the "Beep and Error Codes" document:
//
//    Good news   1 to 4 short beeps
//    Heads-up    short beeps, then ONE long beep at the end
//    Error       TWO long beeps first, then short beeps (the number is the code)
//
//  The prototype stopped the whole program while it beeped (a steam beep froze
//  the pump and heater control for 0.6 seconds). This module never waits: it
//  works out which beep is due every time update() is called, so the main loop
//  keeps running at full speed.
//
//  Priority: errors play first and cut in on a beep that is already sounding,
//  then heads-ups, then good news. Beeps that are waiting keep their place.
//  A request identical to one that is already playing or waiting is ignored, so
//  an error that repeats cannot build up a queue.
//
//  Timings are in config.h (section 11).
// ============================================================================
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "types.h"

namespace buzzer {

// Configures the pin and makes sure the buzzer is off.
void begin();

// Call on every pass of the main loop.
void update();

// Asks for a beep. Safe to call from any task (for example the Bluetooth task),
// because it only adds to the waiting list. Use beepFor(...) from types.h to
// turn a code into a request.
void play(BeepRequest request);

// Stops the sound now and forgets everything that was waiting.
void silence();

// True while a beep is sounding or waiting.
bool isBusy();

// ---------------------------------------------------------------------------
//  The shape of each beep. Public so it can be tested and printed on its own.
// ---------------------------------------------------------------------------
struct BeepStep {
  bool     on;
  uint32_t durationMs;
};

constexpr size_t kMaxBeepSteps = 24;   // the longest pattern (error 10) needs 23

// Fills the array with the steps of a beep (sound on, silence, sound on, ...)
// and returns how many steps there are. 0 if the request is not valid.
size_t patternFor(BeepRequest request, BeepStep* steps, size_t maxSteps);

}  // namespace buzzer
