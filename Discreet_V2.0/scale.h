// Which scale to trust, and when to stop the shot for weight.
//
// The user chooses what weighs the shots: the Bluetooth scale, the load cell, predicted weight or nothing (settings weighWith). Until then a load
// cell that answers chooses itself. A scale that fails during a shot: no weight stop for the rest of it.
//
//   HOLD       the pump waits while the scale is zeroed and must stay at zero. Two tries, then E10: Continue, or the brew switch off
//   LOCKOUT    no weight stop in the first seconds
//   PLAUSIBLE  climbing faster than coffee can, or falling (cup lifted): the scale is not used any more (H3)
//   MOVED      the cup being moved, or a hand on the scale: PLAUSIBLE waits, and the shot goes by the pace the coffee had (coffeeG)
//   SEVERAL    the stop needs several readings in a row at or over the target
//
// All the numbers are in config.h (sections 7 and 8).
#pragma once

#include <stdint.h>

#include "types.h"

namespace scale {

void begin();                             // starts both scales. Call after settings::load()
void update(uint32_t nowMs);              // every pass of the main loop

// ---- one shot ----
void startShot(uint32_t nowMs);           // choose the scale, begin its checks
void endShot();
ScaleSource source();                     // the scale chosen for the current (or last) shot
ScaleTrust  trust();

// True while the pump must stay off (the hold). When it turns false the
// pump starts. That moment is also when the shot clock starts.
bool holding();

// What the last shot's zero check did, in words (for /api/status, to help find faults).
const char* checkNote();

// Error E10 is showing and the pump is waiting for this (or the brew switch off).
bool waitingForContinue();
// Starts the pump without the scale: no weight stop. False if nothing was waiting.
bool continueWithoutScale(uint32_t nowMs);

// The coffee in the cup, as far as the shot is concerned: the scale's weight (or the
// predicted one), or, while something else moves or rests on the scale, what the coffee's
// pace makes of it. The displays show the scale itself, shownG() below.
float coffeeG();

// True when the coffee (from the trusted scale) has reached the point to stop.
bool cutOffReached(uint32_t nowMs, double targetG, double offsetG);

// ---- for the display (not tied to the shot) ----
bool  available();                        // some scale is giving a weight right now
float weightG();                          // the Bluetooth scale if that is chosen, else the load cell; 0 = none
float shownG();                           // the same for the displays: the load cell's number does not jump about (shown_weight.h)
float noiseG();                           // how much the load cell's readings jump about by themselves (0 = no load cell)
float predictedWeightG();                 // the predicted weight (this or the last shot), whatever the source
float shotWeightG();                      // the weight the shot is using: predicted, or weightG()
ScaleSource sourceNow();                  // what a shot started now would use


// ---- buttons ----
void tare();                              // zero both scales

// Load cell calibration. Put a known weight on the empty, tared scale and start.
// It averages the readings, works out the new factor and saves it. Returns false
// (and says why in calibrationMessage()) if it cannot start. Poll the state.
enum class CalibrationState : uint8_t { kIdle, kRunning, kDone, kFailed };
bool             startCalibration(double knownWeightG);
CalibrationState calibrationState();
const char*      calibrationMessage();
float            calibrationFactor();     // the new factor after kDone

}  // namespace scale
