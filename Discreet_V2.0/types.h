// ============================================================================
//  types.h  -  the shared vocabulary of the firmware
//
//  The names and data structures that more than one module needs. Modules hand
//  each other these structures instead of sharing global variables.
//
//  The numbers inside the code enums are the codes people see: error E4 is
//  FaultCode::kNoWifi = 4.
// ============================================================================
#pragma once

#include <stddef.h>
#include <stdint.h>

// ---------------------------------------------------------------------------
//  Scale
// ---------------------------------------------------------------------------
// Which scale is driving the weight cut-off for the current shot. The numbers
// are the same as the prototype's weightSource values.
enum class ScaleSource : uint8_t {
  kNone      = 0,
  kBluetooth = 1,
  kLoadCell  = 2,
  kPredict   = 3,   // NEW (2026-12-11): no scale, the weight is predicted from the pump (predict.h)
};

// What the checks have decided about the chosen scale during the current shot.
enum class ScaleTrust : uint8_t {
  kChecking = 0,   // still proving itself (zero check or pump hold)
  kTrusted  = 1,   // passed, the weight cut-off may use it
  kIgnored  = 2,   // failed, the cut-off ignores it for the rest of the shot
};

// ---------------------------------------------------------------------------
//  Shot
// ---------------------------------------------------------------------------
enum class ShotState : uint8_t {
  kIdle          = 0,   // brew switch is off
  kHold          = 1,   // load cell only: pump held off while the scale is zeroed and checked
  kPreinfusion   = 2,
  kBloom         = 3,   // pump off pause between pre-infusion and extraction
  kExtraction    = 4,
  kWeightReached = 5,   // target weight reached: pump off, valve relay released
  kAborted       = 6,   // a fault ended the shot (E1, E2 or E8)
};

// ---------------------------------------------------------------------------
//  Steaming (steam_watch.h)
// ---------------------------------------------------------------------------
enum class SteamState : uint8_t {
  kOff      = 0,   // brewing
  kHeating  = 1,   // steam mode, on the way up
  kReady    = 2,   // at steam heat, the steam valve is shut
  kSteaming = 3,   // the steam valve is open, after the beep (before it, that is only purging the steam wand)
  kFinished = 4,   // shut again: back in brew mode, and the boiler still has to be flushed
  kTimedOut = 5,   // nobody steamed for a long time: back in brew mode
};

// ---------------------------------------------------------------------------
//  Codes, shown on the touchscreen and the web page. Zero means "none".
//  The beeper only says how serious it is (Beep, below).
// ---------------------------------------------------------------------------
enum class FaultCode : uint8_t {          // errors, shown as E1, E2...: two long beeps
  kNone             = 0,
  kNoPressure       = 1,   // E1
  kPressureSensor   = 2,   // E2
  kNoTemperature    = 3,   // E3
  kNoWifi           = 4,   // E4 (unused since V2.2.0: the machine starts its own network instead, H8)
  kNoSdCard         = 5,   // E5
  kOverTemperature  = 6,   // E6
  kHeaterNotHeating = 7,   // E7
  kMaxShotTime      = 8,   // E8
  kUpdateFailed     = 9,   // E9
  kScaleProblem     = 10,  // E10 (added 2026-12-03)
  kCrashedMidCoffee = 11,  // E11: the pump is still on, and only the brew switch stops it (shot.h)
};

constexpr uint8_t kHighestFaultCode = 11;   // keep in step with the list above

enum class HeadsUpCode : uint8_t {        // heads-ups, shown as H1, H2...: two short beeps
  kNone                 = 0,
  kBluetoothScaleLost   = 1,   // H1
  kScaleFailedZeroCheck = 2,   // H2
  kScaleNotBelievable   = 3,   // H3
  kLoadCellNotResponding = 4,  // H4
  kSettingsBackupUsed   = 5,   // H5
  kSettingsReset        = 6,   // H6
  kMemoryLow            = 7,   // H7 (added 2026-12-04): the memory watch, once per power-on
  kOwnWifi              = 8,   // H8 (V2.2.0): couldn't join your Wi-Fi, so it runs its own network
  kBrewSwitchOnAtStart  = 9,   // H9 (V2.3.17): the pump waits until the brew switch has been off once (shot.h)
};

enum class GoodNews : uint8_t {           // one short beep, or two when it needs you (beepFor, below). Numbers: Skorch (2026-12-02)
  kNone                   = 0,
  kSdCardFound            = 1,
  kWifiConnected          = 2,
  kBluetoothScaleConnected = 3,
  kSteamReady             = 4,
  kMaintenanceAsk         = 5,   // V2.4.0: brew switch on in Maintenance; the pump waits for an answer (shot.h)
  kTankAsk                = 6,   // V2.4.0: brew switch on, and the water tank may be nearly empty; the pump waits for an answer (shot.h)
  kSteamFinished          = 7,   // V2.4.2: the steam valve is shut again, so it went back to brew; now flush (steam_watch.h)
  kSteamHoldsPump         = 8,   // V2.4.2: brew switch on while steam is on; the pump stays off (shot.h)
  kSteamTimedOut          = 9,   // V2.4.2: nobody steamed for 10 minutes, so it went back to brew
};

enum class BeepKind : uint8_t { kGoodNews, kHeadsUp, kError };

// What the beeper plays: how serious it is, and nothing more (Skorch, 2026-12-23). The most serious last.
enum class Beep : uint8_t {
  kInfo    = 0,   // 1 short: just so you know
  kLook    = 1,   // 2 short: look at the screen, it needs you
  kProblem = 2,   // 2 long:  something is wrong
};

// One entry in the alert history that the screen and web page read (/api/alerts).
struct AlertEvent {
  uint32_t id;       // counts up from 1 at every power-on
  uint32_t atMs;     // millis() when it happened
  BeepKind kind;
  uint8_t  number;   // the code: E<number>, H<number> or good news <number>
};

inline Beep beepFor(FaultCode)   { return Beep::kProblem; }
inline Beep beepFor(HeadsUpCode) { return Beep::kLook; }
inline Beep beepFor(GoodNews c) {
  return c == GoodNews::kMaintenanceAsk || c == GoodNews::kTankAsk || c == GoodNews::kSteamFinished || c == GoodNews::kSteamHoldsPump ? Beep::kLook : Beep::kInfo;
}

// ---------------------------------------------------------------------------
//  Settings
// ---------------------------------------------------------------------------
constexpr uint8_t kWifiSsidMaxLen     = 32;   // Wi-Fi standard limits
constexpr uint8_t kWifiPasswordMaxLen = 63;
constexpr uint8_t kProfileNameMaxLen  = 40;   // a profile name is also its file name (profiles/<name>.json)

// The values saved in config.json. Temperatures are as shown on the screen,
// the sensor offset is added separately by the firmware.
struct Settings {
  float pidKp          = 0;
  float pidKi          = 0;
  float pidKd          = 0;
  float brewTempC      = 0;
  float tempOffsetC    = 0;
  float steamTempC     = 0;
  float targetWeightG  = 0;
  float weightOffsetG  = 0;
  bool  pidOnly        = false;
  float loadCellFactor = 0;
  bool  weightOn       = true;    // NEW (2026-12-11): false = no weighing at all (no zeroing, no weight stop)
  float predictTrimG   = 0;       // NEW (2026-12-11): grams added to the predicted weight, learnt from the user's answers
  bool  predictTune    = false;   // NEW (2026-12-11), unused since V2.3.12: learning (logShots) asks instead; kept so old files still read
  bool  predictOn      = false;   // NEW (2026-12-20): predicted weight may stop a shot (no scale). Off until the user switches it on
  bool  logShots       = false;   // NEW (2026-12-21): log every shot (flow_lab) to calibrate predicted weight. Kept through restarts
  bool  predictLearned = false;   // NEW (2026-12-21): the first 5 learning shots are done; until then, predicted weight on keeps logging on
  bool  valveRelay     = false;   // NEW (V2.4.0): the 3-way valve relay is fitted. Off: the relay is never driven, and predicted weight stays off
  bool  valveRelayHigh = false;   // NEW (V2.4.8): its High/Low jumper is on H, so a high signal switches it on. Off: on L, as always before
  float tankLitres     = 0;       // NEW (V2.4.0, 2026-12-23): the size of the water tank. 0 = not watched (tank.h)
  char  wifiSsid[kWifiSsidMaxLen + 1]         = {0};
  char  wifiPassword[kWifiPasswordMaxLen + 1] = {0};
  char  profile[kProfileNameMaxLen + 1]       = {0};   // the selected profile; empty = Classic
};

// Values changed from the screen or web page that return to their defaults at
// power-up.
struct LiveSettings {
  int preinfusionS            = 0;
  int bloomS                  = 0;
  int extractionPressureBar   = 0;
  int preinfusionPressureBar  = 0;
};

// Where the settings came from at start-up, so the right heads-up can be given.
enum class LoadSource : uint8_t {
  kMainFile = 0,   // config.json read normally
  kTempFile = 1,   // config.json missing, a complete config.tmp was recovered
  kBackup   = 2,   // config.json damaged, config.bak used (heads-up H5)
  kDefaults = 3,   // nothing readable, built-in defaults used (heads-up H6)
};

// What happened when new settings were posted.
enum class SaveResult : uint8_t {
  kSaved             = 0,
  kSavedWithDefaults = 1,   // saved, but one or more values were out of range and were reset
  kInvalidJson       = 2,
  kWriteFailed       = 3,
};

// ---------------------------------------------------------------------------
//  Status snapshot
//  One picture of the whole machine at one moment. Both web interfaces are
//  built from this, so they can never disagree with each other.
// ---------------------------------------------------------------------------
struct MachineStatus {
  // Temperature. "Display" values already have the sensor offset taken off.
  float temperatureC       = 0;    // current temperature, display value
  float targetTempC        = 0;    // what the heater is aiming for, display value
  bool  heaterOn           = false;
  bool  steaming           = false;   // steam mode is on
  SteamState steamState    = SteamState::kOff;

  // Pressure and pump
  float   pressureBar      = 0;
  uint8_t pumpPower        = 0;

  // Shot
  ShotState shotState      = ShotState::kIdle;
  uint32_t  shotSeconds    = 0;    // shot timer
  bool      brewSwitchOn   = false;
  bool      valveReleased  = false;

  // Scale
  bool        scaleOn      = false;              // some scale is providing a weight
  ScaleSource scaleSource  = ScaleSource::kNone; // the one chosen for this shot
  ScaleTrust  scaleTrust   = ScaleTrust::kChecking;
  float       weightG      = 0;              // the weight to show: the scale's, or the predicted weight
  float       loadCellNoiseG = 0;            // how much the load cell's readings jump about by themselves (V2.4.8)
  float       predictedG   = 0;              // the predicted weight (this or the last shot), whatever the source
  float       pumpedG      = 0;              // the water the pump pushed in that shot
  bool        predictReady = false;          // predicted weight may stop a shot (settings predictOn)

  // Faults
  FaultCode   activeFault  = FaultCode::kNone;

  // Pressure profile. The name is the selected profile ("" = Classic); the step
  // values are for the shot running now (0 when no profile shot is running).
  char    profileName[kProfileNameMaxLen + 1] = {0};
  uint8_t profileStep       = 0;
  uint8_t profileStepCount  = 0;
  float   profileTargetBar  = 0;
  float   profileStopAtWeightG = 0;   // the selected profile's stop weight (0 = none, or Classic)
  float   profileTemperatureC  = 0;   // and its temperature (0 for Classic)

  // Memory (bytes). "Lowest" and "spare" are the worst seen since start-up; -1 = not running.
  uint32_t freeHeapBytes          = 0;
  uint32_t lowestFreeHeapBytes    = 0;
  int32_t  loopStackSpareBytes    = -1;
  int32_t  scaleStackSpareBytes   = -1;
  int32_t  loadCellStackSpareBytes = -1;

  // Settings in force
  Settings     settings;
  LiveSettings live;
};
