// ============================================================================
//  shot.h  -  the shot: from the brew switch going on to it going off
//
//  The brew switch is read through the dimmer's zero-cross pin (LOW means the
//  switch is on). While it is on, this module runs the shot:
//
//    HOLD          (load cell only) pump off while the scale is zeroed
//    PRE-INFUSION  gentle pressure for a set time
//    BLOOM         pump off pause (only if bloom time is set)
//    EXTRACTION    full pressure until the shot is stopped
//    WEIGHT REACHED  pump off, then the valve relay releases the pressure
//
//  It also ends the shot itself, and raises the error, in three cases:
//    E1 no pressure, E2 pressure sensor fault, E8 shot has run too long.
//
//  The switch turning off puts everything back to idle.
// ============================================================================
#pragma once

#include <stdint.h>

#include "types.h"

namespace shot {

// Sets up the brew switch input. Call before pump::begin().
void begin();

void update(uint32_t nowMs);          // every pass of the main loop, after scale::update()

ShotState state();
bool      brewSwitchOn();
uint32_t  shotSeconds();              // the shot timer. Stays at its last value between shots

// True while the pressure sensor reading is meaningful: switch on, past the
// first half second of the shot clock, and the valve not yet released.
bool pressureReadable();

}  // namespace shot
