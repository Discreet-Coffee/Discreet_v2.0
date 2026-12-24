// ============================================================================
//  loop_guard.h  -  switches the heater and the pump off if the main loop freezes
//
//  Everything that keeps the machine safe (the over-temperature lock, the pump's
//  overpressure cut, the shot limits) runs in the one main loop. If a pass ever
//  hangs (a stuck library call, a slow web request), the heater and pump would stay
//  as they were with nothing watching them. A small separate task checks that the
//  loop keeps going: if it has not finished a pass for config::kLoopStallMs (1 s),
//  it switches the heater relay and the pump off, and keeps them off while the loop
//  is stuck. When the loop carries on, it takes them back as normal (the heater at
//  its next PID step, the pump on its next pass during a shot) and says on the
//  serial port how long it was stuck. No restart: settings and the shot carry on.
//  (Skorch, 2026-12-18; the audit's S1.)
// ============================================================================
#pragma once

#include <stdint.h>

namespace loop_guard {

void begin();                 // starts the guard. Call at the end of setup()
void alive(uint32_t nowMs);   // at the start of every pass of loop()

// The guard's check, made every config::kLoopGuardCheckMs by its task (and by the tests):
// true while the loop is stuck, with the heater and pump forced off.
bool check(uint32_t nowMs);
uint32_t trips();             // how many times it has stepped in since start-up

}  // namespace loop_guard
