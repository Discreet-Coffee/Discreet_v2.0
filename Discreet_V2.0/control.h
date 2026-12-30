// The commands from the touchscreen and the web page (/api/command, /api/adjust). Both use these same functions.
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
  kTare,
  kContinueShot,   // E10: start the pump without the scale (no weight stop)
  kFlushOn,        // flush mode on (see shot.h)
  kFlushOff,
  kWifiUseHome,    // your Wi-Fi is back: yes, close its own network (wifi_mode.h)
  kWifiStayOwn,    // no, stay on its own network
  kWeightOn,       // weighing on: scale, or predicted weight (the weight tile switch). Saved.
  kWeightOff,      // weighing off: no zeroing and no weight stop. Ignored while the brew switch is on
  kValveRelayOn,   // the 3-way valve relay is fitted. Saved. Ignored while the brew switch is on
  kValveRelayOff,  // it is not: never driven, and predicted weight goes off
  kValveRelayHigh, // its jumper is on H. Saved. Ignored while the brew switch is on
  kValveRelayLow,  // its jumper is on L
  kMaintenanceContinue,   // a shot in Maintenance: carry on (shot.h)
  kMaintenanceCancel,
};

void adjust(Parameter parameter, int delta);
void run(Command command);

// Turning text from a web request into the values above (the standard names).
// Return false if the text is not known.
bool parseParameter(const char* name, Parameter* out);
bool parseCommand(const char* name, Command* out);

}  // namespace control
