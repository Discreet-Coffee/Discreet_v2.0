#include <Arduino.h>
#include <dimmable_light.h>
#include <PID_v1.h>
#include <max6675.h>
#include "ble_scale.h"
#include "control.h"
#include "pins.h"
#include "pump.h"
#include "scale.h"
#include "shot.h"
#include "settings.h"
#include "temperature.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
int fakeLoadCellTares(); int fakeBleTares();
int main() {
  settings::load(); temperature::begin(); pump::begin();
  using control::Parameter; using control::Command;
  control::adjust(Parameter::kPreinfusionS, 2); CHECK(settings::live().preinfusionS == 10 && pump::power() == 140 + 0 * 0 + 0, "pre-infusion +2 = 10 s, and the stored pump power follows the pre-infusion pressure (3 bar = 140)");
  control::adjust(Parameter::kExtractionPressureBar, 1); CHECK(settings::live().extractionPressureBar == 10 && pump::power() == 170, "pressure +1 = 10 bar, stored pump power 170");
  control::adjust(Parameter::kPreinfusionPressureBar, 5); CHECK(settings::live().preinfusionPressureBar == 8 && pump::power() == 170, "pre-infusion pressure +5 = 8 bar (no change to the stored pump power)");
  control::adjust(Parameter::kBloomS, 3); CHECK(settings::live().bloomS == 3, "bloom +3");
  control::adjust(Parameter::kTargetWeightG, -6); CHECK(settings::active().targetWeightG == 30, "target weight -6 = 30");
  control::adjust(Parameter::kWeightOffsetG, 4); CHECK(settings::active().weightOffsetG == 5, "weight offset +4 = 5");
  control::adjust(Parameter::kBrewTempC, 2); CHECK(temperature::targetDisplayC() == 92, "brew temp +2 = 92");
  control::run(Command::kSteamOn); CHECK(temperature::steamMode(), "steam on"); control::run(Command::kSteamOff); CHECK(!temperature::steamMode(), "steam off");
  int l0 = fakeLoadCellTares(), b0 = fakeBleTares(); control::run(Command::kTare); CHECK(fakeLoadCellTares() == l0 + 1 && fakeBleTares() == b0, "tare zeroes the load cell"); control::run(Command::kWeighBluetooth); control::run(Command::kTare); CHECK(settings::active().weighWith == ScaleSource::kBluetooth && fakeLoadCellTares() == l0 + 1 && fakeBleTares() == b0 + 1, "or the Bluetooth scale, if that is chosen");
  control::run(Command::kWeighPredict); CHECK(settings::active().weighWith == ScaleSource::kPredict, "predicted"); control::run(Command::kWeighOff); CHECK(settings::active().weighWith == ScaleSource::kNone, "nothing"); control::run(Command::kWeighLoadCell); CHECK(settings::active().weighWith == ScaleSource::kLoadCell, "and back to the load cell");
  { auto pass = [](int level, int ms) { for (int i = 0; i < ms; i++) { fakeNow() += 1; pinInputs()[pins::kDimmerSync] = level; shot::update(fakeNow()); } };   // the brew switch (LOW = on)
    pass(1, 200); pass(0, 5); CHECK(shot::brewSwitchOn(), "a shot"); const int l1 = fakeLoadCellTares(), b1 = fakeBleTares(); control::run(Command::kTare);
    CHECK(fakeLoadCellTares() == l1 && fakeBleTares() == b1, "TARE during a shot does nothing: it would look like a knocked cup (Skorch, 2026-12-23)"); control::run(Command::kWeighOff); CHECK(settings::active().weighWith == ScaleSource::kLoadCell, "nor does choosing something else: a shot keeps what it started with"); pass(1, 200); control::run(Command::kTare); CHECK(fakeLoadCellTares() == l1 + 1, "and works again after it"); }
  Parameter p; Command c;
  CHECK(control::parseCommand("valveRelayHigh", &c) && c == Command::kValveRelayHigh && control::parseCommand("valveRelayLow", &c) && c == Command::kValveRelayLow, "the relay's jumper, H or L (V2.4.8)");
  CHECK(!control::parseCommand("pumpPause", &c) && !control::parseCommand("pumpResume", &c), "pumpPause and pumpResume are gone (removed 2026-12-03)");
  CHECK(control::parseParameter("targetWeightG", &p) && p == Parameter::kTargetWeightG && !control::parseParameter("targetweight", &p), "standard names only (the version 1 names were removed with the old addresses)");
  CHECK(control::parseCommand("steamOn", &c) && c == Command::kSteamOn && !control::parseCommand("steam", &c), "standard command names");
  CHECK(control::parseCommand("continueShot", &c) && c == Command::kContinueShot && control::parseCommand("flushOn", &c) && c == Command::kFlushOn && control::parseCommand("flushOff", &c) && c == Command::kFlushOff, "continueShot, flushOn and flushOff");
  control::run(Command::kFlushOn); CHECK(shot::flushMode(), "flushOn turns flush mode on"); control::run(Command::kFlushOff); CHECK(!shot::flushMode(), "flushOff turns it off");
  control::run(Command::kSteamOn); control::run(Command::kFlushOn); CHECK(shot::flushMode() && !temperature::steamMode(), "FLUSH while steaming: back to brew, and flush mode"); control::run(Command::kSteamOn); CHECK(!shot::flushMode() && temperature::steamMode(), "STEAM in flush mode: the other way round"); control::run(Command::kSteamOff);
  control::run(Command::kContinueShot); CHECK(!scale::waitingForContinue(), "continueShot with nothing waiting does nothing");
  CHECK(!control::parseParameter("nonsense", &p) && !control::parseParameter(nullptr, &p) && !control::parseCommand(nullptr, &c), "unknown names are refused");
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All control checks passed\n", failures); return failures ? 1 : 0;
}
