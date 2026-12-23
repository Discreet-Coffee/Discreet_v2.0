// ============================================================================
//  buzzer.h  -  the beeper
//
//  A beep only says how serious it is (Skorch, 2026-12-23). What it is, with its code (E3, H1...) and
//  what to do, is on the touchscreen and the web page:
//
//    2 long    something is wrong (every error)
//    2 short   look at the screen, it needs you (every heads-up, and whenever the pump waits for you)
//    1 short   just so you know (Wi-Fi connected, steam ready, a test passed)
//
//  Until then each code had its own count of beeps, up to twelve, and nobody could count them.
//
//  This module never waits: it works out which beep is due every time update() is called, so the main
//  loop keeps running at full speed. The most serious goes first, and "something is wrong" cuts in on a
//  lesser beep, which then plays again. One that is already sounding or waiting is not added twice.
//
//  Timings are in config.h (section 11). Which event makes which beep: beepFor(...) in types.h.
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

// Asks for a beep. Safe to call from any task (for example the Bluetooth task), because it only
// notes that this beep is waiting.
void play(Beep beep);

// Stops the sound now and forgets everything that was waiting.
void silence();

// True while a beep is sounding or waiting.
bool isBusy();

// The shape of each beep. Public so it can be tested on its own.
struct BeepStep {
  bool     on;
  uint32_t durationMs;
};
constexpr size_t kMaxBeepSteps = 3;

// Fills the array (room for kMaxBeepSteps) with the steps of a beep: sound on, silence, sound on.
// Returns how many there are.
size_t patternFor(Beep beep, BeepStep* steps);

}  // namespace buzzer
