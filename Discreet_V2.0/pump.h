// The pump (a mains dimmer): holds its power and trims it to keep the pressure on target. The shot module decides when.
#pragma once

#include <stdint.h>

namespace pump {

// Starts the dimmer. The zero-cross input pin must already be set up.
void begin();

void stop();                                   // power 0
void boost();                                  // full power, applied now
void runAt(uint8_t power);                     // a fixed power, applied now (the flow test, flow_lab.h)
void startAt(double targetBar);                // start power for a pressure target, applied now. Becomes the target
// Moves the target without touching the power (a profile ramp: the trimming in
// regulate() follows it, and the overpressure cut uses it).
void setTarget(double targetBar);
void regulate(double pressureBar, uint32_t nowMs);  // trim toward the target and cut on overpressure (every 50 ms)

// Sets the stored power for a target WITHOUT applying it. The + and - buttons
// for pre-infusion time and pressure did this in the prototype, and the pump
// power shown on the screen follows it.
void presetPowerFor(double targetBar);

// Dimmer to zero, keeping the stored power (used when a Wi-Fi update starts).
void pause();
// For the loop guard (loop_guard.h), from its own task: the dimmer off, nothing else changed,
// so a shot that carries on sets the power again on its next pass.
void offNow();

uint8_t power();            // the stored power (the regulator works from this)
uint8_t appliedPower();     // what the pump is actually being driven at now: 0 when stopped,
                            // paused or cut for overpressure (what the screen shows)
double  targetBar();

}  // namespace pump
