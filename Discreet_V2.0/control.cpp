#include "control.h"

#include <Arduino.h>
#include <string.h>

#include "pump.h"
#include "scale.h"
#include "shot.h"
#include "settings.h"
#include "temperature.h"
#include "wifi_mode.h"

namespace control {

void adjust(Parameter parameter, int delta) {
  switch (parameter) {
    case Parameter::kPreinfusionS:
      settings::adjustLive(settings::LiveId::kPreinfusionS, delta);
      // as in the prototype: the stored pump power follows the pre-infusion pressure
      pump::presetPowerFor(settings::live().preinfusionPressureBar);
      break;
    case Parameter::kBloomS:
      settings::adjustLive(settings::LiveId::kBloomS, delta);
      break;
    case Parameter::kBrewTempC:
      temperature::adjustBrewTarget(delta);
      break;
    case Parameter::kExtractionPressureBar:
      settings::adjustLive(settings::LiveId::kExtractionPressureBar, delta);
      pump::presetPowerFor(settings::live().extractionPressureBar);
      break;
    case Parameter::kPreinfusionPressureBar:
      settings::adjustLive(settings::LiveId::kPreinfusionPressureBar, delta);
      break;
    case Parameter::kTargetWeightG:
      settings::adjust(settings::Id::kTargetWeightG, delta);
      break;
    case Parameter::kWeightOffsetG:
      settings::adjust(settings::Id::kWeightOffsetG, delta);
      break;
  }
}

static void weighWith(ScaleSource what) {
  if (!shot::brewSwitchOn()) settings::setWeighWith(what);   // a shot keeps what it started with
}

void run(Command command) {
  switch (command) {
    case Command::kSteamOn:                           // steaming and flushing are never on together: the last one tapped counts
      shot::setFlushMode(false);
      temperature::steam(true);
      break;
    case Command::kSteamOff:   temperature::steam(false); break;
    case Command::kTare:
      if (!shot::brewSwitchOn()) scale::tare();   // mid-shot it looks like a knocked cup and turns the weight stop off
      break;
    case Command::kContinueShot: scale::continueWithoutScale(millis()); break;
    case Command::kFlushOn:
      temperature::steam(false);
      shot::setFlushMode(true);
      break;
    case Command::kFlushOff:   shot::setFlushMode(false); break;
    case Command::kWifiUseHome: wifi_mode::useHome(); break;
    case Command::kWifiStayOwn: wifi_mode::stayOwn(); break;
    case Command::kWeighOff:       weighWith(ScaleSource::kNone); break;
    case Command::kWeighBluetooth: weighWith(ScaleSource::kBluetooth); break;
    case Command::kWeighLoadCell:  weighWith(ScaleSource::kLoadCell); break;
    case Command::kWeighPredict:   weighWith(ScaleSource::kPredict); break;
    case Command::kValveRelayOn:
    case Command::kValveRelayOff:
      if (!shot::brewSwitchOn()) settings::setValveRelay(command == Command::kValveRelayOn);
      break;
    case Command::kValveRelayHigh:
    case Command::kValveRelayLow:
      if (!shot::brewSwitchOn()) settings::setValveRelayHigh(command == Command::kValveRelayHigh);
      break;
    case Command::kMaintenanceContinue: shot::continueInMaintenance(); break;
    case Command::kMaintenanceCancel:   shot::cancelInMaintenance(); break;
  }
}

namespace {
struct ParameterName { const char* name; Parameter parameter; };
struct CommandName   { const char* name; Command command; };

const ParameterName kParameters[] = {
    {"preinfusionS", Parameter::kPreinfusionS},
    {"bloomS", Parameter::kBloomS},
    {"brewTempC", Parameter::kBrewTempC},
    {"extractionPressureBar", Parameter::kExtractionPressureBar},
    {"preinfusionPressureBar", Parameter::kPreinfusionPressureBar},
    {"targetWeightG", Parameter::kTargetWeightG},
    {"weightOffsetG", Parameter::kWeightOffsetG},
};
const CommandName kCommands[] = {
    {"steamOn", Command::kSteamOn},
    {"steamOff", Command::kSteamOff},
    {"tare", Command::kTare},
    {"continueShot", Command::kContinueShot},
    {"flushOn", Command::kFlushOn},
    {"flushOff", Command::kFlushOff},
    {"wifiUseHome", Command::kWifiUseHome},
    {"wifiStayOwn", Command::kWifiStayOwn},
    {"weighOff", Command::kWeighOff},
    {"weighBluetooth", Command::kWeighBluetooth},
    {"weighLoadCell", Command::kWeighLoadCell},
    {"weighPredict", Command::kWeighPredict},
    {"valveRelayOn", Command::kValveRelayOn},
    {"valveRelayOff", Command::kValveRelayOff},
    {"valveRelayHigh", Command::kValveRelayHigh},
    {"valveRelayLow", Command::kValveRelayLow},
    {"maintenanceContinue", Command::kMaintenanceContinue},
    {"maintenanceCancel", Command::kMaintenanceCancel},
};
}  // namespace

bool parseParameter(const char* name, Parameter* out) {
  if (name == nullptr) return false;
  for (const ParameterName& p : kParameters) {
    if (strcmp(name, p.name) == 0) { *out = p.parameter; return true; }
  }
  return false;
}

bool parseCommand(const char* name, Command* out) {
  if (name == nullptr) return false;
  for (const CommandName& c : kCommands) {
    if (strcmp(name, c.name) == 0) { *out = c.command; return true; }
  }
  return false;
}

}  // namespace control
