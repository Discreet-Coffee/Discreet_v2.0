// Steaming (Skorch, 2026-12-27): temperature.cpp and steam_watch.cpp on a pretend boiler with a steam valve, and on his own recording.
#include <Arduino.h>
#include <PID_v1.h>
#include <max6675.h>
#include <fstream>
#include <string>
#include <vector>
#include "buzzer.h"
#include "config.h"
#include "faults.h"
#include "pins.h"
#include "pretend_boiler.h"
#include "settings.h"
#include "steam_watch.h"
#include "temperature.h"
namespace settings { void fakeSave(const Settings&); Settings& fakeActive(); }
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
static PretendBoiler b;
static SteamState state() { return steam_watch::state(); }
static bool heater() { return pinLevels()[pins::kHeaterSsr] == HIGH; }
static void tick() { ThermoFake::value() = b.step(heater()); fakeNow() += 250; temperature::update(fakeNow()); }
static void wait(double seconds) { for (int i = 0; i < seconds * 4; i++) tick(); }
static double until(SteamState s, double most) { for (int i = 0; i < most * 4; i++) { if (state() == s) return i / 4.0; tick(); } return state() == s ? most : -1; }
static int said(GoodNews g) { AlertEvent ev[config::kAlertHistoryLength]; const uint8_t k = faults::recentEvents(ev, config::kAlertHistoryLength); int n = 0; for (uint8_t i = 0; i < k; i++) n += ev[i].kind == BeepKind::kGoodNews && ev[i].number == static_cast<uint8_t>(g); return n; }
static void powerOn(const PretendBoiler::Numbers& n, double shownC = 90) { settings::load(); faults::begin(); buzzer::silence(); PidFake::forced() = -1; PidFake::gain() = 75; b.begin(n, shownC + 8); fakeNow() += 60000; temperature::begin(); wait(30); }
static void readyToSteam(const PretendBoiler::Numbers& n) { powerOn(n); temperature::steam(true); until(SteamState::kReady, 120); }

int main(int argc, char** argv) {
  fakeNow() = 5000000; buzzer::begin();
  printf("From STEAM to brew, on three pretend boilers:\n");
  for (int i = 0; i < 3; i++) { powerOn(PretendBoiler::set(i)); CHECK(state() == SteamState::kOff && !said(GoodNews::kSteamReady), "brewing: nothing to say");
    temperature::steam(true); CHECK(state() == SteamState::kHeating && temperature::targetDisplayC() == 135, "STEAM: on the way up");
    const double t = until(SteamState::kReady, 120); CHECK(t > 15 && t < 70 && temperature::displayC() > 130 && said(GoodNews::kSteamReady) == 1, "ready at 5 C under the steam temperature: one beep");
    wait(60); CHECK(state() == SteamState::kReady && temperature::steamMode() && said(GoodNews::kSteamReady) == 1, "a minute at steam heat with the valve shut: still ready, however hard the heater works, and no second beep");
    b.valveOpen = true; wait(4); b.valveOpen = false; wait(45); CHECK(temperature::steamMode() && state() == SteamState::kReady && !said(GoodNews::kSteamFinished), "a purge of 4 s finishes nothing");
    b.valveOpen = true; const double n = until(SteamState::kSteaming, 30); CHECK(n >= 0 && n < 25, "the valve open: noticed within 25 s"); wait(40 - n); CHECK(state() == SteamState::kSteaming && temperature::steamMode() && temperature::targetDisplayC() == 135, "and steam stays on for the whole jug");
    b.valveOpen = false; const double s = until(SteamState::kFinished, 40); CHECK(s >= 0 && s < 30, "shut again: noticed within 30 s");
    CHECK(!temperature::steamMode() && temperature::targetDisplayC() == 90 && said(GoodNews::kSteamFinished) == 1 && beepFor(GoodNews::kSteamFinished) == Beep::kLook, "back to brew by itself, and two short beeps");
    wait(1); CHECK(!heater() && state() == SteamState::kFinished, "the heater is off, and it says finished until somebody has seen it"); wait(120); CHECK(state() == SteamState::kFinished && said(GoodNews::kSteamFinished) == 1, "once");
    steam_watch::dismiss(); CHECK(state() == SteamState::kOff, "seen"); }

  printf("Again, and the ways out:\n");
  { const PretendBoiler::Numbers& n = PretendBoiler::set(0); readyToSteam(n); b.valveOpen = true; wait(35); b.valveOpen = false; until(SteamState::kFinished, 40); wait(10);
    temperature::steam(true); CHECK(state() == SteamState::kHeating, "STEAM again, straight away"); until(SteamState::kReady, 60); CHECK(said(GoodNews::kSteamReady) == 2, "it beeps again when it is ready"); wait(15); CHECK(state() == SteamState::kReady, "and waits");
    b.valveOpen = true; wait(35); b.valveOpen = false; CHECK(until(SteamState::kFinished, 40) >= 0 && said(GoodNews::kSteamFinished) == 2, "the second jug is noticed too");
    temperature::steam(false); CHECK(state() == SteamState::kOff, "CLOSE on the finished message");
    readyToSteam(n); temperature::steam(false); CHECK(state() == SteamState::kOff && temperature::targetDisplayC() == 90, "CLOSE while steam is on: brew"); wait(60); CHECK(!said(GoodNews::kSteamFinished) && !said(GoodNews::kSteamTimedOut), "and nothing more is said");
    readyToSteam(n); b.valveOpen = true; wait(30); CHECK(state() == SteamState::kSteaming, "steaming"); temperature::steam(false); wait(30); CHECK(state() == SteamState::kOff && !said(GoodNews::kSteamFinished), "CLOSE in the middle of a jug: nothing finishes later");
    readyToSteam(n); steam_watch::dismiss(); CHECK(state() == SteamState::kReady, "dismiss() only takes away a message, never steam mode");
    settings::fakeSave(settings::fakeActive()); wait(1); CHECK(state() == SteamState::kOff && !temperature::steamMode(), "saved settings end steam mode, as before"); }

  printf("Nobody steams:\n");
  { readyToSteam(PretendBoiler::set(1)); wait(config::kSteamIdleMs / 1000 - 5); CHECK(temperature::steamMode() && state() == SteamState::kReady && !said(GoodNews::kSteamFinished), "9 min 55 s at steam heat: still on");
    wait(10); CHECK(state() == SteamState::kTimedOut && !temperature::steamMode() && temperature::targetDisplayC() == 90 && said(GoodNews::kSteamTimedOut) == 1 && beepFor(GoodNews::kSteamTimedOut) == Beep::kInfo, "10 min: back to brew, one short beep");
    readyToSteam(PretendBoiler::set(1)); wait(400); b.valveOpen = true; wait(5); b.valveOpen = false; wait(300); CHECK(temperature::steamMode(), "the ten minutes start again when somebody uses it");
    steam_watch::begin(); steam_watch::start(); bool open = false; double s = 0; for (; s < 700 && state() != SteamState::kTimedOut; s += 0.25) { fakeNow() += 250; steam_watch::update(143, 143, true, fakeNow()); open = open || state() == SteamState::kSteaming; }
    CHECK(open && state() == SteamState::kTimedOut && s < 640, "even if it takes the valve for open all the time (the heater on, and no degree hotter), steam does not stay on for ever"); }

  printf("STEAM arrives in the middle of a pass of the loop, so a little later than the time that pass goes by:\n");
  { powerOn(PretendBoiler::set(0)); fakeNow() += 300; temperature::steam(true); fakeNow() -= 300; tick(); CHECK(state() == SteamState::kHeating && temperature::steamMode() && !said(GoodNews::kSteamTimedOut), "that is not ten minutes with nobody steaming"); }

  printf("It shoots up while the valve is open (shut, or the boiler is nearly empty):\n");
  { readyToSteam(PretendBoiler::set(0)); b.valveOpen = true; until(SteamState::kSteaming, 30); wait(20); CHECK(state() == SteamState::kSteaming, "steaming"); double c = ThermoFake::value(); int i = 0;
    for (; i < 80 && state() == SteamState::kSteaming; i++) { c += 0.5; ThermoFake::value() = c; fakeNow() += 250; temperature::update(fakeNow()); }
    printf("  [debug] ended at %.2f C (target 143), state %d, E6 %d\n", c, (int)state(), faults::isActive(FaultCode::kOverTemperature));
    CHECK(state() == SteamState::kFinished && c < 151 && !temperature::steamMode() && !faults::isActive(FaultCode::kOverTemperature), "the heater is off within a few degrees, long before the 170 C limit"); }

  printf("Other heaters, and a bad reading:\n");
  { PretendBoiler::Numbers n = PretendBoiler::set(0); n.heat *= 0.7; readyToSteam(n); const double weak = steam_watch::heaterStrength(); n.heat /= 0.7; readyToSteam(n); const double his = steam_watch::heaterStrength(); n.heat *= 1.3; readyToSteam(n); const double strong = steam_watch::heaterStrength();
    printf("  [debug] strength learned: weak %.2f, his %.2f, strong %.2f\n", weak, his, strong); CHECK(weak < 0.85 * his && strong > 1.15 * his && his > 0.8 && his < 1.2, "it learns how strong the heater is on the way up");
    readyToSteam(PretendBoiler::set(0)); for (int i = 0; i < 20; i++) { ThermoFake::value() = NAN; fakeNow() += 250; temperature::update(fakeNow()); } wait(40); CHECK(temperature::steamMode() && state() == SteamState::kReady && !said(GoodNews::kSteamFinished), "5 s without a reading (E3): it starts looking afresh, and takes nothing for steaming"); }

  printf("Skorch's own steaming, 22 December 2026 (a reading about every 2.2 s):\n");
  { std::ifstream f(std::string(argc > 1 ? argv[1] : "data") + "/steaming_2026-12-22.csv"); std::string l; struct Row { double t, shown; int heater, steam; }; std::vector<Row> r;
    while (std::getline(f, l)) { int h, m, s, st, on; double c, g; if (sscanf(l.c_str(), "%d:%d:%d,%d,%lf,%lf,%d", &h, &m, &s, &st, &c, &g, &on) == 7) r.push_back({h * 3600.0 + m * 60 + s, c, on, st}); }
    CHECK(r.size() > 60, "the recording is there"); steam_watch::begin(); double tapped = -1, ready = -1, noticed = -1, brew = -1, finished = -1, milk = 0, after = 0; int nm = 0; size_t k = 0;
    for (double t = r.empty() ? 1 : r[0].t; !r.empty() && t < r.back().t; t += 0.25) { while (k + 1 < r.size() && r[k + 1].t <= t) k++; const double part = (t - r[k].t) / (r[k + 1].t - r[k].t), c = round((r[k].shown + part * (r[k + 1].shown - r[k].shown)) * 4) / 4;
      fakeNow() += 250; if (r[k].steam && tapped < 0) { tapped = t; steam_watch::start(); } if (!r[k].steam && tapped >= 0 && brew < 0) brew = t;     // (he tapped BREW; the watch is left on, to see what it makes of the end)
      steam_watch::update(c + 8, 143, r[k].heater, fakeNow()); const SteamState s = state(); if (s == SteamState::kReady && ready < 0) ready = t; if (s == SteamState::kSteaming && noticed < 0) noticed = t; if (s == SteamState::kFinished && finished < 0) finished = t;
      if (tapped >= 0 && t >= tapped + 78 && t < tapped + 93) { milk += steam_watch::missingHeat(); nm++; } if (brew >= 0 && t < brew + 11) after = steam_watch::missingHeat(); }
    printf("  [debug] ready %.0f s after STEAM, steaming noticed at %.0f s, BREW at %.0f s, finished at %.0f s; missing heat %.2f while steaming, %.2f ten seconds after\n", ready - tapped, noticed - tapped, brew - tapped, finished - tapped, milk / (nm ? nm : 1), after);
    CHECK(ready - tapped > 25 && ready - tapped < 45, "ready where it was"); CHECK(noticed > ready && noticed < tapped + 75, "his steaming is noticed"); CHECK(brew > 0 && (finished < 0 || finished > brew), "steam is never taken away while he steams");
    CHECK(milk / (nm ? nm : 1) > 0.8 && after < 0.45, "and the missing heat is gone ten seconds after he stopped"); CHECK(finished > brew && finished < brew + 25, "so it would have finished by itself"); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All steaming checks passed\n", failures); return failures ? 1 : 0;
}
