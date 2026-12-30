// The shot: from the brew switch going on to it going off. The switch is read through the dimmer's zero-cross pin (LOW = on).
//
//   HOLD            pump off while the scale is zeroed
//   PRE-INFUSION    gentle pressure for a set time
//   BLOOM           pump off, if a bloom time is set
//   EXTRACTION      full pressure until the shot is stopped
//   WEIGHT REACHED  pump off, then the valve relay lets the pressure out
//
// A pressure profile (profile.h) runs its own steps instead. Errors that end a shot: E1 no pressure, E2 too much at the start, E8 too long.
#pragma once

#include <stdint.h>

#include "types.h"

namespace shot {

// Sets up the brew switch input. Call before pump::begin(). From here the pump waits until the brew switch
// has been seen off once, so a machine that restarts with the switch on never starts pumping by itself.
void begin();

// A crash in the middle of a coffee: the pump stays on, at full power, until the brew switch goes off.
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
bool flushing();                  // this brew-switch-on is a flush. Flush mode coming on within kFlushLateMs of the switch makes it one

// A test can take over the brew switch: the first whose wants() is true when it goes on. Then run() is called every pass instead of the shot, and
// end() when the switch goes off. No scale, weight stop or E1; maxMs() replaces the 90 s limit. Once finished() is true the pump is held off.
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
bool otherTestWaiting(const TestRunner* mine);   // another test is armed (only one at a time)

// A shot in Maintenance: the water is only about 30 C, so the pump waits (HOLD) and the screens ask. Not for a flush or a test.
bool maintenanceAsk();
void continueInMaintenance();
void cancelInMaintenance();

// The water tank (tank.h): with little left the pump waits the same way. The question stays open when the switch goes off. Off and on again
// within 10 s also carries on, for a machine with no touchscreen.
void setWaterCheck(bool (*mustAsk)());
bool tankAsk();               // the question is open; a shot waits for it only while brewSwitchOn()
void continueAnyway();
void cancelForTank();

// Steam mode: the water is far too hot for coffee, so the brew switch does not start the pump until it has been off again. The valve relay keeps
// the group shut too, or the steam would come out there. FLUSH does start the pump. Not in PID only.
void setSteamCheck(bool (*steamIsOn)());
bool heldForSteam();

// The cup question (learning): once the brew switch goes off after a logged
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
