// ============================================================================
//  steam_watch.h  -  steaming: is it hot enough, is the steam valve open, and has it been shut again
//
//  (Skorch, 2026-12-27, V2.4.2; the pressure and the stop in time since V2.4.3) There is no sensor on
//  the steam valve, but two things give it away:
//
//    the pressure  shut, the boiler is at 2 bar or more (12 when it is full of water). Open, it drops to
//                  about 1 bar within a quarter of a second, and it doubles within a second and a half
//                  of being shut again
//    the heat      open, the temperature hardly climbs, however hard the heater works. A small model of
//                  a boiler with its valve shut (heating element, metal, water) runs beside the real one
//                  and is given the same heat. Where the real one stays behind, the missing heat went
//                  out as steam
//
//  The pressure is quicker and surer, so it decides, with the heat as a second opinion for a valve that
//  is only turned down. The heat alone decides when the pressure sensor cannot see the boiler (PID only,
//  or a sensor somewhere else).
//
//    heating    on the way up (or up again). The first time the valve is taken to be shut, so this is
//               also where the model learns how strong this machine's heater is
//    ready      at steam heat (one beep)
//    steaming   the valve is open
//    finished   the valve is shut again after some real steaming, so temperature.cpp goes back to brew
//    timed out  nothing happened for kSteamIdleMs, neither steaming nor shutting the valve: back to brew as well
//
//  A short purge of the steam wand is not steaming, and does not finish anything.
//
//  The model also knows how much heat is still on its way (peakAheadC). At about 139 C as shown, a Gaggia's
//  own steam thermostat cuts the heater, and it only comes back at about 110 C, more than a minute later.
//  So in steam mode temperature.cpp stops the heater in time. Otherwise this only watches: the heater, its
//  limits and its errors are temperature.cpp's.
// ============================================================================
#pragma once

#include <stdint.h>

#include "types.h"

namespace steam_watch {

void begin();                        // at power-on

void start();                        // STEAM was tapped
void stop();                         // BREW, CLOSE, FLUSH or saved settings: steam mode is over, nothing more to say
void dismiss();                      // "finished" or "timed out" has been seen (the brew switch went on)
void brewSwitch(bool on);            // every pass: while it is on the group valve lets the pressure out, which says nothing about the steam valve

enum class Event : uint8_t { kNone, kReady, kFinished, kTimedOut };

// One good reading of the thermocouple, right after the heater has been set (every kPidIntervalMs, in
// steam mode or not), and what the pressure sensor reads then (kNoBar: there is none to go by; only looked
// at in steam mode). On kFinished and kTimedOut the caller ends steam mode.
constexpr double kNoBar = -1;
Event update(double sensorC, double steamTargetC, bool heaterOn, double boilerBar, uint32_t nowMs);

SteamState state();
bool steamMode();                    // heating, ready or steaming

// The hottest the sensor would still get if the heater stopped now, with the steam valve shut.
double peakAheadC();
bool enoughHeat(double steamTargetC);   // that is hot enough: in steam mode the heater stops

// For the log of a test: the heat that is going missing (degrees a second off the water; about 0 with the
// valve shut), and how strong this heater is against the one the model was made from (1 = the same).
double missingHeat();
double heaterStrength();

}  // namespace steam_watch
