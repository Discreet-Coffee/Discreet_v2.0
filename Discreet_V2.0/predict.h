// ============================================================================
//  predict.h  -  predicted weight (PBW): the weight in the cup worked out from
//                the pump, for machines with no scale (NEW, 2026-12-11)
//
//  While a shot pumps, this adds up how much water the pump has pushed:
//
//    flow now (g/s) = open flow at this pump power  x  (1 - pressure / stall pressure)
//
//  "Open flow at this pump power" comes from the table in config.h (section 14),
//  measured with the flow test (flow_lab.h): the pump at one power for a few
//  seconds with no portafilter, the water weighed. Between two rows the flow is
//  read off a straight line. The pressure part is how a vibration pump behaves:
//  the harder it pushes, the less it moves, and at the stall pressure it moves
//  nothing.
//
//  The puck and the space above it soak up water before any reaches the cup, so
//
//    predicted weight in the cup = water pumped  -  water kept back  +  trim  (never below 0)
//
//  The trim is the user's tuning (settings predictTrimG): after a predicted shot
//  they can say what the cup really weighed, and half the difference is added
//  to it (web_api /api/predict, 2026-12-11).
//
//  Only the pump power actually applied counts, so the overpressure cut, a bloom
//  and the pump stopping at the weight all count as no flow.
//
//  The numbers are placeholders until Skorch's measurements are in (config.h,
//  kPredictReady). Until then the prediction is worked out and reported, but
//  never used to stop a shot.
// ============================================================================
#pragma once

#include <stdint.h>

namespace predict {

// The pump has just started (the shot clock starts): count from zero.
void startShot(uint32_t nowMs);

// Every pass while the shot runs. power = what the pump is driven at now
// (pump::appliedPower()), pressureBar = the pressure now.
void update(uint32_t nowMs, uint8_t power, double pressureBar);

// The user's tuning in grams (settings predictTrimG). Set when a shot starts.
void setTrimG(float trimG);

float pumpedG();      // water pushed by the pump since the shot started (1 ml = 1 g)
float weightG();      // the predicted weight in the cup

// The model, on its own (for the tests and the flow test page).
float openFlowGPerS(uint8_t power);                  // from the table, no pressure
float flowGPerS(uint8_t power, double pressureBar);  // with the pressure taken into account

// True once the table holds real measurements (config.h kPredictReady): only then
// may a shot stop on the predicted weight.
bool ready();

// For the host tests only: pretend the measurements are in (or not).
void overrideReadyForTests(bool ready);

}  // namespace predict
