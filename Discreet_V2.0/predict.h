// Predicted weight: the weight in the cup worked out from the pump, for machines with no scale.
//
//   flow (g/s)     = open flow at (pump power - 4 x bar)  x  (1 - bar / stall pressure)
//   weight in cup  = water pumped - a fixed amount that never reaches the cup (about 41 g here) + trim, never below 0
//
// Open flow comes from the pump test's table. The fixed amount is what each machine learns from its own cups (flow_lab.h).
// The built-in numbers are in config.h section 14; a builder's own are in /predict.json.
// It never stops a shot until the user switches it on (settings predictOn).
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

// The built-in numbers (config.h).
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
