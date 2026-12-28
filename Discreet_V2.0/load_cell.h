// ============================================================================
//  load_cell.h  -  the load cell and its HX711 amplifier
//
//  A background task reads the HX711 about ten times a second, smooths the
//  reading, and keeps a "tare" (the weight that counts as zero). The rest of the
//  firmware only reads the finished numbers.
//
//  Reading the numbers from other tasks is safe: each is a single value.
// ============================================================================
#pragma once

#include <stdint.h>

namespace load_cell {

// Starts the HX711 and its task. Call after settings::load().
void begin();

float    weightG();       // smoothed weight in grams, zero at the last tare: what the weight stop uses
float    shownG();        // the same weight for the displays: steady, and quicker when it really changes (shown_weight.h)
float    noiseG();        // how much one reading differs from the next by itself: about 0.05 g on a good load cell
bool     valid();         // true while readings keep arriving
uint32_t sampleCount();   // goes up by one for every new reading

// Makes the next reading the new zero. Takes effect within about 0.1 seconds.
void requestTare();

// A shot is pouring (the pump has been started), for shownG() only.
void setPouring(bool on);

// One pass of the task's loop. Called by the task. Public so tests can drive it.
void step(uint32_t nowMs);

int32_t stackSpareBytes();  // least spare stack the task has had, bytes (-1 = not running)

}  // namespace load_cell
