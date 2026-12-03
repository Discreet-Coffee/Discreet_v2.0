#include <stdio.h>
#include <Arduino.h>
#include <string>
#include <vector>
#include "buzzer.h"
#include "config.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
using namespace buzzer;
namespace C = config;

struct Seg { bool on; uint32_t ms; };
// Runs update() every stepMs from the current clock for runMs, returns the on/off segments seen at the pin
static std::vector<Seg> run(uint32_t runMs, uint32_t stepMs = 1, bool keepEdges = false) {
  if (!keepEdges) edges().clear(); std::vector<Seg> segs; uint32_t startAt = fakeNow(); bool level = false; uint32_t last = fakeNow(); bool first = true;
  size_t seen = 0;
  while (static_cast<uint32_t>(fakeNow() - startAt) < runMs) {
    update();
    for (; seen < edges().size(); seen++) {
      bool nl = edges()[seen].level == 1; uint32_t t = edges()[seen].t;
      if (!first || nl) { if (!first) segs.push_back({level, t - last}); else first = false; level = nl; last = t; }
    }
    fakeNow() += stepMs;
  }
  return segs;
}
// keep only the sound segments, as lengths
static std::vector<uint32_t> sounds(const std::vector<Seg>& s) { std::vector<uint32_t> v; for (auto& g : s) if (g.on) v.push_back(g.ms); return v; }
static std::vector<uint32_t> silences(const std::vector<Seg>& s) { std::vector<uint32_t> v; for (auto& g : s) if (!g.on) v.push_back(g.ms); return v; }

static std::vector<BeepStep> pat(BeepRequest r) { BeepStep st[kMaxBeepSteps]; size_t n = patternFor(r, st, kMaxBeepSteps); return std::vector<BeepStep>(st, st + n); }

int main() {
  begin();

  printf("Pattern shapes (checked against the beep document):\n");
  { auto p = pat(beepFor(FaultCode::kNoPressure));          // E1 = long, long, 1 short
    CHECK(p.size() == 5 && p[0].on && p[0].durationMs == C::kBeepLongMs && !p[1].on && p[1].durationMs == C::kBeepErrorLongGapMs &&
          p[2].on && p[2].durationMs == C::kBeepLongMs && !p[3].on && p[3].durationMs == C::kBeepErrorPauseMs && p[4].on && p[4].durationMs == C::kBeepShortMs, "E1 is long, long, short"); }
  { auto p = pat(beepFor(FaultCode::kNoTemperature));       // E3 = long, long, 3 short
    int shortsCount = 0, longsCount = 0; for (auto& s : p) if (s.on) { if (s.durationMs == C::kBeepLongMs) longsCount++; else shortsCount++; }
    CHECK(longsCount == 2 && shortsCount == 3 && p[0].durationMs == C::kBeepLongMs, "E3 is two long then three short"); }
  { auto p = pat(beepFor(HeadsUpCode::kBluetoothScaleLost)); // H1 = short, then long
    CHECK(p.size() == 3 && p[0].on && p[0].durationMs == C::kBeepShortMs && !p[1].on && p[1].durationMs == C::kBeepHeadsUpPauseMs && p[2].on && p[2].durationMs == C::kBeepLongMs, "H1 is one short then one long"); }
  { auto p = pat(beepFor(GoodNews::kSteamReady));            // 4 short, nothing long
    int n = 0; for (auto& s : p) if (s.on) { CHECK(s.durationMs == C::kBeepShortMs, "good news has only short beeps"); n++; }
    CHECK(n == 4 && p.size() == 7, "steam ready is four short beeps"); }
  CHECK((int)GoodNews::kSdCardFound == 1 && (int)GoodNews::kWifiConnected == 2 && (int)GoodNews::kBluetoothScaleConnected == 3 && (int)GoodNews::kSteamReady == 4,
        "good news numbers: 1 SD, 2 Wi-Fi, 3 Bluetooth scale, 4 steam");
  for (uint8_t n = 1; n <= 9; n++) {                          // every error, heads-up and good news count
    for (int k = 0; k < 3; k++) { BeepRequest r = {(BeepKind)k, n}; auto p = pat(r);
      int shortsCount = 0, longsCount = 0; for (auto& s : p) if (s.on) { if (s.durationMs == C::kBeepLongMs) longsCount++; else shortsCount++; }
      int wantLong = k == 2 ? 2 : (k == 1 ? 1 : 0);
      CHECK(shortsCount == n && longsCount == wantLong, "short and long counts for every code");
      if (k == 2) CHECK(p.front().durationMs == C::kBeepLongMs && p.back().durationMs == C::kBeepShortMs, "errors start long and end short");
      if (k == 1) CHECK(p.back().durationMs == C::kBeepLongMs, "heads-ups end with the long beep"); } }
  { BeepStep st[kMaxBeepSteps]; CHECK(patternFor({BeepKind::kError, 0}, st, kMaxBeepSteps) == 0 && patternFor({BeepKind::kError, 11}, st, kMaxBeepSteps) == 0 && patternFor({BeepKind::kError, 10}, st, kMaxBeepSteps) == 23, "codes 0 and 11 are refused; E10 is 2 long + 10 short (23 steps with the gaps)");
    CHECK(patternFor({BeepKind::kError, 9}, st, 5) == 0, "too small an array is refused");
    CHECK(pat(beepFor(FaultCode::kUpdateFailed)).size() == 21, "error 9 is 21 steps"); }

  printf("Playing in real time:\n");
  { fakeNow() = 1000; play(beepFor(FaultCode::kNoTemperature)); auto s = run(8000);
    auto snd = sounds(s); std::vector<uint32_t> want = {C::kBeepLongMs, C::kBeepLongMs, C::kBeepShortMs, C::kBeepShortMs, C::kBeepShortMs};
    CHECK(snd == want, "E3 sounds long, long, short, short, short with exact lengths");
    auto sil = silences(s); CHECK(sil.size() == 4 && sil[0] == C::kBeepErrorLongGapMs && sil[1] == C::kBeepErrorPauseMs && sil[2] == C::kBeepGapMs && sil[3] == C::kBeepGapMs, "gaps are exact");
    CHECK(!isBusy(), "finished"); }
  { play(beepFor(HeadsUpCode::kBluetoothScaleLost)); auto s = run(4000, 7);   // a slow, uneven main loop (7 ms)
    auto snd = sounds(s); CHECK(snd.size() == 2 && snd[0] >= C::kBeepShortMs && snd[0] < C::kBeepShortMs + 8 && snd[1] >= C::kBeepLongMs && snd[1] < C::kBeepLongMs + 8, "H1 still right on a 7 ms loop"); }
  { play(beepFor(GoodNews::kSdCardFound)); auto s = run(2000); auto snd = sounds(s); CHECK(snd.size() == 1 && snd[0] == C::kBeepShortMs, "one short beep for the SD card"); }

  printf("Queue behaviour:\n");
  { play(beepFor(GoodNews::kSteamReady)); run(300);                 // a good news beep is sounding
    CHECK(isBusy(), "good news started");
    edges().clear(); play(beepFor(FaultCode::kNoPressure));
    uint32_t t0 = fakeNow(); update();
    CHECK(edges().back().level == 1 && edges().back().t == t0 && isBusy(), "an error cuts in at once");
    auto s = run(12000, 1, true); auto snd = sounds(s);
    // the error (long long short) first, then the cut off good news replays in full (4 short)
    std::vector<uint32_t> want = {C::kBeepLongMs, C::kBeepLongMs, C::kBeepShortMs, C::kBeepShortMs, C::kBeepShortMs, C::kBeepShortMs, C::kBeepShortMs};
    CHECK(snd == want, "error (long, long, short) then the interrupted beep plays again in full (4 short)");
    // after the cut-in, the pin went low then error's first long beep started: the recorded segments begin with the error
    CHECK(!isBusy(), "everything finished"); }
  { silence(); fakeNow() += 2000; play(beepFor(GoodNews::kWifiConnected)); play(beepFor(HeadsUpCode::kSettingsReset)); play(beepFor(FaultCode::kOverTemperature));
    auto s = run(30000); auto snd = sounds(s);
    // order check: first sound is a long (the error), the heads-up (6 short then long) comes before the good news (2 short)
    CHECK(snd.size() == (2 + 6) + (6 + 1) + 2, "all three played in full");
    CHECK(snd[0] == C::kBeepLongMs && snd[1] == C::kBeepLongMs, "error first");
    CHECK(snd[8 + 6] == C::kBeepLongMs, "then the heads-up ends with its long beep before any good news");
    for (size_t i = 15; i < snd.size(); i++) CHECK(snd[i] == C::kBeepShortMs, "good news last"); }
  { silence(); for (int i = 0; i < 6; i++) play(beepFor(GoodNews::kSteamReady));
    auto s = run(20000); CHECK(sounds(s).size() == 4, "the same request sent six times plays once"); }
  { silence(); fakeNow() += 2000; play(beepFor(GoodNews::kSdCardFound)); update();   // 1 sounding
    play(beepFor(GoodNews::kBluetoothScaleConnected)); play(beepFor(GoodNews::kSteamReady)); play(beepFor(GoodNews::kWifiConnected)); play(beepFor(HeadsUpCode::kScaleFailedZeroCheck));
    play(beepFor(HeadsUpCode::kScaleNotBelievable));                                      // queue (4) now full with 3 good + heads-up... then heads-up bumps a good one
    auto s = run(60000); auto snd = sounds(s);
    // current(1) + queue capacity 4: heads-ups outrank good news so they stay; the last good news is dropped when room is needed
    int headsUps = 0; for (size_t i = 0; i < snd.size(); i++) if (snd[i] == C::kBeepLongMs) headsUps++;
    CHECK(headsUps == 2, "both heads-ups were kept when the queue was full");
    CHECK(!isBusy(), "queue drained"); }
  { silence(); fakeNow() += 2000; play(beepFor(FaultCode::kNoPressure)); update(); run(100);
    silence(); CHECK(!isBusy() && edges().back().level == 0, "silence stops the sound and clears everything"); }

  printf("Spacing and clock wrap:\n");
  { silence(); fakeNow() += 2000; play(beepFor(GoodNews::kSdCardFound)); play(beepFor(GoodNews::kBluetoothScaleConnected));
    auto s = run(10000); auto sil = silences(s);
    bool found = false; for (auto v : sil) if (v >= C::kBeepErrorPauseMs && v < C::kBeepErrorPauseMs + 3) found = true;
    CHECK(found, "two separate beeps are kept apart by a quiet gap"); }
  { silence(); fakeNow() = 0xFFFFFFFFu - 500; begin(); play(beepFor(FaultCode::kHeaterNotHeating)); auto s = run(20000); auto snd = sounds(s);
    CHECK(snd.size() == 2 + 7 && snd[0] == C::kBeepLongMs, "a beep that spans the 49 day clock wrap plays correctly"); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "\nAll buzzer checks passed\n", failures);
  return failures ? 1 : 0;
}
