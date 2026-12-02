#include "control.h"

#include <string.h>

#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "temperature.h"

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

void run(Command command) {
  switch (command) {
    case Command::kSteamOn:    temperature::steam(true); break;
    case Command::kSteamOff:   temperature::steam(false); break;
    case Command::kPumpPause:  pump::pause(); break;
    case Command::kPumpResume: pump::resume(); break;
    case Command::kTare:       scale::tare(); break;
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
    {"pumpPause", Command::kPumpPause},
    {"pumpResume", Command::kPumpResume},
    {"tare", Command::kTare},
};
// the prototype's names for the same things (the old /adjust?var= addresses)
const ParameterName kLegacyParameters[] = {
    {"preinftime", Parameter::kPreinfusionS},
    {"bloomtime", Parameter::kBloomS},
    {"setpoint", Parameter::kBrewTempC},
    {"pressuresetpoint", Parameter::kExtractionPressureBar},
    {"prepressure", Parameter::kPreinfusionPressureBar},
    {"targetweight", Parameter::kTargetWeightG},
    {"weightoffset", Parameter::kWeightOffsetG},
};
const CommandName kLegacyCommands[] = {
    {"steam", Command::kSteamOn},
    {"stopsteam", Command::kSteamOff},
    {"Pause", Command::kPumpPause},
    {"Resume", Command::kPumpResume},
    {"tare", Command::kTare},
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

bool parseLegacyAdjust(const char* name, Parameter* parameterOut, Command* commandOut, bool* isCommand) {
  if (name == nullptr) return false;
  for (const ParameterName& p : kLegacyParameters) {
    if (strcmp(name, p.name) == 0) { *parameterOut = p.parameter; *isCommand = false; return true; }
  }
  for (const CommandName& c : kLegacyCommands) {
    if (strcmp(name, c.name) == 0) { *commandOut = c.command; *isCommand = true; return true; }
  }
  return false;
}

}  // namespace control
