// ============================================================================
//  shot.h  -  the shot: from the brew switch going on to it going off
//
//  The brew switch is read through the dimmer's zero-cross pin (LOW means the
//  switch is on). While it is on, this module runs the shot:
//
//    HOLD          (load cell only) pump off while the scale is zeroed
//    PRE-INFUSION  gentle pressure for a set time
//    BLOOM         pump off pause (only if bloom time is set)
//    EXTRACTION    full pressure until the shot is stopped
//    WEIGHT REACHED  pump off, then the valve relay releases the pressure
//
//  That is "Classic". If a pressure profile is selected (profile.h) when the
//  shot starts, its steps run instead of PRE-INFUSION, BLOOM and EXTRACTION
//  (a pump-off step shows as BLOOM, a pumping step as EXTRACTION), and its own
//  stop weight is used; it can also leave the valve shut at the weight. HOLD,
//  the weight stop checks and the faults below work the same either way.
//
//  It also ends the shot itself, and raises the error, in three cases:
//    E1 no pressure, E2 pressure sensor fault, E8 shot has run too long.
//
//  The switch turning off puts everything back to idle.
// ============================================================================
#pragma once

#include <stdint.h>

#include "types.h"

namespace shot {

// Sets up the brew switch input. Call before pump::begin(). From here the pump waits until the brew switch
// has been seen off once, so a machine that restarts with the switch on never starts pumping by itself (V2.3.17).
void begin();

// A crash in the middle of a coffee: the pump stays on, at full power, until the brew switch goes off (E11).
void noteCoffee();                    // after every update(): remembers, through a crash, whether a coffee is running
bool coffeeCutOff(bool crashed);      // first thing in setup(): one was, and the crash cut it off

void update(uint32_t nowMs);          // every pass of the main loop, after scale::update()

ShotState state();
bool      brewSwitchOn();
uint32_t  shotSeconds();              // the shot timer. Stays at its last value between shots
uint32_t  shotNumber();               // goes up by 1 at each brew-switch-on (the shot the cup question is about)

// True while the pressure sensor reading is meaningful: switch on, past the
// first half second of the shot clock, and the valve not yet released.
bool pressureReadable();

// Flush mode: the brew switch just runs the pump (no scale, profile, weight stop,
// E1 or 90 s limit) until it is turned off. Not saved; a restart turns it off.
void setFlushMode(bool on);
bool flushMode();
bool flushing();                  // this brew-switch-on is a flush. Flush mode coming on within kFlushLateMs of the switch makes it one (V2.3.15)

// A test (the pump test, flow_lab.h; the OPV check, opv_check.h) can take over the
// brew switch. Up to kMaxTestRunners can be added; the first whose wants() is true when the brew switch goes on, that brew-switch-on is
// a test run: start() is called, then run() every pass instead of the shot (no scale
// hold, profile, weight stop or E1; E2 still stops it, unless the test turns it off), and end() when the brew switch
// goes off, after which the pump is stopped. The 90 s limit (E8) is replaced by the
// test's own limit, maxMs(): a sweep of several powers runs longer than a shot, with the
// pump resting between powers. Once finished() is true (the test has nothing left to run) the
// pump is held off and that limit no longer applies, so a brew switch left on after "All done"
// does not end in E8 (seen on the bench 2026-12-18).
struct TestRunner {
  bool (*wants)();
  void (*start)(uint32_t nowMs);
  void (*run)(uint32_t nowMs);
  void (*end)();
  uint32_t (*maxMs)();
  bool (*finished)();
};
constexpr uint8_t kMaxTestRunners = 3;
void addTestRunner(const TestRunner* runner);
bool testRunning();
bool otherTestWaiting(const TestRunner* mine);   // another test is armed (only one at a time, review 2026-12-20)

// A shot in Maintenance (profile.h, Skorch V2.4.0): the water is only about 30 C, so the pump waits
// (state HOLD) and the screen and web page ask. Continue starts the shot as normal. Cancel, or the
// brew switch going off, ends it: the pump stays off until the switch goes off and on again. Flush
// mode and the tests do not ask.
bool maintenanceAsk();
void continueInMaintenance();
void cancelInMaintenance();

// The water tank (tank.h, Skorch 2026-12-23): when little may be left, the pump waits the same way and the
// screens ask the user to look in the tank. The question stays open when the brew switch goes off (Skorch, V2.4.6:
// it went away before he could answer), until it is answered or the switch goes on again. Turning the switch
// off and on again within 10 s also carries on, so a machine with no touchscreen is never stuck. Flush mode and
// the tests do not ask.
void setWaterCheck(bool (*mustAsk)());
bool tankAsk();               // the question is open; a shot waits for it only while brewSwitchOn()
void continueAnyway();
void cancelForTank();

// Steam mode (Skorch, 2026-12-27): the water is far too hot for coffee, so the brew switch going on while
// steam is on does not start the pump: two short beeps, and nothing more until the switch has been off,
// also when steam mode ends in between. The valve relay, if it is fitted, keeps the group valve shut as well, or
// the switch would let the steam out through the group. FLUSH does start the pump. A shot that is already running when STEAM is
// tapped runs on. Not in PID only: there the switch works the pump by itself.
void setSteamCheck(bool (*steamIsOn)());
bool heldForSteam();

// The cup question (learning, Skorch 2026-12-21): once the brew switch goes off after a logged
// shot (LOG SHOTS on) with no scale to weigh it (at least 5 s of pumping, no error), the screen and the web
// page ask what the cup weighed. While learning, predicted weight does not stop the shot. Pending until answered or skipped, or the next shot starts.
bool   tuneAskPending();
double tuneAskTargetG();      // the weight predicted for that shot (what the cup is compared with)
void   clearTuneAsk();

// While a shot follows a pressure profile (profile.h): which step is running
// (1-based; 0 when there is no profile shot), how many steps there are, and the
// target pressure right now (0 while the pump is off).
bool     usingProfile();
uint8_t  profileStep();
uint8_t  profileStepCount();
double   profileTargetBar();

}  // namespace shot
