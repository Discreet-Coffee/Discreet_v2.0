// ============================================================================
//  predict.h  -  predicted weight: the weight in the cup worked out from the
//                pump, for machines with no scale (2026-12-11, reworked 2026-12-20)
//
//  While a shot pumps, this adds up how much water the pump has pushed:
//
//    flow now (g/s) = open flow at this pump power  x  (1 - pressure / stall pressure)
//
//  "Open flow at this pump power" comes from the flow table: the pump at one power
//  for a few seconds with no portafilter, the water weighed (the pump test on
//  calibrate.html). Between two rows the flow is read off a straight line.
//
//  Not all of that water reaches the cup. Skorch's logged shots (2026-12-20) fit
//
//    held back = a fixed amount  +  so much per second spent above 7 bar
//
//  (about 15 g plus 2 g/s: the puck and the space above it, and the pump counting
//  too much at high pressure). So
//
//    predicted weight in the cup = water pumped - held back + trim   (never below 0)
//
//  The trim is the user's tuning (settings predictTrimG): after a predicted shot
//  they say what the cup really weighed, and half the difference goes into it.
//
//  The numbers (the table, the stall pressure, the fixed amount and the loss per
//  second) are a Calibration. Skorch's are built in (config.h section 14); a
//  builder's own, from calibrate.html, are kept in /predict.json on the SD card
//  (flow_lab.h loads and saves it), so a firmware update keeps them.
//
//  Predicted weight is OFF until the user switches it on (settings predictOn,
//  Skorch 2026-12-20): until then it is worked out and logged, but never stops a shot.
// ============================================================================
#pragma once

#include <stdint.h>

namespace predict {

constexpr uint8_t kMaxRows = 16;

struct FlowRow {
  uint8_t power;
  float   gPerS;
};

struct Calibration {
  FlowRow rows[kMaxRows];
  uint8_t rowCount = 0;
  double  stallBar = 15.0;       // the pump moves nothing at this pressure
  float   retainG = 0;           // held back whatever the shot (puck, the space above it)
  double  highBar = 7.0;         // above this pressure...
  float   highLossGPerS = 0;     // ...this much more is held back each second
};

// The built-in numbers (config.h, Skorch's machine).
const Calibration& builtIn();

// The numbers in use. setCalibration checks them first (rising powers, flows 0 to 20 g/s,
// sensible amounts) and returns false, changing nothing, if they are not.
const Calibration& calibration();
bool setCalibration(const Calibration& c);
bool valid(const Calibration& c);
void useBuiltIn();
bool usingBuiltIn();

// The pump has just started (the shot clock starts): count from zero.
void startShot(uint32_t nowMs);

// Every pass while the shot runs. power = what the pump is driven at now
// (pump::appliedPower()), pressureBar = the pressure now.
void update(uint32_t nowMs, uint8_t power, double pressureBar);

// The user's tuning in grams (settings predictTrimG). Set when a shot starts.
void setTrimG(float trimG);

float pumpedG();      // water pushed by the pump since the shot started (1 ml = 1 g)
float highSeconds();  // seconds spent above the high pressure so far this shot
float weightG();      // the predicted weight in the cup
float rawWeightG();   // the same before it is held at 0: below 0 while the puck is still soaking up water

// The model, on its own (for the tests and the calibration page).
float openFlowGPerS(uint8_t power);                  // from the table, no pressure
float flowGPerS(uint8_t power, double pressureBar);  // with the pressure taken into account

// True when the user has switched predicted weight on (settings predictOn): only then
// may a shot stop on the predicted weight.
bool ready();

// For the host tests only: pretend it is switched on (or off).
void overrideReadyForTests(bool ready);

}  // namespace predict
