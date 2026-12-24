// The beeper (buzzer.h): 2 long = something is wrong, 2 short = look at the screen, 1 short = just so you know (Skorch, 2026-12-23).
#include <stdio.h>
#include <Arduino.h>
#include <vector>
#include "buzzer.h"
#include "config.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
using namespace buzzer;
namespace C = config;
typedef std::vector<uint32_t> Times;

// Runs update() every stepMs for runMs. Returns how long each sound was, and each silence between them.
struct Heard { Times on, off; };
static Heard run(uint32_t runMs, uint32_t stepMs = 1) {
  const size_t from = edges().size(); const uint32_t startAt = fakeNow();
  while (static_cast<uint32_t>(fakeNow() - startAt) < runMs) { update(); fakeNow() += stepMs; }
  Heard h; bool any = false; uint32_t last = 0;
  for (size_t i = from; i < edges().size(); i++) {
    const uint32_t t = edges()[i].t;
    if (edges()[i].level == 1) { if (any) h.off.push_back(t - last); any = true; } else if (any) h.on.push_back(t - last);
    last = t; }
  return h; }
static const Times kOneShort = {C::kBeepShortMs}, kTwoShort = {C::kBeepShortMs, C::kBeepShortMs}, kTwoLong = {C::kBeepLongMs, C::kBeepLongMs};
static Times join(const Times& a, const Times& b) { Times r = a; r.insert(r.end(), b.begin(), b.end()); return r; }
static Times heard(Beep b) { silence(); fakeNow() += 2000; play(b); return run(6000).on; }

int main() {
  begin();

  printf("Which event makes which beep:\n");
  for (uint8_t n = 1; n <= kHighestFaultCode; n++) CHECK(heard(beepFor(static_cast<FaultCode>(n))) == kTwoLong, "every error: two long, whatever its number");
  for (uint8_t n = 1; n <= 9; n++) CHECK(heard(beepFor(static_cast<HeadsUpCode>(n))) == kTwoShort, "every heads-up: two short");
  for (GoodNews g : {GoodNews::kSdCardFound, GoodNews::kWifiConnected, GoodNews::kBluetoothScaleConnected, GoodNews::kSteamReady}) CHECK(heard(beepFor(g)) == kOneShort, "good news: one short");
  CHECK(heard(beepFor(GoodNews::kMaintenanceAsk)) == kTwoShort && heard(beepFor(GoodNews::kTankAsk)) == kTwoShort, "the pump is waiting for an answer: two short, look at the screen");
  CHECK(C::kBeepLongMs >= 4 * C::kBeepShortMs, "long and short can't be mixed up");
  { silence(); fakeNow() += 2000; play(Beep::kProblem); auto h = run(5000); CHECK(h.off.size() == 1 && h.off[0] == C::kBeepGapMs && !isBusy(), "the gap is exact, and then it is over");
    CHECK(run(30000).on.empty(), "nothing repeats"); }
  { play(Beep::kLook); auto h = run(4000, 7); CHECK(h.on.size() == 2 && h.on[0] >= C::kBeepShortMs && h.on[0] < C::kBeepShortMs + 8, "still right on a slow, uneven loop (7 ms)"); }

  printf("More than one at a time:\n");
  { silence(); fakeNow() += 2000; play(Beep::kLook); run(100); CHECK(isBusy(), "two short has started");
    play(Beep::kProblem); const uint32_t t0 = fakeNow(); update();
    CHECK(edges().back().level == 1 && edges().back().t == t0, "something wrong cuts in at once");
    edges().clear(); edges().push_back({t0, 1}); Heard h; { const uint32_t startAt = fakeNow(); while (fakeNow() - startAt < 8000) { update(); fakeNow() += 1; } }
    uint32_t last = 0; for (auto& e : edges()) { if (e.level == 0) h.on.push_back(e.t - last); last = e.t; }
    CHECK(h.on == join(kTwoLong, kTwoShort), "two long, then the one it cut off plays again in full"); CHECK(!isBusy(), "everything finished"); }
  { silence(); fakeNow() += 2000; play(Beep::kInfo); play(Beep::kLook); play(Beep::kProblem);
    auto h = run(20000); CHECK(h.on == join(kTwoLong, join(kTwoShort, kOneShort)), "all three waiting: the most serious first");
    CHECK(h.off.size() == 4 && h.off[1] >= C::kBeepQuietMs && h.off[3] >= C::kBeepQuietMs, "kept apart by a quiet gap"); }
  { silence(); fakeNow() += 2000; for (int i = 0; i < 6; i++) play(Beep::kInfo); CHECK(run(10000).on == kOneShort, "six things to know at once: still one beep"); }
  { silence(); fakeNow() += 2000; play(Beep::kProblem); run(100); play(Beep::kProblem); CHECK(run(10000).on.size() <= 2, "a second error during the beep does not start it again"); }
  { silence(); fakeNow() += 2000; play(Beep::kProblem); run(100); silence(); CHECK(!isBusy() && edges().back().level == 0, "silence stops the sound and clears everything"); }
  { silence(); fakeNow() = 0xFFFFFFFFu - 500; begin(); play(Beep::kProblem); CHECK(run(20000).on == kTwoLong, "a beep across the 49 day clock wrap"); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "\nAll buzzer checks passed\n", failures);
  return failures ? 1 : 0;
}
