// ============================================================================
//  pressure.h  -  the pressure sensor (0 to 3.3 V on an analogue pin)
//
//  The sensor sits before the solenoid, so between shots, and after the valve
//  relay has fired, it only sees boiler pressure. The reading is therefore shown
//  as zero unless the shot module says it can be trusted.
//
//  Also watches for error E2 (reading stuck at the top of its scale).
// ============================================================================
#pragma once

#include <stdint.h>

namespace pressure {

void begin();

// readable: true only while a shot is running, past its first half second, and
// before the valve relay has fired. Call on every pass of the main loop.
void update(bool readable, uint32_t nowMs);

double bar();        // 0 when not readable, otherwise the latest reading in bar (2 decimals)
int    rawCount();   // latest raw reading, 0 to 4095

}  // namespace pressure
