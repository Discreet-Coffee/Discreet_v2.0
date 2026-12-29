// ============================================================================
//  scale.h  -  which scale to trust, and when to stop the shot for weight
//
//  Joins the Bluetooth scale and the load cell into one thing the shot can use.
//
//  At the start of each shot one scale is chosen: the Bluetooth scale if it is
//  connected, otherwise the load cell if it has answered since start-up (it is
//  fitted), otherwise PREDICTED weight (predict.h: worked out from the pump, once
//  it is set up), otherwise none (no weight stop, no waiting). That choice is kept
//  for the whole shot, except that a scale which fails mid-shot hands over to the
//  predicted weight (below). The weight tile's switch (settings weightOn, 2026-12-11)
//  turns weighing off altogether: no zeroing, no weight stop.
//
//  Rules (Skorch, 2026-12-03), the same for both scales:
//    - HOLD     the pump stays off while the scale is zeroed, then must read zero
//               (within 1 g) for 0.5 s and still 0.5 s later. Two tries. If it
//               fails, or the scale stops answering, error E10: the pump keeps
//               waiting until Continue (with predicted weight once it is set up,
//               otherwise no weight stop) or the brew switch goes off (which
//               clears E10).
//    - No zero checks once the pump runs: a fast shot puts weight on
//      the scale straight away.
//    - LOCKOUT  no weight cut-off for the first seconds of pumping
//    - PLAUSIBLE weight faster than 8 g/s or falling well below its
//               peak (cup lifted) turns the weight stop off for the shot
//               (heads-up H3), or hands over to predicted weight once it is set
//               up, carrying on from the highest weight the scale was sure of.
//               The same for a scale that stops answering (H1, H4). The shot
//               carries on.
//    - SEVERAL  the cut-off needs several readings in a row at or over target
//    - MOVED    the cup being moved (the weight jumping more than coffee could) pauses
//               the PLAUSIBLE check until it has settled for 0.5 s; a pause over
//               1.5 s is judged as usual (Skorch, 2026-12-18)
//    - RESTING  a hand or a spoon on the scale (more weight than coffee could have
//               made) is not coffee, however still it is: the pause lasts until it has
//               gone, 8 s at the most, then H3 (2026-12-25). In both kinds of pause the
//               shot goes by the pace the coffee had: coffeeG()
//
//  All the numbers are in config.h (sections 7 and 8).
// ============================================================================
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
// Starts the pump without the scale: with predicted weight once it is set up
// (predict::ready()), otherwise no weight stop. False if nothing was waiting.
bool continueWithoutScale(uint32_t nowMs);

// The coffee in the cup, as far as the shot is concerned: the scale's weight (or the
// predicted one), or, while something else moves or rests on the scale, what the coffee's
// pace makes of it. The displays show the scale itself, shownG() below.
float coffeeG();

// True when the coffee (from the trusted scale) has reached the point to stop.
bool cutOffReached(uint32_t nowMs, double targetG, double offsetG);

// ---- for the display (not tied to the shot) ----
bool  available();                        // some scale is giving a weight right now
float weightG();                          // Bluetooth scale if connected, else load cell, else 0
float shownG();                           // the same for the displays: the load cell's number does not jump about (shown_weight.h)
float noiseG();                           // how much the load cell's readings jump about by themselves (0 = no load cell)
float predictedWeightG();                 // the predicted weight (this or the last shot), whatever the source
float shotWeightG();                      // the weight the shot is using: predicted, or weightG()
ScaleSource sourceNow();                  // the scale a shot started now would use
bool anyScaleAnswering();                 // a Bluetooth scale or the load cell (whether weighing is on or off)

// Back to "no load cell has answered since start-up" (no scale fitted). For the host tests.
void forgetLoadCell();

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
