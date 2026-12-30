// Pressure profiles: the steps a shot follows. One JSON file each in /profiles on the SD card. A step aims for a pressure (jump, or ramp in
// a straight line) or turns the pump off, for a set time, and can end early on pressure or weight. The last step is held to the end.
//
//   {"name": "Bloom 10 to 7", "temperatureC": 93, "stopAtWeightG": 30,
//    "atWeight": "rampDown",                     ("dump": also open the release valve)
//    "steps": [
//      {"name": "Pre-infusion", "pressureBar": 3, "seconds": 8, "untilPressureBar": 3},
//      {"name": "Bloom", "pump": "off", "seconds": 5},
//      {"pressureBar": 10, "seconds": 5, "transition": "ramp"},
//      {"pressureBar": 7, "seconds": 5, "transition": "ramp", "untilWeightG": 25}]}
//
// "Classic" is not a file but the machine's own pre-infusion, bloom and extraction settings. The safety checks are the same in every profile.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <strings.h>

#include "config.h"
#include "types.h"

namespace profile {

struct Step {
  char     name[config::kProfileStepNameMaxLen + 1];
  bool     pumpOff;            // the pump is off for this step (a bloom); no pressure target
  float    pressureBar;        // the target, kProfileMinBar..kProfileMaxBar (pumping steps)
  bool     ramp;               // false: jump to the target. true: straight line from the step before
  uint16_t seconds;            // the longest the step runs, 1..kProfileMaxStepS
  float    untilPressureBar;   // 0 = not used. Otherwise the step ends once the pressure reaches it
  float    untilWeightG;       // 0 = not used. Otherwise the step ends once the cup holds this much
};

struct Profile {
  char    name[kProfileNameMaxLen + 1];
  float   temperatureC;        // brew temperature as shown (the sensor offset is added by the firmware)
  float   stopAtWeightG;       // the weight stop; 0 = no weight stop (the shot runs to the switch or E8)
  bool    rampDownAtWeight;    // at the weight: pump off only (true), or pump off and release valve (false)
  uint8_t stepCount;
  Step    steps[config::kProfileMaxSteps];
};

// ---- the text ----
// Reads and checks a profile. Returns nullptr if it is good (and fills out),
// otherwise a short reason in plain English ("step 3: pressure must be 1 to 12 bar").
const char* parse(const char* json, size_t length, Profile& out);

// The profile as JSON text (the same layout parse() reads). 0 if it does not fit.
size_t toJson(const Profile& p, char* out, size_t outSize);

// A profile name is also its file name: letters, digits, spaces, dots, dashes and
// underscores, up to kProfileNameMaxLen characters.
bool isValidName(const char* name);

// Maintenance is built into the firmware, not a file: 30 C, for working on the machine.
// It cannot be saved over or deleted, and a file of that name on the card is ignored. A shot in it
// asks first (shot.h). Upper and lower case are the same, as on the card.
inline bool isMaintenance(const char* name) { return name != nullptr && strcasecmp(name, config::kMaintenanceName) == 0; }

// ---- on the card (main loop only) ----
// Loads the selected profile, or Classic if it can't be used. After settings::load(), with the card mounted.
void begin();

// The profile the next shot follows, or nullptr for Classic.
const Profile* active();
const char*    activeName();   // "" for Classic

// Selects a profile by name ("" = Classic), and saves the choice as a setting.
// Returns nullptr on success, otherwise the reason (no such profile, not valid...).
const char* select(const char* name);

// Reads one profile from the card. nullptr on success, otherwise the reason.
const char* load(const char* name, Profile& out);

// The same, as JSON (what /api/profile sends). *json is nullptr if it is too large. It is this module's own
// buffer: use it before the next call to load, loadJson, select or save.
const char* loadJson(const char* name, const char** json);

// Checks and saves a profile (its file name comes from its "name"). If it is the
// selected profile, the new version is used from the next shot. nameOut (may be
// null, at least kProfileNameMaxLen + 1) receives the name. nullptr = saved.
const char* save(const char* json, size_t length, char* nameOut);

// Deletes a profile. If it was selected, Classic is selected. False if it did not exist.
bool remove(const char* name);

// Calls the function once for every profile on the card, with its name (no ".json"). Not Maintenance.
typedef void (*NameCallback)(const char* name, size_t sizeBytes, void* context);
void forEach(NameCallback callback, void* context);

}  // namespace profile
