// ============================================================================
//  settings_table.h  -  every adjustable value, with its default and limits
//
//  This is the one place to change a default or a limit. Nothing else in the
//  firmware repeats these numbers.
//
//  There are three parts:
//    1. SAVED settings    kept in config.json on the SD card (survive power-off)
//    2. LIVE settings     changed from the screen or web page, reset at power-up
//    3. ADJUST limits     how far the + and - buttons can move a value
//
//  How a saved value is checked when it arrives (web page, screen or the file):
//    - key missing        the current value is kept
//    - value not a number, or outside min..max
//                         the default is used instead (it is NOT clamped)
//
//  Temperatures are the ones you SEE on the screen. The sensor offset is added
//  separately inside the firmware.
//
//  Each saved setting has two names:
//    key        the standard name used by the new code and the new web page
//    legacyKey  the prototype's name. Version 1 config.json files use it, so it
//               is always read as a fallback (Skorch chose to keep reading the
//               old names, for builders upgrading from version 1). The firmware
//               itself only writes the standard names.
// ============================================================================
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace settings {

// ---------------------------------------------------------------------------
//  1. SAVED settings
// ---------------------------------------------------------------------------
enum class Id : uint8_t {
  kPidKp,
  kPidKi,
  kPidKd,
  kBrewTempC,
  kTempOffsetC,
  kSteamTempC,
  kTargetWeightG,
  kWeightOffsetG,
  kPidOnly,
  kLoadCellFactor,
  kWeightOn,
  kPredictTrimG,
  kPredictTune,
  kPredictOn,
  kLogShots,
  kPredictLearned,
  kValveRelay,
  kValveRelayHigh,
  kTankLitres,
  kCount
};

struct Spec {
  const char* key;
  const char* legacyKey;    // nullptr if the prototype had no such setting
  float       defaultValue;
  float       minValue;
  float       maxValue;
  bool        allowZero;    // false = zero is rejected even if it is in range
  const char* unit;         // for documentation and the web page
};

//                       key               legacyKey        default    min      max   allowZero unit
constexpr Spec kSpecs[] = {
    /* kPidKp          */ {"pidKp",          "Kp",             75.0f,     0.0f,   500.0f, true,  ""},
    /* kPidKi          */ {"pidKi",          "Ki",              3.0f,     0.0f,   200.0f, true,  ""},
    /* kPidKd          */ {"pidKd",          "Kd",             40.0f,     0.0f,   200.0f, true,  ""},
    /* kBrewTempC      */ {"brewTempC",      "setpoint",       90.0f,     0.0f,   100.0f, true,  "C"},
    /* kTempOffsetC    */ {"tempOffsetC",    "offset",          8.0f,     0.0f,    15.0f, true,  "C"},
    /* kSteamTempC     */ {"steamTempC",     "steamSetpoint", 135.0f,   120.0f,   150.0f, true,  "C"},
    /* kTargetWeightG  */ {"targetWeightG",  "targetWeight",   36.0f,     0.0f,   100.0f, true,  "g"},
    /* kWeightOffsetG  */ {"weightOffsetG",  "weightOffset",    1.0f,     0.0f,    10.0f, true,  "g"},
    /* kPidOnly        */ {"pidOnly",        "PIDonly",         0.0f,     0.0f,     1.0f, true,  ""},
    /* kLoadCellFactor */ {"loadCellFactor", nullptr,        -642.9802f, -100000.0f, 100000.0f, false, ""},
    /* kWeightOn       */ {"weightOn",       nullptr,          1.0f,     0.0f,     1.0f, true,  ""},   // NEW 2026-12-11: weighing on or off
    /* kPredictTrimG   */ {"predictTrimG",   nullptr,          0.0f,   -20.0f,    20.0f, true,  "g"},  // NEW 2026-12-11: added to the predicted weight (user tuning)
    /* kPredictTune    */ {"predictTune",    nullptr,          0.0f,     0.0f,     1.0f, true,  ""},   // NEW 2026-12-11: ask how each predicted shot landed
    /* kPredictOn      */ {"predictOn",      nullptr,          0.0f,     0.0f,     1.0f, true,  ""},   // NEW 2026-12-20: predicted weight may stop a shot (off: Skorch)
    /* kLogShots       */ {"logShots",       nullptr,          0.0f,     0.0f,     1.0f, true,  ""},   // NEW 2026-12-21: log every shot for calibration (stays on: Skorch)
    /* kPredictLearned */ {"predictLearned", nullptr,          0.0f,     0.0f,     1.0f, true,  ""},   // NEW 2026-12-21: the first 5 learning shots are done (Skorch): learning may be switched off
    /* kValveRelay     */ {"valveRelay",     nullptr,          0.0f,     0.0f,     1.0f, true,  ""},   // NEW V2.4.0: the 3-way valve relay is fitted (off: Skorch, version 1 boards have none)
    /* kValveRelayHigh */ {"valveRelayHigh", nullptr,          0.0f,     0.0f,     1.0f, true,  ""},   // NEW V2.4.8: that relay's jumper is on H, not L (off: L, as on every machine before)
    /* kTankLitres     */ {"tankLitres",     nullptr,          2.1f,     0.0f,    20.0f, true,  "l"},  // NEW V2.4.0 (2026-12-23): the water tank (2.1: Gaggia Classic Evo Pro; 0 = not watched)
};

constexpr uint8_t kSpecCount = static_cast<uint8_t>(Id::kCount);

constexpr const Spec& spec(Id id) { return kSpecs[static_cast<uint8_t>(id)]; }

// Wi-Fi details are text, so they are not in the table above.
constexpr const char* kWifiSsidKey        = "wifiSsid";
constexpr const char* kWifiSsidLegacyKey  = "ssid";
constexpr const char* kWifiPasswordKey    = "wifiPassword";
constexpr const char* kWifiPasswordLegacyKey = "password";

// The selected pressure profile (text, empty = Classic). Not in version 1.
constexpr const char* kProfileKey         = "profile";

// ---------------------------------------------------------------------------
//  2. LIVE settings (not saved, they return to these defaults at power-up)
// ---------------------------------------------------------------------------
enum class LiveId : uint8_t {
  kPreinfusionS,
  kBloomS,
  kExtractionPressureBar,
  kPreinfusionPressureBar,
  kCount
};

struct LiveSpec {
  const char* key;
  const char* legacyKey;
  int         defaultValue;
  int         minValue;     // limits for the + and - buttons
  int         maxValue;
};

//                           key                       legacyKey          default min  max
constexpr LiveSpec kLiveSpecs[] = {
    /* kPreinfusionS           */ {"preinfusionS",           "preinftime",       8,   0,  20},
    /* kBloomS                 */ {"bloomS",                 "bloomtime",        0,   0,  20},
    /* kExtractionPressureBar  */ {"extractionPressureBar",  "pressuresetpoint", 9,   3,  12},   // 12, was 13: no more than the sensor can read (Skorch, 2026-12-23)
    /* kPreinfusionPressureBar */ {"preinfusionPressureBar", "prepressure",      3,   1,   9},
};

constexpr uint8_t kLiveSpecCount = static_cast<uint8_t>(LiveId::kCount);

constexpr const LiveSpec& liveSpec(LiveId id) { return kLiveSpecs[static_cast<uint8_t>(id)]; }

// ---------------------------------------------------------------------------
//  3. ADJUST limits for saved settings that the + and - buttons can also move.
//     These are wider or narrower than the saved limits above on purpose: they
//     are what the prototype allowed from the buttons.
// ---------------------------------------------------------------------------
constexpr int kAdjustBrewTempMinC     = 10;    // temperature as shown on the screen
constexpr int kAdjustBrewTempMaxC     = 96;
constexpr int kAdjustTargetWeightMinG = 0;
constexpr int kAdjustTargetWeightMaxG = 100;
constexpr int kAdjustWeightOffsetMinG = 0;
constexpr int kAdjustWeightOffsetMaxG = 20;

// ---------------------------------------------------------------------------
//  Sanity checks, caught when the code is compiled
// ---------------------------------------------------------------------------
constexpr bool specIsSane(const Spec& s) {
  return s.minValue <= s.maxValue && s.defaultValue >= s.minValue && s.defaultValue <= s.maxValue &&
         (s.allowZero || s.defaultValue != 0.0f);
}
constexpr bool allSpecsSane(uint8_t i) {
  return i >= kSpecCount ? true : (specIsSane(kSpecs[i]) && allSpecsSane(static_cast<uint8_t>(i + 1)));
}
constexpr bool liveSpecIsSane(const LiveSpec& s) {
  return s.minValue <= s.maxValue && s.defaultValue >= s.minValue && s.defaultValue <= s.maxValue;
}
constexpr bool allLiveSpecsSane(uint8_t i) {
  return i >= kLiveSpecCount ? true
                             : (liveSpecIsSane(kLiveSpecs[i]) && allLiveSpecsSane(static_cast<uint8_t>(i + 1)));
}

static_assert(sizeof(kSpecs) / sizeof(kSpecs[0]) == kSpecCount, "settings table and Id list are different lengths");
static_assert(sizeof(kLiveSpecs) / sizeof(kLiveSpecs[0]) == kLiveSpecCount, "live table and LiveId list are different lengths");
static_assert(allSpecsSane(0), "a saved setting has a default outside its own limits");
static_assert(allLiveSpecsSane(0), "a live setting has a default outside its own limits");
static_assert(kAdjustBrewTempMinC < kAdjustBrewTempMaxC, "brew temperature adjust limits are backwards");

}  // namespace settings
