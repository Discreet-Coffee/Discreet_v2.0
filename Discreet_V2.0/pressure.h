// The pressure sensor. It sits on the boiler side of the solenoid, so between shots it reads the closed boiler: 12 bar is normal then. The
// pressure is shown as zero unless the shot module says it can be trusted. E2 is watched at the start of a shot only.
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
// it pumps against a blind basket with the reading at its top on purpose.
// Turning it off forgets any count and clears E2.
void setStuckCheck(bool on);

}  // namespace pressure
