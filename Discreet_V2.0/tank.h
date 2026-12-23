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
//  The pump table counts a little too much at high pressure (predict.h takes that off for the weight in the cup).
//  Here it is left in on purpose: better a warning too early than a dry tank. The user's first answer puts the
//  rate right for this machine, for good. Only a new pump test, which changes the table, sets it back to 1.
//
//  The tank size is a setting (tankLitres; 0 = nothing to watch, for a machine
//  plumbed into the mains). In PID only the machine does not run the pump, so it
//  cannot count and does not ask.
//
//  With little left (config.h kTankWarnG) the next shot waits, and the screens ask
//  the user to check the tank (shot.h tankAsk). The same card can teach the count: if
//  no water was added since the last refill, the user says how much is really left.
//  That sets the level at once, and the rate, so from then on the count fits what
//  this machine's pump really moves.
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
bool  low();                   // little enough left to ask before a shot
float rate();                  // real water / water counted: 1 until it is taught, and after a new pump test

// The user's answers. False if the card could not be written (the answer still counts until a restart).
bool refilled();               // just filled to the MAX line
bool tellLeft(float part);     // this part of the tank (0 to 1) is really left, and nothing was added since the last refill

}  // namespace tank
