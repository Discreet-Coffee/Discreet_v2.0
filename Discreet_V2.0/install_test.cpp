// ============================================================================
//  install_test.cpp  -  see install_test.h for what it does and why.
// ============================================================================
#include "install_test.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <stdlib.h>
#include <string.h>
#include <new>

#include "buzzer.h"
#include "config.h"
#include "faults.h"
#include "pressure.h"
#include "profile.h"
#include "pump.h"
#include "settings.h"
#include "shot.h"
#include "storage.h"
#include "temperature.h"
#include "types.h"
#include "valve.h"
#include "web_reply.h"

namespace install_test {

namespace {

enum class Phase : uint8_t {
  kIdle,
  kArmed,        // waiting for the brew switch
  kClimb,        // the pump on, to the next pressure
  kHold,         // the pump off at that pressure
  kSaved,        // the pressures are on the card: the valve is next
  kRelease,      // the valve relay lets go (the boiler shut, the group emptied)
  kReopen,       // the valve open again (the boiler empties into the group)
  kSwitchOff,    // done with the pump: waiting for the brew switch to go off
  kHeat,
  kPassed,
  kFailed,
  kStopped,
};

enum class Outcome : uint8_t { kNone, kOk, kWarning, kSkipped, kFailed };

struct Row {
  uint16_t t;            // pressure: hundredths of a second. Temperature: seconds
  int16_t  value100;     // bar or C, x 100
  uint8_t  extra;        // the pump power, or the target temperature
};

struct TempResult {
  uint16_t seconds;      // how long the step took (0 = not done)
  int16_t  over10;       // the most it went past the target, x 10
  bool     skipped;      // the boiler was already hotter than this
};

constexpr uint8_t  kRowsPerRequest = 40;
constexpr uint32_t kControlMs = 50;          // the pressure is read this often

Phase    s_phase = Phase::kIdle;
uint32_t s_nowMs = 0;                 // the loop's clock, for the web handlers (millis() can be ahead of it)
uint32_t s_phaseMs = 0;               // when the phase began
uint32_t s_startMs = 0;               // when this part's graph began
uint32_t s_lastRowMs = 0;
uint32_t s_lastControlMs = 0;
uint32_t s_lastAskMs = 0;             // when a page or the screen last asked (nobody watching)
Row*     s_rows = nullptr;            // taken at the first START: 2 KB that brewing does not have to go without
uint16_t s_rowCount = 0;
bool     s_heatRows = false;          // the rows are temperatures (else pressures)

char     s_message[200] = "";
char     s_warning[200] = "";
Outcome  s_pressure = Outcome::kNone, s_valve = Outcome::kNone, s_heater = Outcome::kNone;

// the pressure part
uint8_t  s_step = 0;
uint8_t  s_power = 0;
uint32_t s_bumpMs = 0;                // when the power last went up
uint8_t  s_over = 0;                  // readings in a row at or over the step
double   s_holdFromBar = 0;
int16_t  s_held100[config::kInstallBarCount];   // the pressure after the hold, x 100: the step passed (0 = not yet)
double   s_topBar = 0;                // the highest reading
uint8_t  s_topPower = 0;
uint8_t  s_clicks = 0;
double   s_emptyBar = 0;              // what was left after the last click

// the heater part
uint32_t   s_insideMs = 0;            // when it came within the band (0 = it is not)
bool       s_reached = false;
double     s_peakC = 0;
TempResult s_temps[config::kInstallTempCount];

// Where the test is, kept on the card while it runs, so a restart in the middle can be explained (V2.3.14)
enum class Stage : uint8_t { kPressure, kValve, kSwitchOff, kHeater };
constexpr const char* kPlaceFile = "/installtest.run";
bool     s_holdOff = false;           // restarted in the middle: the pump stays off until the brew switch goes off
uint32_t s_holdSinceMs = 0;           // (0 = the first pass has not come yet)

bool pumping(Phase p) {
  return p == Phase::kClimb || p == Phase::kHold || p == Phase::kSaved || p == Phase::kRelease || p == Phase::kReopen;
}
bool running() { return s_phase == Phase::kArmed || pumping(s_phase) || s_phase == Phase::kSwitchOff || s_phase == Phase::kHeat; }

void toPhase(Phase p) {
  s_phase = p;
  s_phaseMs = s_nowMs;
}

const char* phaseName(Phase p) {
  switch (p) {
    case Phase::kIdle:      return "idle";
    case Phase::kArmed:     return "armed";
    case Phase::kClimb:     return "climb";
    case Phase::kHold:      return "hold";
    case Phase::kSaved:
    case Phase::kRelease:   return "release";
    case Phase::kReopen:    return "reopen";
    case Phase::kSwitchOff: return "switchOff";
    case Phase::kHeat:      return "heat";
    case Phase::kPassed:    return "passed";
    case Phase::kFailed:    return "failed";
    case Phase::kStopped:   return "stopped";
  }
  return "idle";
}

const char* outcomeName(Outcome o) {
  switch (o) {
    case Outcome::kNone:    return "";
    case Outcome::kOk:      return "ok";
    case Outcome::kWarning: return "warning";
    case Outcome::kSkipped: return "skipped";
    case Outcome::kFailed:  return "failed";
  }
  return "";
}

void say(const char* text) { snprintf(s_message, sizeof(s_message), "%s", text); }

// ---------------------------------------------------------------- the graph and the files
void startRows(bool heat) {
  s_heatRows = heat;
  s_rowCount = 0;
  s_startMs = s_nowMs;
  s_lastRowMs = s_nowMs - (heat ? config::kInstallTempRowMs : config::kInstallBarRowMs);   // one straight away
}

void addRow(double value, uint8_t extra) {
  const uint32_t every = s_heatRows ? config::kInstallTempRowMs : config::kInstallBarRowMs;
  if (s_nowMs - s_lastRowMs < every) return;
  s_lastRowMs = s_nowMs;
  if (s_rowCount >= config::kInstallRows) return;
  const uint32_t t = s_nowMs - s_startMs;
  Row& r = s_rows[s_rowCount++];
  r.t = static_cast<uint16_t>(s_heatRows ? t / 1000 : t / 10);
  r.value100 = static_cast<int16_t>(value * 100.0);
  r.extra = extra;
}

double rowSeconds(const Row& r) { return s_heatRows ? r.t : r.t / 100.0; }

void writeFile() {
  if (s_rowCount == 0) return;
  File f = storage::openWrite(s_heatRows ? "/installtest_temperature.csv" : "/installtest_pressure.csv");
  if (!f) return;
  char line[260];
  snprintf(line, sizeof(line), "# Discreet %s new install test. %s: %s\n", config::kFirmwareVersion, phaseName(s_phase), s_message);
  storage::writeString(f, line);
  if (s_heatRows) {
    for (uint8_t i = 0; i < config::kInstallTempCount; i++) {
      snprintf(line, sizeof(line), "# %.0f C: %u s, went %.1f C past%s\n", static_cast<double>(config::kInstallTempsC[i]),
               static_cast<unsigned>(s_temps[i].seconds), s_temps[i].over10 / 10.0, s_temps[i].skipped ? " (skipped: already hotter)" : "");
      storage::writeString(f, line);
    }
  } else {
    snprintf(line, sizeof(line), "# highest %.2f bar, most power %u, %u valve clicks, %.2f bar left\n", s_topBar,
             static_cast<unsigned>(s_topPower), static_cast<unsigned>(s_clicks), s_emptyBar);
    storage::writeString(f, line);
    for (uint8_t i = 0; i < config::kInstallBarCount; i++) {
      if (s_held100[i]) snprintf(line, sizeof(line), "# %.0f bar: held at %.2f\n", config::kInstallBars[i], s_held100[i] / 100.0);
      else              snprintf(line, sizeof(line), "# %.0f bar: not passed\n", config::kInstallBars[i]);
      storage::writeString(f, line);
    }
  }
  storage::writeString(f, s_heatRows ? "seconds,temperatureC,targetC\n" : "seconds,pressureBar,pumpPower\n");
  for (uint16_t i = 0; i < s_rowCount; i++) {
    snprintf(line, sizeof(line), "%.2f,%.2f,%u\n", rowSeconds(s_rows[i]), s_rows[i].value100 / 100.0, static_cast<unsigned>(s_rows[i].extra));
    storage::writeString(f, line);
  }
  f.close();
}

// The stage, and how the parts before it went, as three digits.
void savePlace(Stage stage) {
  const char text[3] = {static_cast<char>('0' + static_cast<int>(stage)), static_cast<char>('0' + static_cast<int>(s_pressure)),
                        static_cast<char>('0' + static_cast<int>(s_valve))};
  storage::writeText(kPlaceFile, text, sizeof(text));
}
void forgetPlace() { if (storage::exists(kPlaceFile)) storage::remove(kPlaceFile); }

// ---------------------------------------------------------------- ending it
// The pump off, the valve back to normal, the boiler back to Maintenance's 30 C. The message is set first.
void finish(Phase how) {
  const bool hadPump = pumping(s_phase);
  if (hadPump) {
    pump::stop();
    valve::close();
  }
  // back to 30 C, even if someone chose a hot profile meanwhile
  if (!profile::isMaintenance(profile::activeName())) {
    profile::select(config::kMaintenanceName);
    temperature::useBrewDefault();
  }
  temperature::clearTestTarget();
  toPhase(how);
  writeFile();
  forgetPlace();
  if (how == Phase::kPassed) buzzer::play(s_warning[0] ? Beep::kLook : Beep::kInfo);
  if (how == Phase::kFailed) buzzer::play(Beep::kProblem);
  Serial.printf("[install test] %s: %s\n", phaseName(how), s_message);
}

// ---------------------------------------------------------------- pressure and valve
void climbTo(uint8_t step) {
  s_step = step;
  s_over = 0;
  toPhase(Phase::kClimb);
  s_bumpMs = s_nowMs;
  pump::runAt(s_power);
  char text[60];
  snprintf(text, sizeof(text), "Climbing to %.0f bar", config::kInstallBars[step]);
  say(text);
}

void pumpDone() {
  pump::stop();
  valve::close();
  toPhase(Phase::kSwitchOff);
  savePlace(Stage::kSwitchOff);
  buzzer::play(Beep::kLook);
  say("Pressure done. Now turn the brew switch off");
}

void click() {
  valve::release();
  toPhase(Phase::kRelease);
  say("Letting the pressure out: listen for the click");
}

// The steps are over (or it went as high as it can): the valve next, if its relay is fitted.
void pressureDone(Outcome how) {
  pump::stop();
  s_pressure = how;
  if (valve::fitted()) {
    s_clicks = 0;
    writeFile();                                      // before the click: a weak power supply can restart the machine on it
    savePlace(Stage::kValve);
    toPhase(Phase::kSaved);
  } else {
    s_valve = Outcome::kSkipped;
    pumpDone();
  }
}

void pressureFailed(const char* text) {
  s_pressure = Outcome::kFailed;
  say(text);
  finish(Phase::kFailed);
}

// The most power, and still short of the step.
void cannotClimb() {
  char text[200];
  if (s_topBar >= config::kInstallOpvBar) {
    snprintf(s_warning, sizeof(s_warning), "The pressure stops at %.1f bar, so you probably have a 9 bar OPV. Please check it: "
             "Discreet works best with a 12 bar OPV.", s_topBar);
    pressureDone(Outcome::kWarning);
    return;
  }
  snprintf(text, sizeof(text), "The pressure will not go past %.1f bar. Check the blind basket is locked in, look for leaks, "
           "check your OPV, and flush to clear any air.", s_topBar);
  pressureFailed(text);
}

void runClimb(double bar) {
  const double target = config::kInstallBars[s_step];
  s_over = bar >= target ? s_over + 1 : 0;
  if (s_over >= 2) {                                  // two in a row: one can be noise
    pump::stop();
    s_holdFromBar = bar;
    s_over = 0;                                       // from here: readings in a row that are still climbing
    toPhase(Phase::kHold);
    char text[60];
    snprintf(text, sizeof(text), "Holding %.0f bar", target);
    say(text);
    return;
  }
  const uint32_t inStep = s_nowMs - s_phaseMs;
  if (s_topBar < config::kInstallDryBar && inStep >= config::kInstallDryMs) {
    pressureFailed("No pressure. Check the water tank and the blind basket, flush until water comes out, and check the pressure sensor's wiring.");
    return;
  }
  if (inStep < config::kInstallStepMs) return;
  if (s_power < config::kInstallPowerMax) {
    if (s_bumpMs != s_phaseMs && s_nowMs - s_bumpMs < config::kInstallBumpMs) return;
    s_power = static_cast<uint8_t>(s_power + config::kInstallPowerStep);
    if (s_power > config::kInstallPowerMax) s_power = config::kInstallPowerMax;
    if (s_power > s_topPower) s_topPower = s_power;
    s_bumpMs = s_nowMs;
    pump::runAt(s_power);
  } else if (s_nowMs - s_bumpMs >= config::kInstallGiveUpMs && inStep >= config::kInstallStepMs) {
    cannotClimb();
  }
}

// The pump is off, so the pressure should stay where it is: not climbing (Skorch, 2026-12-24) and not falling.
void runHold(double bar) {
  s_over = bar - s_holdFromBar > config::kInstallRiseBar ? s_over + 1 : 0;
  if (s_over >= 2) {
    char text[200];
    snprintf(text, sizeof(text), "The pressure kept climbing after the pump was stopped, from %.1f to %.1f bar. Turn the brew switch off now, "
             "then check the dimmer and its wiring.", s_holdFromBar, bar);
    pressureFailed(text);
    return;
  }
  if (s_nowMs - s_phaseMs < config::kInstallHoldMs) return;
  if (s_holdFromBar - bar > config::kInstallLeakBar) {
    char text[160];
    snprintf(text, sizeof(text), "The pressure fell from %.1f to %.1f bar in 2 seconds. Something is leaking: check the hoses, "
             "the fittings and the blind basket.", s_holdFromBar, bar);
    pressureFailed(text);
    return;
  }
  s_held100[s_step] = static_cast<int16_t>(bar * 100.0 + 0.5);
  if (s_step + 1 < config::kInstallBarCount) climbTo(static_cast<uint8_t>(s_step + 1));
  else pressureDone(Outcome::kOk);
}

void runValve(double bar) {
  if (s_phase == Phase::kSaved) { click(); return; }  // a new pass, so the save does not shorten the first click
  if (s_phase == Phase::kRelease) {
    if (s_nowMs - s_phaseMs < config::kInstallReleaseMs) return;
    valve::close();                                   // open to the group again: the boiler empties
    toPhase(Phase::kReopen);
    return;
  }
  if (s_nowMs - s_phaseMs < config::kInstallReopenMs) return;
  s_clicks++;
  s_emptyBar = bar;
  if (s_clicks < config::kInstallMinClicks) { click(); return; }
  if (bar <= config::kInstallEmptyBar) {
    s_valve = Outcome::kOk;
    pumpDone();
  } else if (s_clicks < config::kInstallMaxClicks) {
    click();
  } else {
    char text[200];
    s_valve = Outcome::kFailed;
    snprintf(text, sizeof(text), "The pressure would not go: %.1f bar left after %u clicks. Check the relay's wiring and its jumper (H or L, "
             "as in Settings, Advanced). If no relay is fitted, switch it off there.", bar, static_cast<unsigned>(s_clicks));
    say(text);
    finish(Phase::kFailed);
  }
}

// ---------------------------------------------------------------- the heater
double targetC() { return config::kInstallTempsC[s_step]; }

void heatTo(uint8_t step) {
  s_step = step;
  s_insideMs = 0;
  s_reached = false;
  s_peakC = 0;
  toPhase(Phase::kHeat);
  temperature::setTestTarget(targetC());
  char text[60];
  snprintf(text, sizeof(text), "Heating to %.0f C", targetC());
  say(text);
}

// The next temperature the boiler has not already passed, or done.
void nextTemp(uint8_t from) {
  const double c = temperature::displayC();
  for (uint8_t i = from; i < config::kInstallTempCount; i++) {
    const bool last = i + 1 == config::kInstallTempCount;
    if (last || c <= config::kInstallTempsC[i] + config::kInstallBandC) { heatTo(i); return; }
    s_temps[i].skipped = true;
  }
  s_heater = Outcome::kOk;
  say(s_pressure == Outcome::kWarning ? "Finished, with something to check" : "All tests passed");
  finish(Phase::kPassed);
}

void startHeating() {
  writeFile();                                        // the pressure part, before its rows go
  savePlace(Stage::kHeater);
  startRows(true);
  s_lastAskMs = s_nowMs;
  nextTemp(0);
}

void heaterFailed(const char* text) {
  s_heater = Outcome::kFailed;
  say(text);
  finish(Phase::kFailed);
}

void tempDone() {
  TempResult& r = s_temps[s_step];
  const uint32_t s = (s_nowMs - s_phaseMs) / 1000;
  r.seconds = static_cast<uint16_t>(s ? s : 1);
  const double over = s_peakC - targetC();
  r.over10 = static_cast<int16_t>(over > 0 ? over * 10.0 : 0);
  nextTemp(static_cast<uint8_t>(s_step + 1));
}

void runHeat() {
  const double c = temperature::displayC();
  if (faults::isActive(FaultCode::kNoTemperature)) { heaterFailed("The temperature sensor stopped reading (E3). Check the thermocouple and its board."); return; }
  if (temperature::lockedOut()) {
    heaterFailed(faults::isActive(FaultCode::kOverTemperature) ? "Too hot (E6): the heater is locked off. Switch the machine off and check the heater relay (SSR)."
                                                               : "The heater is not heating (E7). Check the heater relay (SSR), its wiring, and the thermal fuse.");
    return;
  }
  addRow(c, static_cast<uint8_t>(targetC()));

  char text[200];
  const double t = targetC();
  if (c >= t) s_reached = true;
  if (c > s_peakC) s_peakC = c;
  if (c > t + config::kInstallRunawayC) {
    snprintf(text, sizeof(text), "The temperature ran past %.0f C to %.0f C. Switch the machine off at the wall and check the heater relay (SSR): "
             "it may be stuck on.", t, c);
    heaterFailed(text);
    return;
  }

  // It got there, peaked, and is coming back down with the heater off: the heater switches on and off (Skorch, 2026-12-23).
  if (s_reached && !temperature::heaterOn() && s_peakC <= t + config::kInstallMaxOverC && c <= s_peakC - config::kInstallFallC) { tempDone(); return; }

  // a calm boiler hardly goes over, so staying close passes too
  const bool inside = c >= t - config::kInstallBandC && c <= t + config::kInstallBandC;
  if (!inside) s_insideMs = 0;
  else if (s_insideMs == 0) s_insideMs = s_nowMs ? s_nowMs : 1;
  if (inside && s_nowMs - s_insideMs >= config::kInstallSettleMs) { tempDone(); return; }

  if (s_nowMs - s_phaseMs >= config::kInstallTempMs) {
    if (s_reached) snprintf(text, sizeof(text), "The temperature goes too far past %.0f C. Please check your PID values (Settings, PID). Not sure which to use? "
                            "Ask on the Discord.", t);
    else snprintf(text, sizeof(text), "The boiler did not get to %.0f C in 15 minutes. Check your PID values (Settings, PID), then the heater relay (SSR) "
                  "and its wiring. Not sure? Ask on the Discord.", t);
    heaterFailed(text);
  } else if (s_nowMs - s_lastAskMs >= config::kInstallUnwatchedMs) {
    say("Stopped: nobody was watching. Keep this page or the touchscreen open while it heats");
    finish(Phase::kStopped);
  }
}

// ---------------------------------------------------------------- the shot module's hooks
// Also taken while heating, so a brew switch turned on then does nothing (the pump is held off), and after a
// restart in the middle, when the brew switch is most likely still on.
bool wants() { return s_phase == Phase::kArmed || s_phase == Phase::kHeat || s_holdOff; }

void start(uint32_t nowMs) {
  s_nowMs = nowMs;
  if (s_phase != Phase::kArmed) return;
  savePlace(Stage::kPressure);
  pressure::setStuckCheck(false);                     // the test has its own cut (kInstallCutBar)
  valve::close();
  startRows(false);
  s_lastControlMs = nowMs;
  s_power = s_topPower = config::kInstallPower;
  s_topBar = 0;
  climbTo(0);
}

void run(uint32_t nowMs) {
  s_nowMs = nowMs;
  if (nowMs - s_lastControlMs < kControlMs) return;
  s_lastControlMs = nowMs;
  const double bar = pressure::bar();
  addRow(bar, pump::appliedPower());
  if (bar > s_topBar) s_topBar = bar;
  if (bar >= config::kInstallCutBar) {
    pressureFailed("The pressure went past 11.5 bar, so the pump was stopped. Check the dimmer's wiring and the pressure sensor.");
    return;
  }
  if (s_phase == Phase::kClimb)     runClimb(bar);
  else if (s_phase == Phase::kHold) runHold(bar);
  else                              runValve(bar);
}

void end() {
  pressure::setStuckCheck(true);
  s_holdOff = false;
  if (pumping(s_phase)) {
    say("Stopped: the brew switch went off too soon");
    finish(Phase::kStopped);
  } else if (s_phase == Phase::kSwitchOff) {
    startHeating();
  }
}

uint32_t maxMs() {
  return config::kInstallBarCount * (config::kInstallStepMs + config::kInstallHoldMs + config::kInstallGiveUpMs + 60000) + 60000;
}

// Nothing (more) for the pump to do: it is held off until the brew switch goes off.
bool finished() { return !pumping(s_phase); }

const shot::TestRunner kRunner = {wants, start, run, end, maxMs, finished};

// ---------------------------------------------------------------- the web side
WebServer* s_server = nullptr;

using web_reply::readBody;
using web_reply::sendError;
using web_reply::sendJson;
using web_reply::sendOk;

void handleGet() {
  s_lastAskMs = s_nowMs;
  JsonDocument doc;
  doc["phase"] = phaseName(s_phase);
  doc["running"] = running();
  doc["message"] = s_message;
  doc["warning"] = s_warning;
  doc["valveRelay"] = settings::active().valveRelay;
  doc["brewSwitchOn"] = shot::brewSwitchOn();
  doc["pressureBar"] = pressure::bar();
  doc["temperatureC"] = temperature::displayC();
  doc["pumpPower"] = pump::appliedPower();
  doc["step"] = s_step;
  doc["pressure"] = outcomeName(s_pressure);
  doc["valve"] = outcomeName(s_valve);
  doc["heater"] = outcomeName(s_heater);
  doc["topBar"] = s_topBar;
  JsonArray bars = doc["bars"].to<JsonArray>();
  for (double b : config::kInstallBars) bars.add(b);
  JsonArray held = doc["held"].to<JsonArray>();           // for each of them, the pressure after the hold (0 = not passed yet)
  for (int16_t h : s_held100) held.add(h / 100.0);
  JsonArray temps = doc["temps"].to<JsonArray>();
  for (uint8_t i = 0; i < config::kInstallTempCount; i++) {
    JsonObject o = temps.add<JsonObject>();
    o["c"] = config::kInstallTempsC[i];
    o["seconds"] = s_temps[i].seconds;
    o["overC"] = s_temps[i].over10 / 10.0;
    o["skipped"] = s_temps[i].skipped;
  }
  doc["graph"] = s_heatRows ? "temperature" : "pressure";
  doc["rowCount"] = s_rowCount;
  const long from = atol(s_server->arg("from").c_str());   // "" = 0
  JsonArray rows = doc["rows"].to<JsonArray>();
  for (long i = from < 0 ? 0 : from, n = 0; i < s_rowCount && n < kRowsPerRequest; i++, n++) {
    JsonArray r = rows.add<JsonArray>();
    r.add(rowSeconds(s_rows[i]));
    r.add(s_rows[i].value100 / 100.0);
    r.add(s_rows[i].extra);
  }
  sendJson(*s_server, 200, doc);
}

void clearResults() {
  s_message[0] = s_warning[0] = 0;
  s_pressure = s_valve = s_heater = Outcome::kNone;
  s_rowCount = 0;
  s_heatRows = false;
  s_step = 0;
  s_topBar = s_emptyBar = 0;
  s_topPower = s_clicks = 0;
  memset(s_temps, 0, sizeof(s_temps));
  memset(s_held100, 0, sizeof(s_held100));
}

void startTest() {
  if (running()) { sendError(*s_server, 409, "The test is already running"); return; }
  if (shot::brewSwitchOn()) { sendError(*s_server, 409, "Turn the brew switch off first"); return; }
  if (shot::otherTestWaiting(&kRunner)) { sendError(*s_server, 409, "Another test is waiting for the brew switch: stop it first"); return; }
  if (temperature::lockedOut()) { sendError(*s_server, 409, "The heater is locked off (E6 or E7). Switch the machine off and on, and see what it says"); return; }
  if (faults::isActive(FaultCode::kNoTemperature)) { sendError(*s_server, 409, "No temperature reading (E3). Check the thermocouple first"); return; }
  if (settings::active().pidOnly) { sendError(*s_server, 409, config::kTestNotInPidOnly); return; }
  const double c = temperature::displayC();
  if (c > config::kInstallMaxStartC) {
    char text[120];
    snprintf(text, sizeof(text), "The boiler is at %.0f C. Let it cool below %.0f C first: the pressure is tested with cold water", c, static_cast<double>(config::kInstallMaxStartC));
    sendError(*s_server, 409, text);
    return;
  }
  if (!s_rows) s_rows = new (std::nothrow) Row[config::kInstallRows];
  if (!s_rows) { sendError(*s_server, 500, "Not enough memory: switch the machine off and on, then try again"); return; }
  clearResults();
  shot::setFlushMode(false);
  temperature::steam(false);
  profile::select(config::kMaintenanceName);          // 30 C from here on, even after a power cut
  temperature::useBrewDefault();
  toPhase(Phase::kArmed);
  say("Test started. Now turn the brew switch on within 10 seconds, and leave it on");
  sendOk(*s_server);
}

void handlePost() {
  JsonDocument doc;
  if (!readBody(*s_server, doc)) return;
  const char* action = doc["action"] | "";
  if (strcmp(action, "start") == 0) { startTest(); return; }
  if (strcmp(action, "stop") == 0) {
    if (running()) {
      say("Stopped");
      finish(Phase::kStopped);
    }
  } else if (strcmp(action, "reset") == 0) {
    if (running()) { sendError(*s_server, 409, "Stop the test first"); return; }
    clearResults();
    toPhase(Phase::kIdle);
  } else {
    sendError(*s_server, 400, "Unknown action");
    return;
  }
  sendOk(*s_server);
}

}  // namespace

void begin(WebServer& server) {
  s_server = &server;
  server.on("/api/installtest", HTTP_GET, handleGet);
  server.on("/api/installtest", HTTP_POST, handlePost);
  shot::addTestRunner(&kRunner);
}

void afterRestart(Restart why) {
  char place[8] = "";
  size_t length = 0;
  if (!storage::exists(kPlaceFile)) return;
  const bool read = storage::readText(kPlaceFile, place, sizeof(place), &length) && length == 3;
  forgetPlace();
  if (!read || place[0] < '0' || place[0] > '3' || place[1] < '0' || place[1] > '4' || place[2] < '0' || place[2] > '4') return;
  const Stage stage = static_cast<Stage>(place[0] - '0');
  s_pressure = static_cast<Outcome>(place[1] - '0');
  s_valve = static_cast<Outcome>(place[2] - '0');
  s_holdOff = true;
  if (why == Restart::kSwitchedOn) {
    say("Stopped: the machine was switched off during the test");
    toPhase(Phase::kStopped);
    return;
  }
  if (stage == Stage::kPressure)    s_pressure = Outcome::kFailed;
  else if (stage == Stage::kValve)  s_valve = Outcome::kFailed;
  else if (stage == Stage::kHeater) s_heater = Outcome::kFailed;
  const char* part = stage == Stage::kPressure ? "pressure test" : stage == Stage::kHeater ? "heater test" : "valve test";
  if (why == Restart::kPowerDipped && stage == Stage::kValve) {
    say("The machine restarted when the 3-way valve clicked, because its power dipped. Check the power supply and its wiring, "
        "and the wiring to the relay and the valve.");
  } else if (why == Restart::kPowerDipped) {
    snprintf(s_message, sizeof(s_message), "The machine restarted during the %s, because its power dipped. Check the power supply and its wiring.", part);
  } else {
    snprintf(s_message, sizeof(s_message), "The machine restarted during the %s. Run the test again. If it happens again, ask on the Discord.", part);
  }
  toPhase(Phase::kFailed);
  Serial.printf("[install test] %s\n", s_message);
}

void update(uint32_t nowMs) {
  s_nowMs = nowMs;
  if (s_holdOff) {                                    // the brew switch was not on after all: nothing to hold
    if (s_holdSinceMs == 0) s_holdSinceMs = nowMs ? nowMs : 1;
    else if (!shot::brewSwitchOn() && nowMs - s_holdSinceMs >= 1000) s_holdOff = false;
  }
  if (s_phase == Phase::kHeat) {
    runHeat();
  } else if (s_phase == Phase::kArmed && nowMs - s_phaseMs >= config::kTestSwitchOnMs) {
    say(config::kTestForgotten);
    buzzer::play(Beep::kLook);
    finish(Phase::kStopped);
  }
}

}  // namespace install_test
