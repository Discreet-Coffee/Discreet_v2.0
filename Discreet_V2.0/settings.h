// The machine's settings: loading, checking, changing, saving. Defaults and limits: settings_table.h. Main loop only.
//
//   saved()   what is in config.json
//   active()  what is in use now. The + and - buttons change this copy only
//
// A missing key keeps its value. A value outside the limits becomes the DEFAULT (it is not clamped). Text that is too long is refused.
// The names of version 1 are read too; the file is always written with the new ones.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "settings_table.h"
#include "types.h"

namespace settings {

// ---- Start-up ----
// Tries config.json, then .tmp, then .bak, and rebuilds the main file from the copy it used. Nothing readable: the defaults.
//   kTempFile  a save was interrupted after the new file was complete
//   kBackup    heads-up H5
//   kDefaults  heads-up H6 (E5 with no card at all)
LoadSource load();

//  Reading
const Settings&     saved();
const Settings&     active();
const LiveSettings& live();

// Increases every time the active settings change, so a module can notice and
// re-apply anything it worked out from them (for example the PID tunings).
uint32_t revision();

// Increases on every successful save from the web page or screen. A save puts
// the heater target back to the saved brew temperature, as the prototype did.
uint32_t saveCount();

// ---- Saving: any or all of the settings, as JSON ----
//   kSavedWithDefaults  a value was out of range and was reset
//   kInvalidJson        nothing changed
//   kWriteFailed        in force until power-off, but not saved
SaveResult saveFromJson(const char* json, size_t length);

// Load cell calibration: stores the new factor and saves it. False if the value
// is not allowed (zero, not a number, or outside the limits), or if the card
// could not be written (the factor then stays in force until power-off).
bool setLoadCellFactor(float factor);

// Weighing on or off (the switch on the weight tile). Saved at once. False if
// the card could not be written (the choice then stays in force until power-off).
bool setWeighWith(ScaleSource what);

// Predicted weight tuning: the new trim from the user's answer after a shot. Saved at once.
// False if outside the limits (-20 to 20 g) or the card could not be written.
bool setPredictTrimG(float g);

// LOG SHOTS (learning for predicted weight, flow_lab), saved at once. With predicted
// weight on and the first 5 learning shots not done (predictLearned), it stays on. False if the card
// could not be written.
bool setLogShots(bool on);

// The first 5 learning shots are done (flow_lab), saved at once.
bool setPredictLearned(bool done);

// The 3-way valve relay is fitted, or not (the switch on the Advanced page). Saved at once.
// Off also switches predicted weight off: it needs the valve. False if the card could not be written.
bool setValveRelay(bool fitted);

// Which way that relay's jumper is: true = H, a high signal switches it on. Saved at once.
bool setValveRelayHigh(bool high);

// The saved settings as JSON text. legacyKeys = true uses the prototype's key
// names (and leaves out settings the prototype did not have). Returns the
// length written, or 0 if the buffer is too small.
size_t toJson(char* out, size_t outSize, bool legacyKeys);

// ---- The + and - buttons: kTargetWeightG and kWeightOffsetG, in use but never saved ----
bool adjust(Id id, int delta);

// Pre-infusion time, bloom time and the two pressures. Kept inside their limits.
bool adjustLive(LiveId id, int delta);

}  // namespace settings
