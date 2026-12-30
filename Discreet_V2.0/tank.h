// How much water is left in the tank. No sensor: the water the pump moves is counted (as in predict.h) from the last TANK REFILLED.
//
//   left = tank size - (rate x water counted + offset)
//
// Until the user has once said "it's empty" the count is taken 10% higher: better a warning too early than a dry tank. That answer sets the
// rate for this machine. Little left: the next shot waits and the screens ask (shot.h tankAsk).
// Tank size 0, or PID only: nothing is counted. Kept in /tank.json.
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
