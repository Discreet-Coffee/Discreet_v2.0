// Everything that keeps the machine safe runs in the main loop. If a pass takes longer than kLoopStallMs, this small separate task switches
// the heater off until the loop carries on. The pump is left as it is: a freeze must never stop a coffee (Skorch). No restart.
#pragma once

#include <stdint.h>

namespace loop_guard {

void begin();                 // starts the guard. Call at the end of setup()
void alive(uint32_t nowMs);   // at the start of every pass of loop()

// The guard's check, made every config::kLoopGuardCheckMs by its task (and by the tests):
// true while the loop is stuck, with the heater forced off.
bool check(uint32_t nowMs);
uint32_t trips();             // how many times it has stepped in since start-up

}  // namespace loop_guard
