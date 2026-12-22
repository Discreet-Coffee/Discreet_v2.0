// ============================================================================
//  profile.cpp  -  see profile.h
// ============================================================================
#include "profile.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "settings.h"
#include "storage.h"

namespace profile {

namespace {

Profile s_profile;              // the selected profile (valid while s_hasActive)
bool    s_hasActive = false;
Profile s_scratch;              // for loading and checking, kept off the stack
char    s_text[config::kProfileJsonBytes];

// "/profiles/<name><ending>"
void pathFor(const char* name, const char* ending, char* out, size_t outSize) {
  snprintf(out, outSize, "%s/%s%s", config::kProfilesFolder, name, ending);
}

bool isNumber(JsonVariantConst v) { return v.is<float>() && isfinite(v.as<float>()); }

// Reads an optional number. False (with the reason) if it is there but not a number in range.
bool optionalNumber(JsonVariantConst v, float lo, float hi, float* out, char* why, size_t whySize,
                    const char* what) {
  if (v.isNull()) return true;
  if (!isNumber(v) || v.as<float>() < lo || v.as<float>() > hi) {
    snprintf(why, whySize, "%s must be %g to %g", what, lo, hi);
    return false;
  }
  *out = v.as<float>();
  return true;
}

char s_why[96];                 // the reason parse() returns

const char* fail(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
const char* fail(const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  vsnprintf(s_why, sizeof(s_why), fmt, args);
  va_end(args);
  return s_why;
}

const char* parseStep(JsonObjectConst o, int number, Step& s) {
  memset(&s, 0, sizeof(s));
  char why[64];

  const char* name = o["name"] | "";
  if (strlen(name) > config::kProfileStepNameMaxLen)
    return fail("step %d: the name is longer than %d characters", number, config::kProfileStepNameMaxLen);
  strncpy(s.name, name, config::kProfileStepNameMaxLen);

  const char* pump = o["pump"] | "on";
  if (strcmp(pump, "off") == 0) {
    s.pumpOff = true;
  } else if (strcmp(pump, "on") != 0) {
    return fail("step %d: pump must be \"on\" or \"off\"", number);
  } else {
    if (!isNumber(o["pressureBar"])) return fail("step %d: pressureBar is missing", number);
    s.pressureBar = o["pressureBar"].as<float>();
    if (s.pressureBar < config::kProfileMinBar || s.pressureBar > config::kProfileMaxBar)
      return fail("step %d: pressure must be %g to %g bar", number, config::kProfileMinBar, config::kProfileMaxBar);
  }

  const char* transition = o["transition"] | "jump";
  if (strcmp(transition, "ramp") == 0) s.ramp = true;
  else if (strcmp(transition, "jump") != 0) return fail("step %d: transition must be \"jump\" or \"ramp\"", number);
  if (s.pumpOff) s.ramp = false;

  if (!o["seconds"].is<int>()) return fail("step %d: seconds is missing (a whole number)", number);
  const int seconds = o["seconds"].as<int>();
  if (seconds < 1 || seconds > config::kProfileMaxStepS)
    return fail("step %d: seconds must be 1 to %d", number, config::kProfileMaxStepS);
  s.seconds = static_cast<uint16_t>(seconds);

  if (!optionalNumber(o["untilPressureBar"], config::kProfileMinUntilBar, config::kProfileMaxBar, &s.untilPressureBar, why, sizeof(why), "untilPressureBar"))
    return fail("step %d: %s", number, why);
  if (!optionalNumber(o["untilWeightG"], 1.0f, config::kProfileMaxWeightG, &s.untilWeightG, why, sizeof(why), "untilWeightG"))
    return fail("step %d: %s", number, why);
  return nullptr;
}

void makeMaintenance(Profile& out) {
  memset(&out, 0, sizeof(out));
  strncpy(out.name, config::kMaintenanceName, kProfileNameMaxLen);
  out.temperatureC = config::kMaintenanceTempC;
  out.stepCount = 1;
  out.steps[0].pressureBar = config::kMaintenanceBar;
  out.steps[0].seconds = config::kProfileMaxStepS;
}

struct ListContext { NameCallback callback; void* context; };

void listOne(const char* fileName, size_t sizeBytes, void* context) {
  ListContext* c = static_cast<ListContext*>(context);
  const size_t n = strlen(fileName);
  if (n <= 5 || strcmp(fileName + n - 5, ".json") != 0) return;   // only profiles (no .tmp or .bak)
  char name[kProfileNameMaxLen + 1];
  if (n - 5 > kProfileNameMaxLen) return;
  memcpy(name, fileName, n - 5);
  name[n - 5] = 0;
  if (isMaintenance(name)) return;                                // the built-in one is used
  c->callback(name, sizeBytes, c->context);
}

// Saves the selected name as a setting ("" = Classic).
bool rememberChoice(const char* name) {
  JsonDocument doc;
  doc[settings::kProfileKey] = name;
  char json[96];
  const size_t n = serializeJson(doc, json, sizeof(json));
  const SaveResult r = settings::saveFromJson(json, n);
  return r == SaveResult::kSaved || r == SaveResult::kSavedWithDefaults;
}

}  // namespace

bool isValidName(const char* name) {
  return name != nullptr && name[0] != 0 && strlen(name) <= kProfileNameMaxLen && storage::isSafeFileName(name);
}

const char* parse(const char* json, size_t length, Profile& out) {
  JsonDocument doc;
  if (json == nullptr || deserializeJson(doc, json, length)) return fail("not valid JSON");
  if (!doc.is<JsonObject>()) return fail("not a JSON object");

  memset(&out, 0, sizeof(out));
  const char* name = doc["name"] | "";
  if (!isValidName(name)) return fail("the name must be 1 to %d letters, digits, spaces, dots, dashes or underscores", kProfileNameMaxLen);
  strncpy(out.name, name, kProfileNameMaxLen);

  const settings::Spec& temp = settings::spec(settings::Id::kBrewTempC);
  if (!isNumber(doc["temperatureC"])) return fail("temperatureC is missing");
  out.temperatureC = doc["temperatureC"].as<float>();
  if (out.temperatureC < temp.minValue || out.temperatureC > temp.maxValue)
    return fail("temperatureC must be %g to %g", temp.minValue, temp.maxValue);

  char why[64];
  if (!optionalNumber(doc["stopAtWeightG"], 0.0f, config::kProfileMaxWeightG, &out.stopAtWeightG, why, sizeof(why), "stopAtWeightG"))
    return fail("%s", why);

  const char* atWeight = doc["atWeight"] | "dump";
  if (strcmp(atWeight, "rampDown") == 0) out.rampDownAtWeight = true;
  else if (strcmp(atWeight, "dump") != 0) return fail("atWeight must be \"dump\" or \"rampDown\"");

  JsonArrayConst steps = doc["steps"].as<JsonArrayConst>();
  if (steps.isNull() || steps.size() == 0) return fail("a profile needs at least one step");
  if (steps.size() > config::kProfileMaxSteps) return fail("a profile can have at most %d steps", config::kProfileMaxSteps);
  int number = 0;
  for (JsonVariantConst v : steps) {
    number++;
    if (!v.is<JsonObjectConst>()) return fail("step %d is not an object", number);
    const char* reason = parseStep(v.as<JsonObjectConst>(), number, out.steps[number - 1]);
    if (reason != nullptr) return reason;
  }
  out.stepCount = static_cast<uint8_t>(number);
  return nullptr;
}

size_t toJson(const Profile& p, char* out, size_t outSize) {
  JsonDocument doc;
  doc["name"] = p.name;
  doc["temperatureC"] = p.temperatureC;
  doc["stopAtWeightG"] = p.stopAtWeightG;
  doc["atWeight"] = p.rampDownAtWeight ? "rampDown" : "dump";
  JsonArray steps = doc["steps"].to<JsonArray>();
  for (uint8_t i = 0; i < p.stepCount; i++) {
    const Step& s = p.steps[i];
    JsonObject o = steps.add<JsonObject>();
    if (s.name[0]) o["name"] = s.name;
    if (s.pumpOff) {
      o["pump"] = "off";
    } else {
      o["pressureBar"] = s.pressureBar;
      o["transition"] = s.ramp ? "ramp" : "jump";
    }
    o["seconds"] = s.seconds;
    if (s.untilPressureBar > 0) o["untilPressureBar"] = s.untilPressureBar;
    if (s.untilWeightG > 0) o["untilWeightG"] = s.untilWeightG;
  }
  if (doc.overflowed() || measureJson(doc) + 1 > outSize) return 0;
  return serializeJson(doc, out, outSize);
}

void begin() {
  storage::makeFolder(config::kProfilesFolder);
  s_hasActive = false;
  const char* name = settings::active().profile;
  if (name[0] == 0) {
    Serial.println("[profile] Classic");
    return;
  }
  const char* why = load(name, s_profile);
  if (why != nullptr) {
    Serial.printf("[profile] \"%s\" could not be used (%s): using Classic\n", name, why);
    return;
  }
  s_hasActive = true;
  Serial.printf("[profile] \"%s\", %u steps\n", s_profile.name, static_cast<unsigned>(s_profile.stepCount));
}

const Profile* active() { return s_hasActive ? &s_profile : nullptr; }
const char*    activeName() { return s_hasActive ? s_profile.name : ""; }

const char* load(const char* name, Profile& out) {
  if (!isValidName(name)) return "not a valid profile name";
  if (isMaintenance(name)) { makeMaintenance(out); return nullptr; }
  char path[80];
  pathFor(name, ".json", path, sizeof(path));
  size_t length = 0;
  if (!storage::readText(path, s_text, sizeof(s_text), &length)) return "no such profile on the card";
  const char* why = parse(s_text, length, out);
  if (why != nullptr) return why;
  strncpy(out.name, name, kProfileNameMaxLen);   // the file name is the profile's identity
  out.name[kProfileNameMaxLen] = 0;
  return nullptr;
}

const char* loadJson(const char* name, const char** json) {
  *json = nullptr;
  const char* why = load(name, s_scratch);
  if (why != nullptr) return why;
  if (toJson(s_scratch, s_text, sizeof(s_text)) != 0) *json = s_text;
  return nullptr;
}

const char* select(const char* name) {
  if (name == nullptr || name[0] == 0) {
    s_hasActive = false;
    return rememberChoice("") ? nullptr : "Classic is in use, but the choice could not be saved to the card";
  }
  const char* why = load(name, s_scratch);
  if (why != nullptr) return why;
  s_profile = s_scratch;
  s_hasActive = true;
  return rememberChoice(s_profile.name) ? nullptr : "in use, but the choice could not be saved to the card";
}

const char* save(const char* json, size_t length, char* nameOut) {
  const char* why = parse(json, length, s_scratch);
  if (why != nullptr) return why;
  if (isMaintenance(s_scratch.name)) return "Maintenance is built in: use another name";
  if (!storage::makeFolder(config::kProfilesFolder)) return "the profiles folder could not be made on the card";
  const size_t n = toJson(s_scratch, s_text, sizeof(s_text));
  if (n == 0) return "the profile is too large";
  char path[80], temp[80], backup[80];
  pathFor(s_scratch.name, ".json", path, sizeof(path));
  pathFor(s_scratch.name, ".tmp", temp, sizeof(temp));
  pathFor(s_scratch.name, ".bak", backup, sizeof(backup));
  if (!storage::writeAtomic(path, temp, backup, s_text, n)) return "it could not be written to the card";
  if (nameOut != nullptr) {
    strncpy(nameOut, s_scratch.name, kProfileNameMaxLen);
    nameOut[kProfileNameMaxLen] = 0;
  }
  if (s_hasActive && strcmp(s_profile.name, s_scratch.name) == 0) s_profile = s_scratch;   // used from the next shot
  return nullptr;
}

bool remove(const char* name) {
  if (!isValidName(name) || isMaintenance(name)) return false;
  char path[80];
  pathFor(name, ".json", path, sizeof(path));
  if (!storage::exists(path)) return false;
  const bool removed = storage::remove(path);
  pathFor(name, ".bak", path, sizeof(path));
  if (storage::exists(path)) storage::remove(path);
  pathFor(name, ".tmp", path, sizeof(path));
  if (storage::exists(path)) storage::remove(path);
  if (removed && s_hasActive && strcmp(s_profile.name, name) == 0) select("");
  return removed;
}

void forEach(NameCallback callback, void* context) {
  if (callback == nullptr) return;
  ListContext c = {callback, context};
  storage::forEachFileIn(config::kProfilesFolder, listOne, &c);
}

}  // namespace profile
