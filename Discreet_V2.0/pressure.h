// ============================================================================
//  pressure.h  -  the pressure sensor (0 to 3.3 V on an analogue pin)
//
//  The sensor sits before the solenoid, so between shots, and after the valve
//  relay has fired, it only sees boiler pressure. The reading is therefore shown
//  as zero unless the shot module says it can be trusted.
//
//  Also watches for error E2, during a shot only: the reading still at the top of
//  its scale (about 12 bar) for 2 s means the sensor is stuck or the solenoid did
//  not open (it dumps the boiler pressure when a shot starts). E2 clears when the
//  shot ends. Between shots a reading of 12 bar is normal on a Gaggia Classic.
// ============================================================================
#pragma once

#include <stdint.h>

namespace pressure {

void begin();

// readable: true only while a shot is running, past its first half second, and
// before the valve relay has fired. Call on every pass of the main loop.
void update(bool readable, uint32_t nowMs);

double bar();        // 0 when not readable, otherwise the latest reading in bar (2 decimals)

// What the sensor reads this moment, shot or no shot: the boiler. For steam mode, which sees in it whether the steam
// valve is open (steam_watch.h). Nothing else goes by it: between shots it can be 12 bar, and 0 does not mean it is safe to open.
double boilerBarNow();

// E2 watching, on by default. Only the OPV check (opv_check.h) turns it off, for its run:
// it pumps against a blind basket with the reading at its top on purpose (Skorch, 2026-12-20).
// Turning it off forgets any count and clears E2.
void setStuckCheck(bool on);

}  // namespace pressure
