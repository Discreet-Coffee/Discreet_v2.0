// ============================================================================
//  shown_weight.h  -  the load cell's weight, smoothed for the displays (V2.4.8)
//
//  Does what a kitchen scale does, so the number on the screens does not jump about:
//    STILL     the average of the last 2 seconds, held until it has moved by more than the readings jump about by
//              themselves
//    CHANGED   something is put on or lifted off: the old readings are thrown away, so the new weight is there in
//              about a third of a second
//    POURING   (a shot is running, and the weight is climbing) the end of the straight line through the last 3
//              seconds: the number climbs evenly, and does not trail behind the cup
//    ZERO      with no shot running, less than a gram that stays there is slowly taken as the new zero
//
//  How much the readings jump about is measured all the time (noiseG), and allowed for: a quiet load cell shows
//  every 0.1 g, a noisy one is held still for longer.
//
//  Only the displays use this. The weight stop has its own smoothing (load_cell.cpp) and its own rules (scale.cpp),
//  so nothing here can move the moment a shot stops.
//
//  The load cell's task calls add() and zero(). Reading the numbers from other tasks is safe: each is a single value.
// ============================================================================
#pragma once

#include <stdint.h>

namespace shown_weight {

void zero();                                       // the scale was zeroed: 0 from here
void add(float g, uint32_t nowMs, bool pouring);   // every reading as it comes, in grams since the scale was zeroed

float grams();    // the number to show
float noiseG();   // how much one reading differs from the next by itself (about 0.05 g on a good load cell)

}  // namespace shown_weight
