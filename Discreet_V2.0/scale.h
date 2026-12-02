// ============================================================================
//  scale.h  -  which scale to trust, and when to stop the shot for weight
//
//  Joins the Bluetooth scale and the load cell into one thing the shot can use.
//
//  At the start of each shot one scale is chosen: the Bluetooth scale if it is
//  connected, otherwise the load cell if it is sending readings, otherwise none.
//  That choice is kept for the whole shot.
//
//  Bluetooth scale (as in the prototype)
//    - zero check: from 0.5 s to 1.5 s into the shot the weight must stay near zero
//    - the weight cut-off may act after 1.5 s
//
//  Load cell (new)
//    - HOLD     the pump stays off while the scale is zeroed and confirmed stable
//               at zero (heads-up H2 and a start without the scale if it cannot be)
//    - ZERO     for the first few seconds after the pump starts the weight must
//      WINDOW   stay near zero
//    - LOCKOUT  no weight cut-off for the first seconds of pumping
//    - PLAUSIBLE a weight that climbs faster than is possible, or falls well
//               below its peak, is not believed (heads-up H3)
//    - SEVERAL  the cut-off needs several readings in a row at or over target
//    Once a scale fails a check it is ignored for the rest of the shot.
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

// True while the pump must stay off (load cell hold). When it turns false the
// pump starts. That moment is also when the shot clock starts.
bool holding();

// True when the weight (from the trusted scale) has reached the point to stop.
bool cutOffReached(uint32_t nowMs, double targetG, double offsetG);

// ---- for the display (not tied to the shot) ----
bool  available();                        // some scale is giving a weight right now
float weightG();                          // Bluetooth scale if connected, else load cell, else 0
ScaleSource sourceNow();                  // the scale a shot started now would use (the same rule as weightG)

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
