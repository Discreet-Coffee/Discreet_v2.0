// ============================================================================
//  tank.h  -  how much water is left in the tank (Skorch, 2026-12-23, V2.4.0)
//
//  There is no sensor in the tank. The machine counts the water the pump moves,
//  the way predicted weight does (the flow table and the pressure, predict.h),
//  from the last time the user said TANK REFILLED. Everything the pump does with
//  the brew switch on counts: shots, flushes and the tests.
//
//    left = tank size - (rate x water counted + offset)
//
//  Pumps differ, so until the user has said "it's empty" once the count is taken 10% higher, on purpose: better
//  a warning too early than a dry tank. That answer puts the rate right for this machine, for good. Only
//  a new pump test, which changes the table, sets it back.
//
//  The tank size is a setting (tankLitres; 0 = nothing to watch, for a machine
//  plumbed into the mains). In PID only the machine does not run the pump, so it
//  cannot count and does not ask.
//
//  With little left (config.h kTankWarnG) the next shot waits, and the screens ask
//  the user to look in the tank (shot.h tankAsk). Skorch's answers, V2.4.6: not empty
//  yet, and remind me at the next shot, in 3 or in 5; it's empty; I have refilled it.
//  "It's empty" (as low as they want it to go) stops the shot and teaches the count: the
//  tank size has really gone since the last refill. It used to ask whether a third, a
//  half or two thirds was left, but nobody can see that: a wrong answer taught it wrong.
//
//  Kept in /tank.json on the card, so it survives switching off. Written when the
//  brew switch goes off, and on each answer. A card without the file starts full.
// ============================================================================
#pragma once

#include <stdint.h>

namespace tank {

void begin();                  // reads /tank.json. Call once the card is up
void update(uint32_t nowMs);   // every pass of the main loop, after everything that can run the pump

bool  watched();               // there is a tank size, and the machine runs the pump
float sizeG();                 // 1 ml of water = 1 g
float leftG();                 // the estimate, from 0 to the tank size
bool  low();                   // little left, by the count
bool  mustAsk();               // ...and a shot asks first: the user has not put the question off
int   remindIn();              // this many shots go ahead before it asks again; 0 = the next one asks
float rate();                  // real water / water counted: 1.1 until it is taught, and after a new pump test

// The user's answers. False if the card could not be written (the answer still counts until a restart).
void putOff(int shots);        // not empty yet: the shot that is waiting goes ahead, and the one this many after it asks again (1 = the next)
bool refilled();               // just filled to the MAX line
bool tellLeft(float part);     // this part of the tank (0 to 1; 0 = it's empty) is really left, and nothing was added since the last refill

}  // namespace tank
