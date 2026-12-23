// ============================================================================
//  predict.h  -  predicted weight: the weight in the cup worked out from the
//                pump, for machines with no scale (2026-12-11, reworked 2026-12-20)
//
//  While a shot pumps, this adds up how much water the pump has pushed:
//
//    flow now (g/s) = open flow at (pump power - 4 x pressure)  x  (1 - pressure / stall pressure)
//
//  "Open flow at this pump power" comes from the flow table: the pump at one power
//  for a few seconds with no portafilter, the water weighed (the pump test on
//  calibrate.html). Between two rows the flow is read off a straight line.
//
//  The pump works against the pressure, so each bar takes some of its power away: at 9 bar a little more power
//  moves a lot more water, and below about 140 of 255 it moves none. (Until 2026-12-23 the pressure only took a
//  share, and a fixed loss for each second above 7 bar made up for it: right at the end of a 36 g shot, wrong
//  before and after it. config.h section 14 has the numbers and how they were found.)
//
//  Not all of that water reaches the cup: the coffee soaks some up, and the space above it holds some. That is
//  much the same amount in every shot, about 41 g on Skorch's machine. So
//
//    predicted weight in the cup = water pumped - that fixed amount + trim   (never below 0)
//
//  The fixed amount is the one number each machine learns, from its own cup weights (flow_lab.h). The trim
//  (settings predictTrimG) is kept at 0 since V2.3.12.
//
//  The numbers (the table, the power each bar takes, the stall pressure and the fixed amount)
//  are a Calibration. Skorch's are built in (config.h section 14); a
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
  double  stallBar = 0;          // the pump moves nothing at this pressure
  double  powerPerBar = 0;       // the pump power that each bar takes away
  float   retainG = 0;           // never reaches the cup (the coffee, the space above it)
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
float weightG();      // the predicted weight in the cup
float rawWeightG();   // the same before it is held at 0: below 0 while the puck is still soaking up water

// The model, on its own (for the tests and the calibration page).
float openFlowGPerS(double power);                   // from the table, no pressure
float flowGPerS(uint8_t power, double pressureBar);  // with the pressure taken into account

// True when the user has switched predicted weight on (settings predictOn): only then
// may a shot stop on the predicted weight.
bool ready();

// For the host tests only: pretend it is switched on (or off).
void overrideReadyForTests(bool ready);

}  // namespace predict
