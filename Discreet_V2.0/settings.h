// ============================================================================
//  settings.h  -  the machine's settings: loading, checking, changing, saving
//
//  Owns every adjustable value. The defaults and limits come from
//  settings_table.h, and the file handling comes from storage.h.
//
//  Two copies of the settings are kept, exactly as the prototype behaved:
//    saved()   what is in config.json. This is what the settings pages show.
//    active()  what the machine is using right now. The + and - buttons change
//              this copy only. A save from the web page or screen updates both.
//
//  How a value is checked, wherever it comes from (file, web page or screen):
//    - key missing                  the current value is kept
//    - not a number, outside the
//      limits, or zero where zero
//      is not allowed               the DEFAULT is used (it is not clamped)
//    - Wi-Fi name over 32 characters or password over 63
//                                   rejected, the old text is kept
//
//  Every key can arrive under its standard name (for example "targetWeightG")
//  or under the prototype's name ("targetWeight"). The standard name wins if
//  both are present. The file is always written with the standard names.
//
//  Only the main loop calls these functions.
// ============================================================================
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "settings_table.h"
#include "types.h"

namespace settings {

// ---------------------------------------------------------------------------
//  Start-up
// ---------------------------------------------------------------------------
// Reads the settings from the card and returns where they came from. Tries
// config.json, then config.tmp, then config.bak, and uses the first complete
// one. If the main file was missing or damaged, it is rebuilt from the copy
// that was used. If the card is missing or nothing is readable, the built-in
// defaults are used.
//   kMainFile  all normal
//   kTempFile  a save was interrupted after the new file was complete
//   kBackup    heads-up H5 (settings file damaged, backup used)
//   kDefaults  heads-up H6 (settings reset to defaults). With no card at all the
//              start-up code reports error E5 instead.
LoadSource load();

// ---------------------------------------------------------------------------
//  Reading
// ---------------------------------------------------------------------------
const Settings&     saved();
const Settings&     active();
const LiveSettings& live();

// Increases every time the active settings change, so a module can notice and
// re-apply anything it worked out from them (for example the PID tunings).
uint32_t revision();

// Increases on every successful save from the web page or screen. A save puts
// the heater target back to the saved brew temperature, as the prototype did.
uint32_t saveCount();

// ---------------------------------------------------------------------------
//  Saving
// ---------------------------------------------------------------------------
// A settings page was saved. The text is JSON, with standard or prototype key
// names, and may hold only some of the settings. Valid values are applied to
// both copies, the file is rewritten safely, and the result says what happened:
//   kSaved             everything accepted
//   kSavedWithDefaults one or more values were out of range and were reset
//   kInvalidJson       the text was not JSON, nothing changed
//   kWriteFailed       the card could not be written. The values are in force
//                      until power-off, but are not saved
SaveResult saveFromJson(const char* json, size_t length);

// Load cell calibration: stores the new factor and saves it. False if the value
// is not allowed (zero, not a number, or outside the limits), or if the card
// could not be written (the factor then stays in force until power-off).
bool setLoadCellFactor(float factor);

// Weighing on or off (the switch on the weight tile, 2026-12-11). Saved at once. False if
// the card could not be written (the choice then stays in force until power-off).
bool setWeightOn(bool on);

// Predicted weight tuning: the new trim from the user's answer after a shot. Saved at once.
// False if outside the limits (-20 to 20 g) or the card could not be written.
bool setPredictTrimG(float g);

// LOG SHOTS (learning for predicted weight, flow_lab, 2026-12-21), saved at once. With predicted
// weight on and the first 5 learning shots not done (predictLearned), it stays on. False if the card
// could not be written.
bool setLogShots(bool on);

// The first 5 learning shots are done (flow_lab), saved at once.
bool setPredictLearned(bool done);

// The 3-way valve relay is fitted, or not (V2.4.0, the switch on the Advanced page). Saved at once.
// Off also switches predicted weight off: it needs the valve. False if the card could not be written.
bool setValveRelay(bool fitted);

// Which way that relay's jumper is (V2.4.8): true = H, a high signal switches it on. Saved at once.
bool setValveRelayHigh(bool high);

// The saved settings as JSON text. legacyKeys = true uses the prototype's key
// names (and leaves out settings the prototype did not have). Returns the
// length written, or 0 if the buffer is too small.
size_t toJson(char* out, size_t outSize, bool legacyKeys);

// ---------------------------------------------------------------------------
//  The + and - buttons (change the active copy only, never saved)
// ---------------------------------------------------------------------------
// Only kTargetWeightG and kWeightOffsetG can be changed this way. The result is
// kept inside the ADJUST limits in settings_table.h. False if the setting is
// not adjustable.
bool adjust(Id id, int delta);

// Pre-infusion time, bloom time and the two pressures. Kept inside their limits.
bool adjustLive(LiveId id, int delta);

}  // namespace settings
