// The load cell's weight, smoothed for the displays only: nothing here can move the moment a shot stops.
//
//   STILL     the average of the last 2 s, held until it moves by clearly more than the noise
//   CHANGED   something put on or lifted off: the old readings go, the new weight is there in about a third of a second
//   CLIMBING  the end of the straight line through the last 3 s, so the number does not trail behind the cup
//   ZERO      with no shot running, less than a gram that stays is slowly taken as the new zero
//
// Reading the numbers from other tasks is safe: each is a single value.
#pragma once

#include <stdint.h>

namespace shown_weight {

void zero();                                       // the scale was zeroed: 0 from here
void add(float g, uint32_t nowMs, bool pouring);   // every reading as it comes, in grams since the scale was zeroed

float grams();    // the number to show
float noiseG();   // how far one reading is off by itself (about 0.05 g on a good load cell)

}  // namespace shown_weight
