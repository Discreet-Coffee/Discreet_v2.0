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
  kContinueShot,   // E10: start the pump without the scale (no weight stop)
  kFlushOn,        // flush mode on (see shot.h)
  kFlushOff,
};

void adjust(Parameter parameter, int delta);
void run(Command command);

// Turning text from a web request into the values above (the standard names).
// Return false if the text is not known.
bool parseParameter(const char* name, Parameter* out);
bool parseCommand(const char* name, Command* out);

}  // namespace control
