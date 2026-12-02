#include <Arduino.h>
#include <dimmable_light.h>
#include <PID_v1.h>
#include <max6675.h>
#include "ble_scale.h"
#include "control.h"
#include "pump.h"
#include "scale.h"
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
  int l0 = fakeLoadCellTares(), b0 = fakeBleTares(); control::run(Command::kTare); CHECK(fakeLoadCellTares() == l0 + 1 && fakeBleTares() == b0 + 1, "tare zeroes both scales");
  DimHistory::last() = 99; control::run(Command::kPumpPause); CHECK(DimHistory::last() == 0, "pause: dimmer to zero"); control::run(Command::kPumpResume); CHECK(DimHistory::last() == pump::power(), "resume: back to the stored power");
  Parameter p; Command c; bool isCmd;
  CHECK(control::parseParameter("targetWeightG", &p) && p == Parameter::kTargetWeightG && !control::parseParameter("targetweight", &p), "standard names only for the new interface");
  CHECK(control::parseCommand("steamOn", &c) && c == Command::kSteamOn && !control::parseCommand("steam", &c), "standard command names");
  CHECK(control::parseLegacyAdjust("targetweight", &p, &c, &isCmd) && !isCmd && p == Parameter::kTargetWeightG, "old name: targetweight");
  CHECK(control::parseLegacyAdjust("preinftime", &p, &c, &isCmd) && p == Parameter::kPreinfusionS && control::parseLegacyAdjust("pressuresetpoint", &p, &c, &isCmd) && p == Parameter::kExtractionPressureBar, "old names: preinftime, pressuresetpoint");
  CHECK(control::parseLegacyAdjust("setpoint", &p, &c, &isCmd) && p == Parameter::kBrewTempC && control::parseLegacyAdjust("prepressure", &p, &c, &isCmd) && p == Parameter::kPreinfusionPressureBar && control::parseLegacyAdjust("weightoffset", &p, &c, &isCmd) && p == Parameter::kWeightOffsetG && control::parseLegacyAdjust("bloomtime", &p, &c, &isCmd) && p == Parameter::kBloomS, "old names: setpoint, prepressure, weightoffset, bloomtime");
  CHECK(control::parseLegacyAdjust("steam", &p, &c, &isCmd) && isCmd && c == Command::kSteamOn && control::parseLegacyAdjust("stopsteam", &p, &c, &isCmd) && c == Command::kSteamOff && control::parseLegacyAdjust("Pause", &p, &c, &isCmd) && c == Command::kPumpPause && control::parseLegacyAdjust("Resume", &p, &c, &isCmd) && c == Command::kPumpResume && control::parseLegacyAdjust("tare", &p, &c, &isCmd) && c == Command::kTare, "old command names");
  CHECK(!control::parseLegacyAdjust("nonsense", &p, &c, &isCmd) && !control::parseLegacyAdjust(nullptr, &p, &c, &isCmd), "unknown names are refused");
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All control checks passed\n", failures); return failures ? 1 : 0;
}
