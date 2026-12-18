// loop_guard: the heater and the pump go off if the main loop freezes (Skorch, 2026-12-18; audit S1)
#include <Arduino.h>
#include <dimmable_light.h>
#include <stdio.h>
#include "config.h"
#include "loop_guard.h"
#include "pins.h"
#include "pump.h"
#include "temperature.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
namespace C = config;

static bool heaterPin() { return pinLevels()[pins::kHeaterSsr] == HIGH; }
// The loop running normally for ms: a pass every 5 ms, the heater on, the pump at 200
static void loopRuns(long ms) {
  for (long i = 0; i < ms; i++) {
    fakeNow() += 1;
    if (fakeNow() % 5 == 0) { loop_guard::alive(fakeNow()); digitalWrite(pins::kHeaterSsr, HIGH); pump::runAt(200); }
    if (fakeNow() % C::kLoopGuardCheckMs == 0) loop_guard::check(fakeNow());
  }
}
// The loop stuck for ms: only the guard's task runs
static bool loopStuck(long ms) {
  bool stepped = false;
  for (long i = 0; i < ms; i++) { fakeNow() += 1; if (fakeNow() % C::kLoopGuardCheckMs == 0) stepped |= loop_guard::check(fakeNow()); }
  return stepped;
}

int main() {
  fakeNow() = 100000; pump::begin();
  printf("Before setup has finished, the guard does nothing:\n");
  { digitalWrite(pins::kHeaterSsr, HIGH); CHECK(!loop_guard::check(fakeNow() + 60000) && heaterPin(), "not started: never steps in (setup can take several seconds)"); }

  loop_guard::begin();
  printf("A loop that keeps going is left alone:\n");
  { loopRuns(10000); CHECK(heaterPin() && DimHistory::last() == 200 && loop_guard::trips() == 0, "10 s of passes: heater and pump untouched"); }

  printf("A loop stuck for longer than %lu ms:\n", (unsigned long)C::kLoopStallMs);
  { const uint32_t stuckFrom = fakeNow();
    CHECK(!loopStuck(C::kLoopStallMs - 100) && heaterPin() && DimHistory::last() == 200, "a stall under 1 s is left alone (a normal web request)");
    loopStuck(100 + C::kLoopGuardCheckMs);
    CHECK(!heaterPin() && DimHistory::last() == 0 && loop_guard::trips() == 1, "over 1 s: heater relay and pump off");
    CHECK(fakeNow() - stuckFrom <= C::kLoopStallMs + C::kLoopGuardCheckMs + 5, "within one check of the 1 s");
    digitalWrite(pins::kHeaterSsr, HIGH);
    CHECK(loopStuck(C::kLoopGuardCheckMs) && !heaterPin(), "kept off while the loop stays stuck");
    loopStuck(20000);
    CHECK(!heaterPin() && DimHistory::last() == 0 && loop_guard::trips() == 1, "20 s more: still off, one step-in"); }

  printf("The loop carries on:\n");
  { loopRuns(1000); CHECK(heaterPin() && DimHistory::last() == 200, "it takes the heater and pump back as normal (no restart)");
    loopRuns(5000); CHECK(heaterPin() && loop_guard::trips() == 1, "and is left alone again");
    loopStuck(C::kLoopStallMs + 2 * C::kLoopGuardCheckMs); CHECK(loop_guard::trips() == 2 && !heaterPin(), "a second stall is caught too"); loopRuns(100); }

  printf("A pass that lands between the guard reading the clock and the check:\n");
  { loop_guard::alive(fakeNow() + 3); CHECK(!loop_guard::check(fakeNow()), "the loop's time just ahead of the guard's is not a stall");
    loopRuns(100); }

  printf(failures ? "%d CHECK(S) FAILED\n" : "all loop guard checks passed\n", failures);
  return failures ? 1 : 0;
}
