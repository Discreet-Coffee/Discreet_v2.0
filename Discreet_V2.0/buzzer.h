// The beeper only says how serious it is: 2 long = something is wrong, 2 short = look at the screen, 1 short = just so you know.
// The most serious goes first and cuts in on a lesser one, which then plays again. Which event makes which beep: beepFor() in types.h.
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
