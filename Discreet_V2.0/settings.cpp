// ============================================================================
//  settings.cpp  -  see settings.h for what each function promises.
// ============================================================================
#include "settings.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>
#include <string.h>

#include "config.h"
#include "storage.h"

namespace settings {

namespace {

Settings     s_saved;           // what is in config.json
Settings     s_active;          // what the machine is using right now
LiveSettings s_live;
uint32_t     s_revision  = 0;
uint32_t     s_saveCount = 0;

// ---------------------------------------------------------------------------
//  Reading and writing one setting by its Id
// ---------------------------------------------------------------------------
float getValue(const Settings& s, Id id) {
  switch (id) {
    case Id::kPidKp:          return s.pidKp;
    case Id::kPidKi:          return s.pidKi;
    case Id::kPidKd:          return s.pidKd;
    case Id::kBrewTempC:      return s.brewTempC;
    case Id::kTempOffsetC:    return s.tempOffsetC;
    case Id::kSteamTempC:     return s.steamTempC;
    case Id::kTargetWeightG:  return s.targetWeightG;
    case Id::kWeightOffsetG:  return s.weightOffsetG;
    case Id::kPidOnly:        return s.pidOnly ? 1.0f : 0.0f;
    case Id::kLoadCellFactor: return s.loadCellFactor;
    case Id::kWeightOn:       return s.weightOn ? 1.0f : 0.0f;
    case Id::kPredictTrimG:   return s.predictTrimG;
    case Id::kPredictTune:    return s.predictTune ? 1.0f : 0.0f;
    case Id::kPredictOn:      return s.predictOn ? 1.0f : 0.0f;
    case Id::kLogShots:       return s.logShots ? 1.0f : 0.0f;
    case Id::kPredictLearned: return s.predictLearned ? 1.0f : 0.0f;
    case Id::kValveRelay:     return s.valveRelay ? 1.0f : 0.0f;
    case Id::kValveRelayHigh: return s.valveRelayHigh ? 1.0f : 0.0f;
    case Id::kTankLitres:     return s.tankLitres;
    case Id::kCount:          break;
  }
  return 0.0f;
}

void setValue(Settings& s, Id id, float v) {
  switch (id) {
    case Id::kPidKp:          s.pidKp = v; break;
    case Id::kPidKi:          s.pidKi = v; break;
    case Id::kPidKd:          s.pidKd = v; break;
    case Id::kBrewTempC:      s.brewTempC = v; break;
    case Id::kTempOffsetC:    s.tempOffsetC = v; break;
    case Id::kSteamTempC:     s.steamTempC = v; break;
    case Id::kTargetWeightG:  s.targetWeightG = v; break;
    case Id::kWeightOffsetG:  s.weightOffsetG = v; break;
    case Id::kPidOnly:        s.pidOnly = (v != 0.0f); break;
    case Id::kLoadCellFactor: s.loadCellFactor = v; break;
    case Id::kWeightOn:       s.weightOn = (v != 0.0f); break;
    case Id::kPredictTrimG:   s.predictTrimG = v; break;
    case Id::kPredictTune:    s.predictTune = (v != 0.0f); break;
    case Id::kPredictOn:      s.predictOn = (v != 0.0f); break;
    case Id::kLogShots:       s.logShots = (v != 0.0f); break;
    case Id::kPredictLearned: s.predictLearned = (v != 0.0f); break;
    case Id::kValveRelay:     s.valveRelay = (v != 0.0f); break;
    case Id::kValveRelayHigh: s.valveRelayHigh = (v != 0.0f); break;
    case Id::kTankLitres:     s.tankLitres = v; break;
    case Id::kCount:          break;
  }
}

Id idAt(uint8_t i) { return static_cast<Id>(i); }

// The on/off settings, kept as true/false in the file.
bool isSwitch(Id id) { return id == Id::kPidOnly || id == Id::kWeightOn || id == Id::kPredictTune || id == Id::kPredictOn || id == Id::kLogShots || id == Id::kPredictLearned || id == Id::kValveRelay || id == Id::kValveRelayHigh; }

bool numberAcceptable(const Spec& spec, float v) {
  return !isnan(v) && !isinf(v) && v >= spec.minValue && v <= spec.maxValue &&
         (spec.allowZero || v != 0.0f);
}

Settings makeDefaults() {
  Settings s;
  for (uint8_t i = 0; i < kSpecCount; i++) setValue(s, idAt(i), kSpecs[i].defaultValue);
  s.wifiSsid[0] = 0;
  s.wifiPassword[0] = 0;
  // No readable settings: a new machine, or a dead card. It starts in Maintenance (30 C), so a
  // machine nobody has checked yet is never hot (Skorch, V2.4.0). See also load().
  strncpy(s.profile, config::kMaintenanceName, kProfileNameMaxLen);
  s.profile[kProfileNameMaxLen] = 0;
  return s;
}

LiveSettings makeLiveDefaults() {
  LiveSettings l;
  l.preinfusionS           = liveSpec(LiveId::kPreinfusionS).defaultValue;
  l.bloomS                 = liveSpec(LiveId::kBloomS).defaultValue;
  l.extractionPressureBar  = liveSpec(LiveId::kExtractionPressureBar).defaultValue;
  l.preinfusionPressureBar = liveSpec(LiveId::kPreinfusionPressureBar).defaultValue;
  return l;
}

// ---------------------------------------------------------------------------
//  JSON in
// ---------------------------------------------------------------------------
// The standard name wins over the prototype's name.
JsonVariantConst findKey(const JsonDocument& doc, const char* key, const char* legacyKey) {
  JsonVariantConst v = doc[key];
  if (v.isNull() && legacyKey != nullptr) v = doc[legacyKey];
  return v;
}

// Applies every setting found in the document to the target. Sets *fixed when a
// value had to be replaced by its default (or text was refused).
void applyDocument(const JsonDocument& doc, Settings& target, bool* fixed) {
  for (uint8_t i = 0; i < kSpecCount; i++) {
    const Spec& spec = kSpecs[i];
    JsonVariantConst v = findKey(doc, spec.key, spec.legacyKey);
    if (v.isNull()) continue;                                    // missing: keep the current value

    float value = spec.defaultValue;
    bool accepted = false;
    if (isSwitch(idAt(i)) && v.is<bool>()) {
      value = v.as<bool>() ? 1.0f : 0.0f;
      accepted = true;
    } else if (v.is<float>()) {
      value = v.as<float>();
      accepted = numberAcceptable(spec, value);
    }
    if (!accepted) {
      Serial.printf("[settings] %s is not acceptable (limits %.1f to %.1f), using default %.4f\n",
                    spec.key, spec.minValue, spec.maxValue, spec.defaultValue);
      value = spec.defaultValue;
      if (fixed != nullptr) *fixed = true;
    }
    setValue(target, idAt(i), value);
  }

  struct TextField { const char* key; const char* legacy; char* dest; size_t maxLen; };
  const TextField fields[] = {
      {kWifiSsidKey, kWifiSsidLegacyKey, target.wifiSsid, kWifiSsidMaxLen},
      {kWifiPasswordKey, kWifiPasswordLegacyKey, target.wifiPassword, kWifiPasswordMaxLen},
      {kProfileKey, nullptr, target.profile, kProfileNameMaxLen},
  };
  for (const TextField& f : fields) {
    JsonVariantConst v = findKey(doc, f.key, f.legacy);
    if (v.isNull()) continue;
    const char* text = v.is<const char*>() ? v.as<const char*>() : nullptr;
    if (text == nullptr || strlen(text) > f.maxLen) {
      Serial.printf("[settings] %s refused (too long or not text), keeping the old one\n", f.key);
      if (fixed != nullptr) *fixed = true;
      continue;
    }
    strncpy(f.dest, text, f.maxLen);
    f.dest[f.maxLen] = 0;
  }
}

// True if the text is a JSON object holding at least one setting we know.
bool isUsableSettingsText(const char* text, size_t length) {
  JsonDocument doc;
  if (deserializeJson(doc, text, length)) return false;
  if (!doc.is<JsonObject>()) return false;
  for (uint8_t i = 0; i < kSpecCount; i++) {
    if (!findKey(doc, kSpecs[i].key, kSpecs[i].legacyKey).isNull()) return true;
  }
  return !findKey(doc, kWifiSsidKey, kWifiSsidLegacyKey).isNull();
}

// ---------------------------------------------------------------------------
//  JSON out, and the safe write to the card
// ---------------------------------------------------------------------------
size_t buildJson(const Settings& s, char* out, size_t outSize, bool legacyKeys) {
  JsonDocument doc;
  for (uint8_t i = 0; i < kSpecCount; i++) {
    const Spec& spec = kSpecs[i];
    const char* key = legacyKeys ? spec.legacyKey : spec.key;
    if (key == nullptr) continue;                                // the prototype had no such setting
    float v = getValue(s, idAt(i));
    if (isSwitch(idAt(i))) doc[key] = (v != 0.0f);
    else if (v == floorf(v) && fabsf(v) < 1000000.0f) doc[key] = static_cast<long>(v);
    else doc[key] = v;
  }
  doc[legacyKeys ? kWifiSsidLegacyKey : kWifiSsidKey] = s.wifiSsid;
  doc[legacyKeys ? kWifiPasswordLegacyKey : kWifiPasswordKey] = s.wifiPassword;
  if (!legacyKeys) doc[kProfileKey] = s.profile;

  size_t needed = measureJson(doc);
  if (needed + 1 > outSize || doc.overflowed()) return 0;
  return serializeJson(doc, out, outSize);
}

bool writeSavedToCard() {
  char buffer[config::kConfigJsonBytes];
  size_t length = buildJson(s_saved, buffer, sizeof(buffer), false);
  if (length == 0) {
    Serial.println("[settings] could not build the settings text");
    return false;
  }
  return storage::writeAtomic(config::kConfigPath, config::kConfigTempPath, config::kConfigBackupPath,
                              buffer, length);
}

}  // namespace

// ---------------------------------------------------------------------------
//  Start-up
// ---------------------------------------------------------------------------
// Predicted weight's first learning (Skorch, 2026-12-21): switching predicted weight on for the
// first time switches learning (LOG SHOTS) on, and it stays on until 5 shots have a cup weight
// (predictLearned). After that, learning can be switched on and off freely.
// Predicted weight also needs the valve relay (V2.4.0): without it, it stays off.
static void keepConsistent(Settings& s) {
  if (!s.valveRelay) s.predictOn = false;
  if (s.predictOn && !s.predictLearned) s.logShots = true;
}

LoadSource load() {
  s_saved = makeDefaults();
  s_live = makeLiveDefaults();
  s_revision++;

  LoadSource source = LoadSource::kDefaults;
  if (storage::isMounted()) {
    const char* paths[] = {config::kConfigPath, config::kConfigTempPath, config::kConfigBackupPath};
    char buffer[config::kConfigJsonBytes];
    uint8_t used = 0;
    if (storage::readFirstValid(paths, 3, isUsableSettingsText, buffer, sizeof(buffer), &used)) {
      JsonDocument doc;
      // Parse from a const pointer so the text is copied. Parsing a writable buffer would
      // change it in place, and the buffer is written back to the card below.
      deserializeJson(doc, static_cast<const char*>(buffer));
      applyDocument(doc, s_saved, nullptr);
      if (doc[kProfileKey].isNull()) s_saved.profile[0] = 0;       // a file from before profiles: Classic, as it always was
      // A file from before V2.4.0 has no valveRelay. Predicted weight on means the relay is fitted (it needs it).
      if (doc[spec(Id::kValveRelay).key].isNull() && s_saved.predictOn) s_saved.valveRelay = true;
      keepConsistent(s_saved);

      if (used == 0) {
        source = LoadSource::kMainFile;
      } else if (used == 1) {
        source = LoadSource::kTempFile;
        // finish the interrupted save: the complete temporary file becomes the main file
        if (!storage::rename(config::kConfigTempPath, config::kConfigPath)) {
          Serial.println("[settings] could not finish the interrupted save");
        }
      } else {
        source = LoadSource::kBackup;
        // rebuild the main file from the backup. The backup itself is left untouched.
        if (!storage::writeText(config::kConfigPath, buffer, strlen(buffer))) {
          Serial.println("[settings] could not rebuild config.json from the backup");
        }
      }
    }
  }

  s_active = s_saved;
  return source;
}

// ---------------------------------------------------------------------------
//  Reading
// ---------------------------------------------------------------------------
const Settings&     saved()  { return s_saved; }
const Settings&     active() { return s_active; }
const LiveSettings& live()   { return s_live; }
uint32_t            revision()  { return s_revision; }
uint32_t            saveCount() { return s_saveCount; }

// ---------------------------------------------------------------------------
//  Saving
// ---------------------------------------------------------------------------
SaveResult saveFromJson(const char* json, size_t length) {
  JsonDocument doc;
  if (json == nullptr || deserializeJson(doc, json, length) || !doc.is<JsonObject>()) {
    return SaveResult::kInvalidJson;
  }

  bool fixed = false;
  Settings newSaved = s_saved;
  applyDocument(doc, newSaved, &fixed);
  Settings newActive = s_active;
  applyDocument(doc, newActive, nullptr);    // same values, so the same fixes
  keepConsistent(newSaved);
  keepConsistent(newActive);

  s_saved  = newSaved;
  s_active = newActive;
  s_revision++;

  if (!writeSavedToCard()) return SaveResult::kWriteFailed;
  s_saveCount++;
  return fixed ? SaveResult::kSavedWithDefaults : SaveResult::kSaved;
}

bool setLoadCellFactor(float factor) {
  if (!numberAcceptable(spec(Id::kLoadCellFactor), factor)) return false;
  s_saved.loadCellFactor  = factor;
  s_active.loadCellFactor = factor;
  s_revision++;
  return writeSavedToCard();     // false if the card could not be written; the factor stays in force until power-off
}

bool setPredictTrimG(float g) {
  if (!numberAcceptable(spec(Id::kPredictTrimG), g)) return false;
  s_saved.predictTrimG  = g;
  s_active.predictTrimG = g;
  s_revision++;
  return writeSavedToCard();
}

bool setLogShots(bool on) {
  s_saved.logShots  = on;
  s_active.logShots = on;
  keepConsistent(s_saved);
  keepConsistent(s_active);
  s_revision++;
  return writeSavedToCard();
}

bool setPredictLearned(bool done) {
  s_saved.predictLearned  = done;
  s_active.predictLearned = done;
  s_revision++;
  return writeSavedToCard();
}

bool setValveRelay(bool fitted) {
  s_saved.valveRelay  = fitted;
  s_active.valveRelay = fitted;
  keepConsistent(s_saved);
  keepConsistent(s_active);
  s_revision++;
  return writeSavedToCard();
}

bool setValveRelayHigh(bool high) {
  s_saved.valveRelayHigh  = high;
  s_active.valveRelayHigh = high;
  s_revision++;
  return writeSavedToCard();
}

bool setWeightOn(bool on) {
  s_saved.weightOn  = on;
  s_active.weightOn = on;
  s_revision++;
  return writeSavedToCard();
}

size_t toJson(char* out, size_t outSize, bool legacyKeys) {
  if (out == nullptr || outSize == 0) return 0;
  return buildJson(s_saved, out, outSize, legacyKeys);
}

// ---------------------------------------------------------------------------
//  The + and - buttons
// ---------------------------------------------------------------------------
bool adjust(Id id, int delta) {
  int minValue, maxValue;
  if (id == Id::kTargetWeightG) {
    minValue = kAdjustTargetWeightMinG;
    maxValue = kAdjustTargetWeightMaxG;
  } else if (id == Id::kWeightOffsetG) {
    minValue = kAdjustWeightOffsetMinG;
    maxValue = kAdjustWeightOffsetMaxG;
  } else {
    return false;
  }
  float v = getValue(s_active, id) + static_cast<float>(delta);
  if (v < minValue) v = static_cast<float>(minValue);
  if (v > maxValue) v = static_cast<float>(maxValue);
  setValue(s_active, id, v);
  s_revision++;
  return true;
}

bool adjustLive(LiveId id, int delta) {
  if (id >= LiveId::kCount) return false;
  const LiveSpec& spec = liveSpec(id);
  int* target = nullptr;
  switch (id) {
    case LiveId::kPreinfusionS:           target = &s_live.preinfusionS; break;
    case LiveId::kBloomS:                 target = &s_live.bloomS; break;
    case LiveId::kExtractionPressureBar:  target = &s_live.extractionPressureBar; break;
    case LiveId::kPreinfusionPressureBar: target = &s_live.preinfusionPressureBar; break;
    case LiveId::kCount:                  return false;
  }
  int v = *target + delta;
  if (v < spec.minValue) v = spec.minValue;
  if (v > spec.maxValue) v = spec.maxValue;
  *target = v;
  return true;
}

}  // namespace settings
