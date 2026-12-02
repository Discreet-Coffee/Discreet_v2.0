// ============================================================================
//  control.h  -  the commands from the screen and web pages
//
//  Every + and - button, and every Brew, Steam, Pause, Resume and Tare button,
//  ends up here. Both web interfaces (the new one and the old /adjust links) call
//  these same functions, so a button does exactly the same thing whichever way it
//  was pressed.
// ============================================================================
#pragma once

#include <stdint.h>

namespace control {

// Values a + or - button can move.
enum class Parameter : uint8_t {
  kPreinfusionS,
  kBloomS,
  kBrewTempC,
  kExtractionPressureBar,
  kPreinfusionPressureBar,
  kTargetWeightG,
  kWeightOffsetG,
};

// Things a button can do.
enum class Command : uint8_t {
  kSteamOn,
  kSteamOff,
  kPumpPause,
  kPumpResume,
  kTare,
};

void adjust(Parameter parameter, int delta);
void run(Command command);

// Turning text from a web request into the values above. Return false if the
// text is not known. The new interface uses standard names, the old addresses
// used the prototype's.
bool parseParameter(const char* name, Parameter* out);
bool parseCommand(const char* name, Command* out);
bool parseLegacyAdjust(const char* name, Parameter* parameterOut, Command* commandOut, bool* isCommand);

}  // namespace control
