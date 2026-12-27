// ============================================================================
//  config.h  -  fixed engineering constants for the Discreet controller
//
//  Every timing, threshold and limit the firmware uses lives here, grouped by
//  topic. Nothing in this file is saved to the SD card. The settings you change
//  from the web page or screen (PID values, brew temperature, target weight and
//  so on) live in settings_table.h instead.
//
//  Naming: kPascalCase. Unit suffixes: Ms = milliseconds, C = degrees Celsius,
//  Bar = bar, G = grams, Hz = per second, Pct = percent.
//
//  Pressure limits are doubles on purpose: the prototype compared them as doubles,
//  and a float 0.2 is not the same number as a double 0.2.
//
//  Values marked "NEW" are behaviour that did not exist in the prototype.
//  Values marked "TUNE" are the ones to adjust during final testing.
// ============================================================================
#pragma once

#include <stdint.h>

namespace config {

// ---------------------------------------------------------------------------
//  1. Start-up
// ---------------------------------------------------------------------------
constexpr uint32_t kSerialBaud            = 115200;
constexpr uint32_t kBootSettleMs          = 2000;   // wait after the serial port opens
constexpr uint32_t kSdReleaseDelayMs      = 200;    // pause after SD and SPI are shut down
constexpr uint32_t kReadyDelayMs          = 2000;   // pause before the machine starts working

// The firmware version, shown on the web page and the screen. Add 1 to the last
// number for every build that is flashed. The middle number (a new feature) and the
// first only change when Skorch decides.
constexpr const char* kFirmwareVersion = "V2.4.3";

// ---------------------------------------------------------------------------
//  2. Control loop timing
// ---------------------------------------------------------------------------
constexpr uint32_t kPressureIntervalMs    = 50;     // pressure read and pump control rate
constexpr uint32_t kPidIntervalMs         = 250;    // thermocouple read and PID rate
constexpr uint8_t  kPumpTrimEveryNTicks   = 4;      // pump power is trimmed every Nth pressure tick

// Brew switch off detection. The prototype counted 100 passes of the main loop
// with the sync pin high. That is kept, with a minimum time added so that a
// faster loop can never make the count shorter than a mains half-cycle.
constexpr uint32_t kBrewSwitchOffPasses   = 100;
constexpr uint32_t kBrewSwitchOffMinMs    = 10;     // NEW. TUNE
constexpr uint32_t kStartSwitchOnWarnMs   = 1000;   // brew switch still on this long after start-up: H9, the pump waits (V2.3.17)

// How often the serial monitor shows how fast the main loop is running (passes per
// second). Useful for comparing with the prototype. 0 = never.
constexpr uint32_t kLoopRateReportMs      = 0;      // TUNE. Off (Skorch, 2026-12-01). 10000 = every 10 s

// The loop guard (loop_guard.h, Skorch 2026-12-18, audit S1): if the main loop has not finished a
// pass for this long, a separate task switches the heater and the pump off until it carries on.
constexpr uint32_t kLoopStallMs           = 1000;   // TUNE
constexpr uint32_t kLoopGuardCheckMs      = 100;    // the guard looks this often
constexpr uint32_t kLoopGuardStackBytes   = 2048;
constexpr uint8_t  kLoopGuardCore         = 1;      // the loop's core, where the dimmer's interrupt runs
constexpr uint8_t  kLoopGuardPriority     = 2;      // above the loop (1), so a loop that spins still lets it run

// ---------------------------------------------------------------------------
//  3. Temperature and heater
// ---------------------------------------------------------------------------
constexpr double   kPidOutputMin          = 0;
constexpr double   kPidOutputMax          = 255;
constexpr double   kHeaterOnOutput        = 127;    // heater is on when PID output is at or above this
constexpr float    kThermocoupleMinC      = 0;      // a reading at or below this is not valid (0.0 = data line stuck low)
constexpr float    kOverTemperatureC      = 170;    // NEW. Error E6, heater locked out
constexpr float    kSteamReadyBelowC      = 5;      // steam ready when reading > steam target minus this

// ---------------------------------------------------------------------------
//  3b. Steaming (steam_watch.h). NEW (2026-12-27, Skorch)
//  A model of a boiler with its steam valve shut, made from recordings of Skorch's Gaggia Classic (22 and 23
//  December 2026). On his first logged steaming (27 December) it said within 0.3 C how far the temperature would
//  still climb. The pressures are from that log. TUNE, with a log of real steaming (TESTING.md).
// ---------------------------------------------------------------------------
constexpr double   kBoilerHeat            = 4.7;    // flat out, the heater warms the element by this many degrees a second
constexpr double   kBoilerElementLoses    = 0.12;   // each second the element passes on this part of its difference to the metal...
constexpr double   kBoilerMetalGains      = 0.33;   // ...which warms the metal by this part of it
constexpr double   kBoilerMetalLoses      = 0.29;   // and the same from the metal...
constexpr double   kBoilerWaterGains      = 0.0235; // ...to the water
constexpr uint8_t  kSteamLagReadings      = 14;     // 3.5 s from the heater to the sensor
// How a surprise of 1 degree in the reading is shared out: over the element, the metal, the water, and
// the strength of the heater (while it is learning) or the missing heat (after that).
constexpr double   kSteamLearnShare[4]    = {1.22, 0.430, 0.832, 0.050};
constexpr double   kSteamWatchShare[4]    = {0.040, 0.435, 2.22, -0.217};
constexpr double   kSteamStrengthMin      = 0.5;    // the weakest and the strongest heater it will believe in
constexpr double   kSteamStrengthMax      = 1.8;
constexpr double   kSteamLearnBelowC      = 15;     // learning stops this far under the steam target
// The valve, by the pressure. Shut: 2 bar at "ready", 3.3 after steaming, 12 with the boiler full of water. Open: 0.8 to 1.0.
constexpr double   kSteamSeenBar          = 1.2;    // the sensor can see the boiler: it has read this much since STEAM was tapped
constexpr uint8_t  kSteamHighReadings     = 24;     // opened: a fall from the highest of the last 6 s...
constexpr double   kSteamOpensTo          = 0.65;   // ...to under this part of it...
constexpr double   kSteamOpensByBar       = 0.4;    // ...by at least this much
constexpr double   kSteamFollowDown       = 0.5;    // while it is open its pressure is followed this quickly down...
constexpr double   kSteamFollowUp         = 0.05;   // ...and up (parts of the difference, each reading)
constexpr double   kSteamShutSureTimes    = 2.0;    // shut again: this many times the pressure while it was open...
constexpr double   kSteamShutTimes        = 1.5;    // ...or this many, and the heat no longer goes missing either:
constexpr double   kSteamShutHeatPart     = 0.5;    //    under this part of what usually went missing
constexpr double   kSteamShutByBar        = 0.4;    // (at least this much more, in both cases)
constexpr uint32_t kSteamRisenMs          = 1500;   // for this long
constexpr double   kSteamRiseTimes        = 1.25;   // it is being shut from the moment the pressure is this many times what it was while open
constexpr uint32_t kSteamTurnedDownMs     = 20000;  // still on its way after this long, and at least kSteamShutPart of the heat still goes missing: only turned down
constexpr uint32_t kSteamRealByPressureMs = 10000;  // open for less than this is a purge: steam stays on
// The valve, by the heat alone, where the pressure sensor cannot see the boiler
constexpr double   kSteamOpenOver         = 0.78;   // open: this much heat missing (degrees a second)...
constexpr uint32_t kSteamOpenMs           = 3000;   // ...for this long
constexpr double   kSteamShutPart         = 0.5;    // shut again: under this part of what usually went missing...
constexpr double   kSteamUsualMin         = 0.75;   // ...which counts as this much at least...
constexpr uint32_t kSteamShutMs           = 1500;   // ...for this long
constexpr uint32_t kSteamRealMs           = 20000;  // it takes longer to notice this way, so only this long is not a purge
// The heater in steam mode. At 139 C as shown (147 at the sensor) the machine's own steam thermostat cut in on Skorch's machine, and
// the heat came back at 110 C, 70 s later. The heat already on its way is worth about 3 C, so the heater stops before it is that hot.
constexpr double   kSteamPeakOverC        = 1.0;    // with the heater off it may still get this far over the target, no further...
constexpr double   kSteamPeakOpenOverC    = 2.0;    // ...or this far while the steam valve is open: more steam, and still in time if it is shut all at once
constexpr uint8_t  kSteamPeakReadings     = 24;     // looked for in the next 6 s
constexpr double   kSteamAgainBelowC      = 15;     // cooled down this far under the target: "heating" again, and another beep when it is ready
constexpr uint32_t kSteamIdleMs           = 600000; // 10 minutes at steam heat and nobody steams: back to brew (Skorch)
constexpr uint32_t kSteamGapMs            = 1500;   // no readings for this long: the model starts again
static_assert(kSteamLagReadings < 32, "the heater's past is kept in 32 bits");
static_assert(kSteamPeakReadings > kSteamLagReadings, "the heat on its way has to have arrived");

// ---------------------------------------------------------------------------
//  4. Pressure sensor (0 to 3.3 V)
// ---------------------------------------------------------------------------
constexpr double   kPressureFullScaleBar  = 12.0;    // sensor output at 3.3 V
constexpr double   kAdcMaxCount           = 4095.0;
constexpr uint32_t kPressureIgnoreStartMs = 500;    // reads 0 for this long after the shot clock starts

// ---------------------------------------------------------------------------
//  5. Pump control
// ---------------------------------------------------------------------------
constexpr uint8_t  kPumpFull              = 255;
constexpr uint8_t  kPumpTrimMin           = 120;    // trimming never goes below this
constexpr uint8_t  kPumpTrimMax           = 255;
constexpr int      kPumpTrimUp            = 1;      // added when pressure is low
constexpr int      kPumpTrimDown          = 2;      // taken off when pressure is high
constexpr double   kPumpHoldBandBar       = 0.2;    // no trimming inside target +/- this
constexpr double   kPumpCutAboveBar       = 0.3;    // pump cut instantly above target plus this
constexpr double   kPreinfusionBoostBelowBar = 1.0;   // full power while pressure <= pre-infusion target minus this
constexpr double   kExtractionBoostBelowBar  = 2.0;   // full power while pressure < extraction target minus this

// Starting pump power for a pressure target: the first row whose maxBar is at or
// above the target is used. Above the last row, kPumpPowerAboveTable is used.
struct PumpPowerStep {
  float   maxBar;
  uint8_t power;
};
constexpr PumpPowerStep kPumpPowerTable[] = {
    {3.0f, 140}, {4.0f, 143}, {5.0f, 147}, {6.0f, 149},
    {7.0f, 153}, {8.0f, 155}, {9.0f, 160}, {10.0f, 170},
};
constexpr uint8_t  kPumpPowerTableRows    = sizeof(kPumpPowerTable) / sizeof(kPumpPowerTable[0]);
constexpr uint8_t  kPumpPowerAboveTable   = 190;

// ---------------------------------------------------------------------------
//  6. Shot sequence
// ---------------------------------------------------------------------------
// If bloom is on and the pre-infusion time is under the first number, the shot
// uses the second number instead. The saved setting is no longer changed.
constexpr int      kBloomMinPreinfusionS  = 5;
constexpr int      kBloomForcedPreinfusionS = 8;
constexpr uint32_t kMaxShotMs             = 90000;  // NEW. Error E8

// Valve relay fires this long after the pump stops at the target weight.
constexpr uint32_t kValveDelayMs          = 100;

// ---------------------------------------------------------------------------
//  7. Scale shot start and weight cut-off (load cell and Bluetooth scale alike;
//     rules decided by Skorch on 2026-12-03)
// ---------------------------------------------------------------------------
// Start-up hold. The pump stays off while the scale is zeroed and checked. All the
// checks happen here: none once the pump runs (a fast shot puts weight
// on the scale at once).
constexpr uint32_t kHoldSettleMs          = 400;    // let the solenoid clunk settle, then tare. TUNE
constexpr uint32_t kHoldStableMs          = 500;    // weight must stay at zero this long... TUNE
constexpr uint32_t kHoldRecheckMs         = 500;    // ...and still be at zero this much later. TUNE
constexpr float    kHoldToleranceG        = 1.0f;   // grams counted as zero. TUNE
constexpr uint32_t kHoldTryMs             = 1800;   // one try (load cell): settle, zero, check. TUNE
constexpr uint32_t kBleHoldTryMs          = 2500;   // one try (Bluetooth: its zero takes longer). TUNE
constexpr uint32_t kBleTareSettleMs       = 700;    // Bluetooth readings this soon after zeroing are not judged
constexpr uint32_t kBleReadingMs          = 100;    // the Bluetooth weight is judged this often
constexpr uint8_t  kHoldTries             = 2;      // then error E10 and the pump waits. TUNE

// Once the pump is running (all times count from pump start).
constexpr uint32_t kLockoutMs             = 5000;   // no weight cut-off before this. TUNE
constexpr float    kPlausibleBaseG        = 3.0f;   // allowed weight = this + flow limit x seconds. TUNE
constexpr float    kMaxFlowGPerS          = 8.0f;   // weight climbing faster than this is not believed. TUNE
constexpr uint32_t kFlushLateMs           = 5000;   // FLUSH arriving this soon after the brew switch went on still makes it a flush (V2.3.15)
constexpr double   kFlushPressureBar      = 9.0;    // flush mode: the pump aims for this (full power with no portafilter)
constexpr float    kMaxDropBelowPeakG     = 5.0f;   // a fall bigger than this is not believable. TUNE
constexpr uint8_t  kImplausibleSamples    = 3;      // in a row before the scale is ignored
constexpr uint8_t  kCutoffSamples         = 3;      // in a row at or over target before the pump stops. TUNE
// The cup being moved (Skorch, 2026-12-18): pushing the cup into the middle of the scale makes
// the weight jump about for half a second or so. A reading that changes by more than coffee could
// add since the last one (kMaxFlowGPerS) plus this margin starts a pause: no "not believable"
// check until the weight has stopped jumping for kDisturbSettleMs. A pause lasting over
// kDisturbMaxMs is judged as usual (a scale that is really wrong still gets H3).
constexpr float    kDisturbMarginG        = 1.5f;   // TUNE
constexpr uint32_t kDisturbSettleMs       = 500;    // TUNE
constexpr uint32_t kDisturbMaxMs          = 1500;   // TUNE
// A hand or a spoon on the scale (2026-12-25): the weight goes up faster than the pump could make
// it (kPumpMaxGPerS) and stays there. That is not coffee, however still it is, so the pause lasts
// until it has gone, but no longer than kRestMaxMs (then H3). In every pause the shot goes by the
// pace the coffee had over about the last kPaceMs, so it still stops at about the right weight.
// (On Skorch's 16 logged shots: typically 1.5 g over after 6 s, 5 g at the very worst within 8 s.
// Then it drifts.)
constexpr float    kPumpMaxGPerS          = 12.0f;  // the pump with nothing in its way moves about 10
constexpr uint32_t kRestMaxMs             = 8000;   // TUNE
constexpr uint32_t kPaceMs                = 2000;   // TUNE
constexpr float    kSurgeGPerS            = 2.0f;   // in a pause the coffee may have sped up by this much, no more. TUNE
constexpr uint32_t kBleHangMs             = 2500;   // a Bluetooth scale that repeats itself may be hanging, and then catches up in one go: by this much at the most. TUNE

// ---------------------------------------------------------------------------
//  8. Bluetooth scale connection
// ---------------------------------------------------------------------------

constexpr uint16_t kBleScanIntervalMs     = 45;
constexpr uint16_t kBleScanWindowMs       = 15;
constexpr uint32_t kBleTaskPeriodMs       = 500;
constexpr uint32_t kBleTaskStackBytes     = 6144;
constexpr uint8_t  kBlePacketMinBytes     = 15;     // shorter packets are ignored

// ---------------------------------------------------------------------------
//  9. Load cell (HX711)
// ---------------------------------------------------------------------------
constexpr float    kLoadCellSmoothing     = 0.2f;   // 0 to 1, lower = smoother
constexpr uint32_t kLoadCellValidMs       = 1000;   // reading is stale after this long without a sample
constexpr uint32_t kLoadCellTaskPeriodMs  = 20;
constexpr uint32_t kLoadCellTaskStackBytes = 4096;
constexpr uint8_t  kLoadCellTaskCore      = 0;
constexpr uint8_t  kLoadCellBootTareSamples = 10;
constexpr uint8_t  kLoadCellAnswers       = 5;       // a board is there once its data pin has been pulled low this many times in a row (every 20 ms)

// Calibration (NEW): put a known weight on the scale and press Calibrate.
constexpr uint8_t  kCalibrationSamples    = 10;     // readings averaged
constexpr float    kCalibrationMinWeightG = 5.0f;   // lightest weight accepted, and lightest reading
constexpr float    kCalibrationMaxWeightG = 1000.0f;  // the load cell is 1 kg (Skorch, 2026-12-03; was 5000)
constexpr float    kCalibrationMaxSpreadG = 1.0f;   // readings must agree to within this
constexpr uint32_t kCalibrationTimeoutMs  = 5000;

// ---------------------------------------------------------------------------
//  10. Faults and heads-ups (thresholds)
// ---------------------------------------------------------------------------
// E1 no pressure: pump at or above this power, for this long, with pressure
// under the limit. The limit is kNoPressureBelowBar, or kNoPressureTargetFraction
// of the target for that part of the shot if that is lower (3 bar pre-infusion
// -> 1.5 bar, 9 bar extraction -> 1.8 bar, 1 bar pre-infusion -> 0.5 bar).
// Rinsing the group with no portafilter triggers it on purpose (Skorch's decision):
// measured on the machine 2026-12-02, a flush reads 0.7 to 1.2 bar at full pump.
constexpr uint8_t  kNoPressurePumpMin     = 128;
constexpr uint32_t kNoPressureMs          = 4000;
constexpr float    kNoPressureBelowBar    = 1.8f;   // TUNE. Was 0.5, which a flush never got under
constexpr float    kNoPressureTargetFraction = 0.5f; // TUNE

// E2, at the start of a shot only (Skorch, 2026-12-23): pressure that gets to the top of the scale (about 12 bar) in
// the first kSensorWatchMs, and stays there for kSensorStuckHighMs, means a blind basket was left in, the solenoid
// did not dump the boiler pressure, or the sensor is stuck. Later in a shot 12 bar is not an error: a 12 bar profile
// gets there slowly, and the OPV holds it. Between shots 12 bar is normal (closed boiler heating). Clears when the
// shot ends, or after kSensorOkClearMs of good readings during it.
constexpr uint32_t kSensorWatchMs         = 3000;
constexpr float    kSensorStuckHighCount  = 4090;
constexpr uint32_t kSensorStuckHighMs     = 2000;
constexpr uint32_t kSensorOkClearMs       = 2000;

// E3 no temperature reading.
constexpr uint8_t  kTempInvalidReads      = 3;      // in a row
constexpr uint32_t kTempOkClearMs         = 5000;

// E7 heater not heating: output at full for this long with less than this rise.
constexpr uint8_t  kHeaterFullOutput      = 250;
constexpr uint32_t kHeaterTestMs          = 300000; // 5 minutes
constexpr float    kHeaterMinRiseC        = 5.0f;

// ---------------------------------------------------------------------------
//  11. Beeper
// ---------------------------------------------------------------------------
constexpr uint32_t kBeepShortMs           = 150;
constexpr uint32_t kBeepLongMs            = 700;
constexpr uint32_t kBeepGapMs             = 200;    // between the two beeps of a pair
constexpr uint32_t kBeepQuietMs           = 800;    // between one signal and the next

// Alerts for the screen and web page (/api/alerts): how many recent events are kept.
constexpr uint8_t  kAlertHistoryLength    = 8;      // NEW (2026-12-02)

// ---------------------------------------------------------------------------
//  Pressure profiles (profile.cpp). NEW (2026-12-03)
//  A profile file is refused if anything in it is outside these limits.
// ---------------------------------------------------------------------------
constexpr const char* kProfilesFolder     = "/profiles";
// Maintenance (Skorch, V2.4.0): built in, like Classic, so it is there with no card and cannot be
// deleted. New machines start in it. His own profile's numbers: 30 C, 11 bar, no stop weight.
constexpr const char* kMaintenanceName    = "Maintenance";
constexpr float    kMaintenanceTempC      = 30.0f;
constexpr float    kMaintenanceBar        = 11.0f;
constexpr uint8_t  kProfileMaxSteps       = 20;
constexpr uint8_t  kProfileStepNameMaxLen = 23;
constexpr float    kProfileMinBar         = 1.0f;   // a pumping step aims for at least this
constexpr float    kProfileMaxBar         = 12.0f;  // and never more than this
constexpr float    kProfileMinUntilBar    = 0.5f;   // the lowest "end early on pressure"
constexpr uint16_t kProfileMaxStepS       = 90;     // the 90 s shot limit (E8) still applies on top
constexpr float    kProfileMaxWeightG     = 100.0f; // stop weight and "until weight"
constexpr uint16_t kProfileJsonBytes      = 6144;   // memory for reading or writing one profile file
constexpr float    kProfileLowTargetBar   = 4.0f;   // at or below: boost like a Classic pre-infusion, above: like extraction

// ---------------------------------------------------------------------------
//  14. Predicted weight (predict.h). NEW (2026-12-11), reworked 2026-12-20
//  With no scale, the weight in the cup is worked out from the pump power, the
//  pressure and the time. These are Skorch's numbers, built in for everyone; a
//  builder's own from calibrate.html are kept in /predict.json on the card and
//  used instead (flow_lab.h). Predicted weight is off until the user switches it
//  on (settings predictOn, Skorch 2026-12-20).
// ---------------------------------------------------------------------------

// Open flow (no portafilter, so almost no pressure) at each pump power, in grams of
// water per second. Rows in rising power order; straight lines between them; no flow
// below the first row. MEASURED on Skorch's machine 2026-12-18 (flowtest.html, load cell, no
// portafilter, 0 to 1.2 bar, water at 30 C): the average of two sweeps, which agreed within a few %.
struct FlowStep {
  uint8_t power;
  float   gPerS;
};
constexpr FlowStep kPredictFlowTable[] = {
    {100, 0.0f},  {120, 2.33f}, {130, 3.59f}, {140, 4.61f}, {150, 5.56f}, {160, 6.40f},
    {170, 6.93f}, {180, 7.37f}, {190, 7.75f}, {200, 8.03f}, {220, 8.33f}, {255, 8.35f},
};
constexpr uint8_t  kPredictFlowTableRows  = sizeof(kPredictFlowTable) / sizeof(kPredictFlowTable[0]);
// With pressure (predict.h): each bar takes some of the pump's power away, and at the stall pressure nothing moves. Fitted
// to Skorch's 13 logged shots, 18 to 23 Dec 2026, to be right all the way through a shot: stopped by it at 20, 25, 30, 36
// and 45 g, each shot judged by numbers from the other twelve, 53 of those 65 cups are within 5 g of the target (typically
// 4.5 g; two shots of 19 December about 11 g). His OPV tests at power 150, a blind basket, climb slower and slower the way
// this says: a quarter of the speed at 8.5 bar, next to nothing at 11.5. Before 2026-12-23 it was a stall at 15 bar, 17.9 g
// held back and 1.86 g more for every second above 7 bar: only right at the end of a 36 g shot, typically 11 g off at 25 and 45 g.
constexpr double   kPredictStallBar       = 18.0;    // pressure at which the pump moves no water
constexpr double   kPredictPowerPerBar    = 4.0;     // pump power (of 255) that each bar takes away
constexpr float    kPredictRetainG        = 40.9f;   // water that never reaches the cup: in the coffee, and the space above it
constexpr const char* kPredictFile        = "/predict.json";   // a builder's own calibration (flow_lab.h)
constexpr const char* kShotsFile          = "/shots.json";     // the logged shots, kept through restarts (flow_lab.h)
constexpr const char* kPredictTempPath    = "/predict.tmp";    // the safe save of those two files (storage::writeAtomic)
constexpr const char* kPredictBackupPath  = "/predict.bak";
constexpr const char* kShotsTempPath      = "/shots.tmp";
constexpr const char* kShotsBackupPath    = "/shots.bak";
constexpr uint8_t  kPredictFitMinShots    = 1;       // learning refits from the first shot with a cup weight (2026-12-21)
constexpr uint8_t  kPredictLearnShots     = 5;       // first learning: shots with a cup weight before it may be switched off (Skorch)
constexpr uint8_t  kPredictLearnFrom      = 20;      // ...from every shot listed that counts, up to the newest this many (Skorch, 2026-12-23)
constexpr uint32_t kPredictAskMinPumpMs   = 5000;    // a shot this short is not logged or asked about (a flush by hand, a mistake)
constexpr float    kPredictMinCupG        = 5.0f;    // a scale that saw less than this in the cup: a backflush, not a shot to learn from (2026-12-23)
constexpr uint32_t kPredictReadingMs      = 100;     // the weight stop looks at the prediction this often
// The cup question: an answer this far from the prediction is refused.
constexpr double   kPredictTuneMaxErrorG  = 30.0;    // an answer further off than this is refused (the wrong cup?)

// The pump test, the OPV check and the new install test: START, and the brew switch not turned on (Skorch, 2026-12-23). It beeps, forgets the
// test and says so, or the next shot would run the test instead. A pump test stopped part way may be carried on for longer.
constexpr uint32_t kTestSwitchOnMs        = 10000;
constexpr uint32_t kTestPartWayMs         = 600000;
constexpr const char* kTestForgotten      = "Brew switch not turned on: the test has been reset. Tap START again";
constexpr const char* kTestNotInPidOnly   = "PID only is on, so the test cannot control the pump. Switch it off first (Settings, PID)";

// The pump test (flow_lab.h, on calibrate.html): open flow at each power, into a jug on a scale
// The pump test's own list (calibrate.html START): the powers Skorch measured, 10 s each
constexpr uint8_t  kFlowTestPowers[]      = {100, 120, 130, 140, 150, 160, 170, 180, 190, 200, 220, 255};
constexpr uint8_t  kFlowTestDefaultSeconds = 10;
constexpr uint8_t  kFlowTestMinPower      = 80;
constexpr uint8_t  kFlowTestMaxPower      = 255;
constexpr uint8_t  kFlowTestMaxSteps      = 16;      // powers in one sweep
constexpr uint8_t  kFlowTestMaxSeconds    = 30;
constexpr uint32_t kFlowTestSettleMs      = 1500;    // brew switch on: wait, zero the scale...
constexpr uint32_t kFlowTestZeroMs        = 1500;    // ...then let the zero settle before the pump starts
constexpr uint32_t kFlowTestDrainMs       = 10000;   // after each power: 10 s for the drips (Skorch), then the next power
constexpr uint32_t kFlowTestMarginMs      = 20000;   // the sweep's own time limit: its planned length plus this (not the 90 s shot limit)
constexpr float    kFlowTestMaxScaleG     = 900.0f;  // stop the sweep before the jug overloads the 1 kg load cell
constexpr double   kFlowTestCutBar        = 10.0;    // pump cut above this (a portafilter left in)
// The OPV check (opv_check.h, Skorch 2026-12-20): is the pressure sensor right? A blind basket,
// pushed just past the over-pressure valve. E2 is not watched during a run.
constexpr uint8_t  kOpvFlushPower         = 255;     // first, flat out...
constexpr uint32_t kOpvFlushMs            = 5000;    // ...for this long, so the OPV's pipe is full of water
constexpr uint32_t kOpvDumpMs             = 1500;    // then the valve relay lets the pressure out this long...
constexpr uint32_t kOpvSettleMs           = 700;     // ...and closes; this long later the reading is checked
constexpr double   kOpvDroppedMarginBar   = 1.0;     // it must be this far under the OPV to start the climb
constexpr uint8_t  kOpvFastPower          = 190;     // the climb: this power until...
constexpr double   kOpvFastUntilBar       = 10.0;    // ...this (or 2 bar under the OPV if lower)...
constexpr double   kOpvFastUnderOpvBar    = 2.0;
constexpr uint8_t  kOpvPower              = 150;     // ...then this (Skorch: 140 and 145 could not hold 10 bar)
constexpr double   kOpvAboveBar           = 1.0;     // stop this far past the OPV (12 -> 13, 9 -> 10)
constexpr double   kOpvMaxAboveBar        = 2.0;     // a second run after "no water" goes this far past (Skorch)
constexpr double   kOpvMaxTargetBar       = 14.0;    // never past this (Skorch: no machine ships over 12 bar, so 14 tells us)
constexpr double   kOpvTrustBar           = 11.5;    // above this the reading is not trusted (it tops out at 12):
constexpr double   kOpvFitToBar           = 11.95;   // the rise at kOpvPower, fitted up to here, is carried on
constexpr double   kOpvMinBar             = 6.0;     // the OPV pressures the page accepts
constexpr double   kOpvMaxBar             = 12.0;    // (Skorch: the highest OPV fitted is 12 bar)
constexpr uint32_t kOpvMaxClimbMs         = 30000;   // the climb stops after this, target reached or not
constexpr uint32_t kOpvHoldMs             = 20000;   // readings carry on this long after the pump stops
constexpr uint32_t kOpvRowEveryMs         = 50;      // 20 readings a second (the sensor is read every 50 ms)
constexpr uint32_t kOpvHoldRowEveryMs     = 250;     // 4 a second while it holds, to save memory
constexpr uint16_t kOpvRows               = 900;     // enough for the longest run
static_assert(kOpvMaxBar + kOpvAboveBar <= kOpvMaxTargetBar, "a first run stays under the cap");
static_assert(kOpvMaxBar + kOpvMaxAboveBar <= kOpvMaxTargetBar, "a second run stays under the cap");
// "Not sure": no target; the climb goes on until WATER is tapped on the page, or the cap.
constexpr double   kOpvFindFastUntilBar   = 3.0;     // 190 until this, then 150: a slower climb to watch (Skorch)
constexpr double   kOpvFindDroppedBar     = 5.0;     // the reading must be under this after the release
constexpr uint32_t kOpvReactionMs         = 500;     // from water at the pipe to the tap reaching the machine
constexpr uint32_t kOpvFindPastTopMs      = 6000;    // no WATER tap this long after the sensor tops out: stop (Skorch; the
                                                      // OPV caps the real pressure, as in the flush)

// The new install test (install_test.h, Skorch V2.4.0). Pressure first, with cold water: a blind
// basket, the pump at a low power, up through the steps. Then the heater, up through its steps.
constexpr float    kInstallMaxStartC      = 45.0f;   // the boiler must be cooler than this to start
constexpr double   kInstallBars[]         = {3, 4, 5, 6, 7, 8, 9, 10};
constexpr uint8_t  kInstallBarCount       = sizeof(kInstallBars) / sizeof(kInstallBars[0]);
constexpr uint8_t  kInstallPower          = 150;     // the pump power it starts at (Skorch)
constexpr uint8_t  kInstallPowerStep      = 5;       // a step not reached in kInstallStepMs: this much more...
constexpr uint8_t  kInstallPowerMax       = 190;     // ...every kInstallBumpMs, up to this. TUNE
constexpr uint32_t kInstallStepMs         = 10000;   // (Skorch: 10 s)
constexpr uint32_t kInstallBumpMs         = 3000;    // TUNE
constexpr uint32_t kInstallGiveUpMs       = 5000;    // at the most power for this long, and still not there: that is its limit
constexpr uint32_t kInstallHoldMs         = 2000;    // pump off at each step (Skorch: a couple of seconds)
constexpr double   kInstallLeakBar        = 1.5;     // losing more than this in that time is a leak. TUNE
constexpr double   kInstallRiseBar        = 1.0;     // climbing more than this in that time: the pump has not stopped. TUNE (0.3 on Skorch's machine)
constexpr double   kInstallCutBar         = 11.5;    // never past this: the reading is not trusted above it
constexpr uint32_t kInstallDryMs          = 15000;   // still under kInstallDryBar after this: no water, or no reading
constexpr double   kInstallDryBar         = 1.0;
constexpr double   kInstallOpvBar         = 8.0;     // stopped at this or more: most likely a 9 bar OPV
// The valve relay. Pressure leaves the boiler when the valve opens again into the emptied group, so the
// reading is taken then (the sensor is on the boiler side). One click, and more only if pressure is left:
// each one can dip a weak power supply enough to restart the machine (V2.3.14, was 3 to 6). One is
// enough: 12 bar to 0 in half a second in opvtest_15 to 18.
constexpr uint32_t kInstallReleaseMs      = 1000;
constexpr uint32_t kInstallReopenMs       = 1000;
constexpr uint8_t  kInstallMinClicks      = 1;
constexpr uint8_t  kInstallMaxClicks      = 3;
constexpr double   kInstallEmptyBar       = 1.0;     // counts as empty
// The heater
constexpr float    kInstallTempsC[]       = {40, 60, 80, 90};
constexpr uint8_t  kInstallTempCount      = sizeof(kInstallTempsC) / sizeof(kInstallTempsC[0]);
// A step passes once the boiler got there, peaked, and is coming back down with the heater off: it switches on AND off
// (Skorch, 2026-12-23). A steady temperature is not waited for: that takes a 10 minute warm-up.
constexpr float    kInstallFallC          = 0.5f;    // coming down: this much under the peak (two steps of the sensor)
constexpr float    kInstallMaxOverC       = 15.0f;   // the highest peak, over the target. Skorch's boiler: 8 at 40 C. TUNE
constexpr float    kInstallBandC          = 2.0f;    // a calm boiler hardly peaks: staying within this...
constexpr uint32_t kInstallSettleMs       = 30000;   // ...for this long passes too
constexpr float    kInstallRunawayC       = 20.0f;   // this far past the target: stop at once
constexpr uint32_t kInstallTempMs         = 900000;  // 15 min for one step, then it cannot do it. TUNE
constexpr uint32_t kInstallUnwatchedMs    = 300000;  // no page or screen asking for 5 min while heating: stop
constexpr uint32_t kInstallBarRowMs       = 250;     // the graph: pressure 4 times a second,
constexpr uint32_t kInstallTempRowMs      = 10000;   // temperature every 10 s
constexpr uint16_t kInstallRows           = 400;     // 100 s of pressure, or 66 min of temperature
static_assert(kInstallBars[kInstallBarCount - 1] < kInstallCutBar, "the top step is under the cut");
static_assert(static_cast<uint64_t>(kInstallTempMs) * kInstallTempCount / kInstallTempRowMs <= kInstallRows, "every temperature row fits");
static_assert(kMaintenanceBar <= kProfileMaxBar, "Maintenance is a valid profile");

constexpr uint32_t kShotLogEveryMs        = 200;     // test shots: one line of the log this often
constexpr uint16_t kShotLogRows           = 460;     // 92 s at 200 ms (the 90 s limit, E8, ends a shot first)

static_assert(kPredictFlowTableRows >= 2, "the flow table needs at least two rows");
static_assert(kPredictFlowTableRows <= 16, "the flow table holds at most 16 rows (predict::kMaxRows)");
static_assert(kPredictStallBar > kProfileMaxBar, "the stall pressure must be above any pressure a shot aims for");

// ---------------------------------------------------------------------------
//  12. Network
// ---------------------------------------------------------------------------
constexpr uint16_t kHttpPort              = 80;
constexpr uint32_t kWifiConnectTimeoutMs  = 10000;   // start-up: then its own network (was 20 s; 10 s from V2.2.0, Skorch)
constexpr uint32_t kWifiPollMs            = 500;
constexpr const char* kMdnsName           = "discreet";   // reachable as discreet.local
constexpr const char* kOtaHostname        = "Discreet";
constexpr const char* kOtaPassword        = "discreet";   // TUNE: change for release

// The machine's own network, when it has no Wi-Fi or can't join yours (wifi_mode.h, V2.2.0).
// The screen looks for this name, so change both together. The password is public (at least
// 8 characters, a Wi-Fi rule). Phones and the screen reach the machine at 192.168.4.1.
constexpr const char* kOwnWifiName        = "Discreet Coffee";
constexpr const char* kOwnWifiPassword    = "discreetcoffee";
constexpr uint8_t  kOwnWifiMaxClients     = 4;
constexpr uint32_t kWifiLostBeforeOwnMs   = 10000;   // your Wi-Fi gone this long while running: own network on. TUNE
constexpr uint32_t kHomeWifiRetryMs       = 60000;   // on its own network: try your Wi-Fi again this often. TUNE
constexpr uint32_t kNewWifiTryMs          = 20000;   // new details from the screen: this long to join (V2.2.1). TUNE
constexpr uint32_t kNewWifiSettleMs       = 2000;    // ignore "joined" this soon after starting (still the old link)
constexpr uint32_t kNewWifiHandoverMs     = 15000;   // joined from its own network: keep that on this long for the screen. TUNE

// ---------------------------------------------------------------------------
//  13. Storage
// ---------------------------------------------------------------------------
constexpr const char* kConfigPath         = "/config.json";
constexpr const char* kConfigTempPath     = "/config.tmp";
constexpr const char* kConfigBackupPath   = "/config.bak";
constexpr const char* kIndexPath          = "/index.html";
constexpr uint16_t kConfigJsonBytes       = 768;    // memory reserved for reading and writing the settings file

// ---------------------------------------------------------------------------
//  15. The water tank (tank.h). NEW (2026-12-23, Skorch)
//  No sensor: the water the pump moves is counted from the last "tank refilled".
//  The tank's size is a setting (settings_table.h tankLitres).
// ---------------------------------------------------------------------------
constexpr const char* kTankFile           = "/tank.json";
constexpr const char* kTankTempPath       = "/tank.tmp";
constexpr const char* kTankBackupPath     = "/tank.bak";
constexpr float    kTankWarnG             = 300.0f;  // TUNE. A shot with less than this left asks first: about 3 shots, each with a flush...
constexpr float    kTankWarnPart          = 0.25f;   // ...or less than this part of a small tank
constexpr float    kTankLearnPart         = 0.25f;   // "how much is really left" teaches the rate only once this part of the tank has gone
constexpr float    kTankFirstRate         = 1.1f;    // until the user has said how much is really left, count 10% more: better a warning too early than a dry tank
constexpr float    kTankMinRate           = 0.5f;    // the limits of that rate (real water / water counted)
constexpr float    kTankMaxRate           = 2.0f;
constexpr uint32_t kTankAgainMs           = 10000;   // brew switch off and on again within this: start without asking (no touchscreen needed)

// ---------------------------------------------------------------------------
//  Sanity checks, caught when the code is compiled
// ---------------------------------------------------------------------------
static_assert(kPumpTrimMin < kPumpTrimMax, "pump trim range is backwards");
static_assert(kHoldTryMs > kHoldSettleMs + kHoldStableMs + kHoldRecheckMs + 200, "a hold try is too short to ever succeed");
static_assert(kBleHoldTryMs > kHoldSettleMs + kBleTareSettleMs + kHoldStableMs + kHoldRecheckMs, "a Bluetooth hold try is too short to ever succeed");
static_assert(kBeepShortMs < kBeepLongMs, "short beep must be shorter than long beep");
static_assert(kOverTemperatureC > 160, "over-temperature limit is below the old 160 limit");
static_assert(kCutoffSamples >= 1, "cut-off needs at least one sample");
static_assert(kBrewSwitchOffPasses >= 1, "brew switch debounce needs at least one pass");

// ---------------------------------------------------------------------------
//  Memory watch (NEW 2026-12-04, Skorch's limits). Heads-up H7 "Memory low" sounds
//  once per power-on when the lowest free memory since start-up, or the spare stack
//  of the main loop or either scale task, drops below these. The machine carries on.
// ---------------------------------------------------------------------------
constexpr uint32_t kMemoryCheckIntervalMs = 1000;
constexpr uint32_t kMemoryLowHeapBytes    = 20 * 1024;   // 20 KB. TUNE
constexpr uint32_t kMemoryLowStackBytes   = 512;         // 0.5 KB. TUNE

}  // namespace config
