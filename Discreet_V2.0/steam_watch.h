// ============================================================================
//  steam_watch.h  -  steaming: is it hot enough, is the steam valve open, and has it been shut again
//
//  (Skorch, 2026-12-27; since V2.4.4 it goes by the pressure and nothing else.) There is no sensor on the
//  steam valve, but the pressure sensor reads the boiler. Shut, the boiler is at 2 bar or more (12 when it
//  is full of water). Open, it drops to about 1 within a quarter of a second, and it doubles within a second
//  and a half of being shut again.
//
//    heating    on the way up (or up again). If the pressure drops before the first beep, somebody is purging
//               the steam wand: that is not steaming, and nothing is said about it (Skorch, V2.4.5)
//    ready      at steam heat (one beep): open the steam valve now
//    steaming   the pressure has dropped, or was still down at the beep: the valve is open
//    finished   the pressure was down for 10 seconds or more since the beep and has doubled: the valve is shut again, so
//               temperature.cpp goes back to brew
//    timed out  10 minutes with nobody opening or shutting the valve: back to brew as well
//
//  A short purge of the steam wand does not finish anything. Without a pressure sensor (PID only) it cannot
//  tell: then steam ends with BREW or CLOSE, or after the 10 minutes.
//
//  This only watches. The heater, its limits and its errors are temperature.cpp's.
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

// Every good reading of the thermocouple (every kPidIntervalMs), and what the pressure sensor reads then
// (kNoBar: there is none). On kFinished and kTimedOut the caller ends steam mode.
constexpr double kNoBar = -1;
Event update(double sensorC, double steamTargetC, double boilerBar, uint32_t nowMs);

SteamState state();
bool steamMode();                    // heating, ready or steaming
bool beenReady();                    // it has been at steam heat since STEAM was tapped

}  // namespace steam_watch
