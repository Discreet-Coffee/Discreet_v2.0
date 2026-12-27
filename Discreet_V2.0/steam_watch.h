// ============================================================================
//  steam_watch.h  -  steaming: is it hot enough, is the steam valve open, and has it been shut again
//
//  (Skorch, 2026-12-27, V2.4.2) There is no sensor on the steam valve, but the temperature gives it
//  away: with the valve open it hardly climbs, however hard the heater works, and once the valve is
//  shut it shoots up.
//
//  Going by the climb alone is not good enough: just after "steam ready" the heater also works hard
//  with the valve shut, because the water is still catching up with the metal the sensor sits in. So a
//  small model of a boiler with its valve shut (heating element, metal, water) runs beside the real
//  one and is given the same heat. Where the real one stays behind, the missing heat went out as steam.
//
//    heating    on the way up. The valve is taken to be shut, so this is also where the model learns
//               how strong this machine's heater is
//    ready      at steam heat (one beep)
//    steaming   the valve is open: heat is going missing
//    finished   the valve is shut again after some real steaming, so temperature.cpp goes back to brew
//    timed out  nothing happened for kSteamIdleMs, neither steaming nor shutting the valve: back to brew as well
//
//  A short purge of the steam wand is not steaming, and does not finish anything.
//  It only watches: the heater, its limits and its errors are temperature.cpp's.
// ============================================================================
#pragma once

#include <stdint.h>

#include "types.h"

namespace steam_watch {

void begin();                        // at power-on

void start();                        // STEAM was tapped
void stop();                         // BREW, CLOSE, FLUSH or saved settings: steam mode is over, nothing more to say
void dismiss();                      // "finished" or "timed out" has been seen (the brew switch went on)

enum class Event : uint8_t { kNone, kReady, kFinished, kTimedOut };

// One good reading of the thermocouple, right after the heater has been set (every kPidIntervalMs, in
// steam mode or not). On kFinished and kTimedOut the caller ends steam mode.
Event update(double sensorC, double steamTargetC, bool heaterOn, uint32_t nowMs);

SteamState state();

// For the log of a test: the heat that is going missing (degrees a second off the water; about 0 with the
// valve shut), and how strong this heater is against the one the model was made from (1 = the same).
double missingHeat();
double heaterStrength();

}  // namespace steam_watch
