// Steaming (Skorch, 2026-12-27): temperature.cpp and steam_watch.cpp on a pretend boiler with a steam valve, and on his own recordings.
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
namespace C = config;
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
static PretendBoiler b;
static double hottest = 0;
static SteamState state() { return steam_watch::state(); }
static bool heater() { return pinLevels()[pins::kHeaterSsr] == HIGH; }
static void tick() { ThermoFake::value() = b.step(heater()); hottest = fmax(hottest, ThermoFake::value()); analogValues()[pins::kPressureSensor] = b.counts(); fakeNow() += 250; temperature::update(fakeNow()); }
static void wait(double seconds) { for (int i = 0; i < seconds * 4; i++) tick(); }
static double until(SteamState s, double most) { for (int i = 0; i < most * 4; i++) { if (state() == s) return i / 4.0; tick(); } return state() == s ? most : -1; }
static int said(GoodNews g) { AlertEvent ev[C::kAlertHistoryLength]; const uint8_t k = faults::recentEvents(ev, C::kAlertHistoryLength); int n = 0; for (uint8_t i = 0; i < k; i++) n += ev[i].kind == BeepKind::kGoodNews && ev[i].number == static_cast<uint8_t>(g); return n; }
static void powerOn(const PretendBoiler::Numbers& n, double shownC = 90, bool pidOnly = false) { settings::load(); settings::fakeActive().pidOnly = pidOnly; faults::begin(); buzzer::silence(); PidFake::forced() = -1; PidFake::gain() = 75; b.begin(n, shownC + 8); fakeNow() += 60000; temperature::begin(); wait(30); hottest = 0; }
static void readyToSteam(const PretendBoiler::Numbers& n, bool pidOnly = false) { powerOn(n, 90, pidOnly); temperature::steam(true); until(SteamState::kReady, 120); }

struct Row { double t, shown, target, bar; int heater, steam; };
static std::vector<Row> recording(const std::string& file) {   // seconds or a clock, steaming, shown, target, heater (and bar, if it has one)
  std::ifstream f(file); std::string l; std::vector<Row> r; while (std::getline(f, l)) { int h, m, s, st, on; double t, c, g, p = steam_watch::kNoBar;
    if (sscanf(l.c_str(), "%d:%d:%d,%d,%lf,%lf,%d", &h, &m, &s, &st, &c, &g, &on) == 7) r.push_back({h * 3600.0 + m * 60 + s, c, g, p, on, st}); else if (sscanf(l.c_str(), "%lf,%d,%lf,%lf,%d,%lf", &t, &st, &c, &g, &on, &p) == 6) r.push_back({t, c, g, p, on, st}); }
  return r; }

int main(int argc, char** argv) {
  const std::string data = argc > 1 ? argv[1] : "data"; fakeNow() = 5000000; buzzer::begin();
  printf("From STEAM to brew, on three pretend boilers, by the pressure:\n");
  for (int i = 0; i < 3; i++) { powerOn(PretendBoiler::set(i)); CHECK(state() == SteamState::kOff && !said(GoodNews::kSteamReady), "brewing: nothing to say");
    temperature::steam(true); CHECK(state() == SteamState::kHeating && temperature::targetDisplayC() == 135, "STEAM: on the way up");
    const double t = until(SteamState::kReady, 120); CHECK(t > 15 && t < 70 && temperature::displayC() > 130 && said(GoodNews::kSteamReady) == 1, "ready at 5 C under the steam temperature: one beep");
    wait(120); CHECK(state() == SteamState::kReady && temperature::steamMode() && said(GoodNews::kSteamReady) == 1, "two minutes at steam heat with the valve shut: still ready, however hard the heater works, and no second beep");
    CHECK(b.cuts == 0 && hottest <= 143 + 3.5, "and the heater stops in time: 138.5 C at the most, and the machine's own thermostat never has to cut in"); printf("  [debug] boiler %d: hottest %.2f as shown\n", i, hottest - 8);
    b.valve = 1; CHECK(until(SteamState::kSteaming, 5) <= 1 && state() == SteamState::kSteaming, "a purge: the valve is noticed within a second"); wait(3); b.valve = 0; wait(30); CHECK(temperature::steamMode() && state() == SteamState::kReady && !said(GoodNews::kSteamFinished), "but it finishes nothing");
    b.valve = 1; CHECK(until(SteamState::kSteaming, 5) <= 1 && state() == SteamState::kSteaming, "the jug: within a second again"); wait(40); CHECK(state() == SteamState::kSteaming && temperature::steamMode() && temperature::targetDisplayC() == 135, "and steam stays on for all of it");
    b.valve = 0; const double s = until(SteamState::kFinished, 40); printf("  [debug] boiler %d: finished %.2f s after it was shut\n", i, s); CHECK(s >= 1 && s < 8, "shut again: noticed within 8 s");
    CHECK(!temperature::steamMode() && temperature::targetDisplayC() == 90 && said(GoodNews::kSteamFinished) == 1 && beepFor(GoodNews::kSteamFinished) == Beep::kLook, "back to brew by itself, and two short beeps");
    wait(1); CHECK(!heater() && state() == SteamState::kFinished, "the heater is off, and it says finished until somebody has seen it"); wait(120); CHECK(state() == SteamState::kFinished && said(GoodNews::kSteamFinished) == 1, "once"); CHECK(b.cuts == 0 && hottest <= 143 + 4, "nor is it too hot after the valve is shut");
    steam_watch::dismiss(); CHECK(state() == SteamState::kOff, "seen"); }

  printf("A small jug, a valve that is turned down, and one that is opened slowly or too early:\n");
  { const PretendBoiler::Numbers& n = PretendBoiler::set(0); readyToSteam(n); b.valve = 1; wait(12); b.valve = 0; CHECK(until(SteamState::kFinished, 15) >= 0, "12 s of steaming counts");
    readyToSteam(n); b.valve = 1; wait(20); b.valve = 0.5; wait(25); CHECK(state() == SteamState::kSteaming, "turned half down for the last 25 s: that is still steaming"); b.valve = 0; CHECK(until(SteamState::kFinished, 15) >= 0, "and then it is shut");
    readyToSteam(n); b.valve = 1; wait(3); b.valve = 0.5; wait(40); CHECK(state() == SteamState::kSteaming, "turned half down almost at once: still steaming, for the whole jug"); b.valve = 0; CHECK(until(SteamState::kFinished, 25) >= 0, "and its end is noticed");
    readyToSteam(n); wait(300); for (int i = 0; i < 3; i++) { b.valve = 1; wait(6); b.valve = 0; wait(12); } CHECK(temperature::steamMode() && !said(GoodNews::kSteamFinished), "three purges of 6 s on a boiler that is hot through: still ready");
    readyToSteam(n); for (int i = 1; i <= 12; i++) { b.valve = i / 12.0; tick(); } CHECK(until(SteamState::kSteaming, 4) >= 0, "opened over three seconds"); wait(25); b.valve = 0; CHECK(until(SteamState::kFinished, 15) >= 0, "shut");
    powerOn(n); temperature::steam(true); while (temperature::displayC() < 118) tick(); b.valve = 1; CHECK(until(SteamState::kSteaming, 5) >= 0, "opened before it was ready"); wait(35); CHECK(state() == SteamState::kSteaming && !said(GoodNews::kSteamReady), "steaming, and no beep for being ready"); b.valve = 0; CHECK(until(SteamState::kFinished, 15) >= 0, "shut"); }

  printf("Again, and the ways out:\n");
  { const PretendBoiler::Numbers& n = PretendBoiler::set(0); readyToSteam(n); b.valve = 1; wait(35); b.valve = 0; until(SteamState::kFinished, 40); wait(10);
    temperature::steam(true); CHECK(state() == SteamState::kHeating, "STEAM again, straight away"); until(SteamState::kReady, 60); CHECK(said(GoodNews::kSteamReady) == 2, "it beeps again when it is ready"); wait(15); CHECK(state() == SteamState::kReady, "and waits");
    b.valve = 1; wait(35); b.valve = 0; CHECK(until(SteamState::kFinished, 40) >= 0 && said(GoodNews::kSteamFinished) == 2, "the second jug is noticed too");
    temperature::steam(false); CHECK(state() == SteamState::kOff, "CLOSE on the finished message");
    readyToSteam(n); temperature::steam(false); CHECK(state() == SteamState::kOff && temperature::targetDisplayC() == 90, "CLOSE while steam is on: brew"); wait(60); CHECK(!said(GoodNews::kSteamFinished) && !said(GoodNews::kSteamTimedOut), "and nothing more is said");
    readyToSteam(n); b.valve = 1; wait(30); CHECK(state() == SteamState::kSteaming, "steaming"); temperature::steam(false); wait(30); CHECK(state() == SteamState::kOff && !said(GoodNews::kSteamFinished), "CLOSE in the middle of a jug: nothing finishes later");
    readyToSteam(n); steam_watch::dismiss(); CHECK(state() == SteamState::kReady, "dismiss() only takes away a message, never steam mode");
    settings::fakeSave(settings::fakeActive()); wait(1); CHECK(state() == SteamState::kOff && !temperature::steamMode(), "saved settings end steam mode, as before"); }

  printf("Nobody steams:\n");
  { readyToSteam(PretendBoiler::set(1)); wait(C::kSteamIdleMs / 1000 - 5); CHECK(temperature::steamMode() && state() == SteamState::kReady && !said(GoodNews::kSteamFinished), "9 min 55 s at steam heat: still on"); CHECK(b.cuts == 0, "never too hot");
    wait(10); CHECK(state() == SteamState::kTimedOut && !temperature::steamMode() && temperature::targetDisplayC() == 90 && said(GoodNews::kSteamTimedOut) == 1 && beepFor(GoodNews::kSteamTimedOut) == Beep::kInfo, "10 min: back to brew, one short beep");
    readyToSteam(PretendBoiler::set(1)); wait(400); b.valve = 1; wait(5); b.valve = 0; wait(300); CHECK(temperature::steamMode(), "the ten minutes start again when somebody uses it");
    steam_watch::begin(); steam_watch::start(); bool open = false; double s = 0; for (; s < 700 && state() != SteamState::kTimedOut; s += 0.25) { fakeNow() += 250; steam_watch::update(143, 143, true, steam_watch::kNoBar, fakeNow()); open = open || state() == SteamState::kSteaming; }
    CHECK(open && state() == SteamState::kTimedOut && s < 640, "even if it takes the valve for open all the time (the heater on, and no degree hotter), steam does not stay on for ever"); }

  printf("The heater stops in time, however much the heater control asks for:\n");
  for (int i = 0; i < 3; i++) { powerOn(PretendBoiler::set(i)); PidFake::forced() = 255; temperature::steam(true); wait(540); printf("  [debug] boiler %d, flat out for 9 minutes: hottest %.2f as shown\n", i, hottest - 8);
    CHECK(b.cuts == 0 && hottest <= 143 + 3.5 && temperature::displayC() > 125 && !temperature::lockedOut() && !faults::isActive(FaultCode::kHeaterNotHeating), "steam heat is held, the machine's thermostat stays out of it, and it is not taken for a heater that does not heat (E7)");
    temperature::steam(false); wait(1); CHECK(heater(), "out of steam mode it does what the heater control says, as before"); PidFake::forced() = -1; }

  printf("The machine's own thermostat cuts in all the same (a lower one, at 140 at the sensor):\n");
  { powerOn(PretendBoiler::set(0)); b.cutsAtC = 140; temperature::steam(true); until(SteamState::kReady, 60); bool wrong = false, again = false; for (int i = 0; i < 4 * 240; i++) { tick(); wrong = wrong || state() == SteamState::kSteaming || state() == SteamState::kFinished; again = again || state() == SteamState::kHeating; }
    CHECK(b.cuts >= 1, "it did cut in"); CHECK(!wrong && temperature::steamMode(), "no heat arrives, but nobody is steaming: the pressure is still there"); CHECK(again, "once it has cooled down it says that it is heating up again"); }

  printf("STEAM arrives in the middle of a pass of the loop, so a little later than the time that pass goes by:\n");
  { powerOn(PretendBoiler::set(0)); fakeNow() += 300; temperature::steam(true); fakeNow() -= 300; tick(); CHECK(state() == SteamState::kHeating && temperature::steamMode() && !said(GoodNews::kSteamTimedOut), "that is not ten minutes with nobody steaming"); }

  printf("The brew switch goes on in steam mode: the group valve lets the pressure out\n");
  { readyToSteam(PretendBoiler::set(0)); steam_watch::brewSwitch(true); b.bar = 0.2; b.full = false; for (int i = 0; i < 60; i++) { b.bar = 0.2; tick(); } CHECK(state() == SteamState::kReady, "that is not steaming"); steam_watch::brewSwitch(false); wait(20); CHECK(state() == SteamState::kReady && !said(GoodNews::kSteamFinished), "and its coming back afterwards finishes nothing");
    b.valve = 1; CHECK(until(SteamState::kSteaming, 5) >= 0, "the steam valve is still noticed after it"); }

  printf("By the heat alone (PID only: there may be no pressure sensor):\n");
  for (int i = 0; i < 3; i++) { readyToSteam(PretendBoiler::set(i), true); wait(60); CHECK(state() == SteamState::kReady, "a minute with the valve shut: ready"); b.valve = 1; wait(4); b.valve = 0; wait(45); CHECK(temperature::steamMode() && !said(GoodNews::kSteamFinished), "a purge finishes nothing");
    b.valve = 1; const double n = until(SteamState::kSteaming, 30); CHECK(n >= 0 && n < 25, "the jug: noticed within 25 s"); wait(45 - n); CHECK(state() == SteamState::kSteaming, "steaming"); b.valve = 0; const double s = until(SteamState::kFinished, 40); CHECK(s >= 0 && s < 30, "shut: noticed within 30 s"); printf("  [debug] boiler %d, no pressure: noticed after %.1f s, finished %.1f s after it was shut\n", i, n, s); }
  { readyToSteam(PretendBoiler::set(0), true); for (int i = 0; i < 400; i++) { b.bar = (i / 3) % 2 ? 9 : 0.5; tick(); } CHECK(state() == SteamState::kReady && !said(GoodNews::kSteamFinished), "a pressure pin with nothing on it is not looked at"); }

  printf("It shoots up while the valve is open (shut, or the boiler is nearly empty):\n");
  { readyToSteam(PretendBoiler::set(0), true); b.valve = 1; until(SteamState::kSteaming, 30); wait(20); CHECK(state() == SteamState::kSteaming, "steaming"); double c = ThermoFake::value(); int i = 0;
    for (; i < 80 && state() == SteamState::kSteaming; i++) { c += 0.5; ThermoFake::value() = c; fakeNow() += 250; temperature::update(fakeNow()); }
    printf("  [debug] ended at %.2f C (target 143)\n", c); CHECK(state() == SteamState::kFinished && c < 151 && !temperature::steamMode() && !faults::isActive(FaultCode::kOverTemperature), "the heater is off within a few degrees, long before the 170 C limit"); }

  printf("Other heaters, and a bad reading:\n");
  { PretendBoiler::Numbers n = PretendBoiler::set(0); n.heat *= 0.7; readyToSteam(n); const double weak = steam_watch::heaterStrength(); wait(60); CHECK(b.cuts == 0, "a weak heater"); n.heat /= 0.7; readyToSteam(n); const double his = steam_watch::heaterStrength(); n.heat *= 1.3; readyToSteam(n); const double strong = steam_watch::heaterStrength(); wait(60); CHECK(b.cuts == 0, "a strong heater is stopped in time too");
    printf("  [debug] strength learned: weak %.2f, his %.2f, strong %.2f\n", weak, his, strong); CHECK(weak < 0.85 * his && strong > 1.15 * his && his > 0.8 && his < 1.2, "it learns how strong the heater is on the way up");
    for (int pidOnly = 0; pidOnly < 2; pidOnly++) { readyToSteam(PretendBoiler::set(0), pidOnly); for (int i = 0; i < 20; i++) { ThermoFake::value() = NAN; fakeNow() += 250; temperature::update(fakeNow()); } wait(40); CHECK(temperature::steamMode() && state() == SteamState::kReady && !said(GoodNews::kSteamFinished), "5 s without a reading (E3): it starts looking afresh, and takes nothing for steaming"); } }

  printf("Skorch's own steaming, 22 December 2026 (a reading about every 2.2 s, no pressure):\n");
  { const std::vector<Row> r = recording(data + "/steaming_2026-12-22.csv");
    CHECK(r.size() > 60, "the recording is there"); steam_watch::begin(); double tapped = -1, ready = -1, noticed = -1, brew = -1, finished = -1, milk = 0, after = 0; int nm = 0; size_t k = 0;
    for (double t = r.empty() ? 1 : r[0].t; !r.empty() && t < r.back().t; t += 0.25) { while (k + 1 < r.size() && r[k + 1].t <= t) k++; const double part = (t - r[k].t) / (r[k + 1].t - r[k].t), c = round((r[k].shown + part * (r[k + 1].shown - r[k].shown)) * 4) / 4;
      fakeNow() += 250; if (r[k].steam && tapped < 0) { tapped = t; steam_watch::start(); } if (!r[k].steam && tapped >= 0 && brew < 0) brew = t;     // (he tapped BREW; the watch is left on, to see what it makes of the end)
      steam_watch::update(c + 8, 143, r[k].heater, steam_watch::kNoBar, fakeNow()); const SteamState s = state(); if (s == SteamState::kReady && ready < 0) ready = t; if (s == SteamState::kSteaming && noticed < 0) noticed = t; if (s == SteamState::kFinished && finished < 0) finished = t;
      if (tapped >= 0 && t >= tapped + 78 && t < tapped + 93) { milk += steam_watch::missingHeat(); nm++; } if (brew >= 0 && t < brew + 11) after = steam_watch::missingHeat(); }
    printf("  [debug] ready %.0f s after STEAM, steaming noticed at %.0f s, BREW at %.0f s, finished at %.0f s; missing heat %.2f while steaming, %.2f ten seconds after\n", ready - tapped, noticed - tapped, brew - tapped, finished - tapped, milk / (nm ? nm : 1), after);
    CHECK(ready - tapped > 25 && ready - tapped < 45, "ready where it was"); CHECK(noticed > ready && noticed < tapped + 75, "his steaming is noticed"); CHECK(brew > 0 && (finished < 0 || finished > brew), "steam is never taken away while he steams");
    CHECK(milk / (nm ? nm : 1) > 0.8 && after < 0.45, "and the missing heat is gone ten seconds after he stopped"); CHECK(finished > brew && finished < brew + 25, "so it would have finished by itself"); }

  // His first logged steaming, on V2.4.2, 27 December 2026. What this version would have said and done at each reading.
  auto play = [&](const std::vector<Row>& r, std::vector<std::pair<double, SteamState>>& changes, double& stopAt, double& stopPeak) { steam_watch::begin(); bool on = false; SteamState was = SteamState::kOff; stopAt = -1; stopPeak = 0;
    for (const Row& x : r) { fakeNow() += 250; if (x.steam && !on) { on = true; steam_watch::start(); } steam_watch::update(x.shown + 8, 143, x.heater, x.bar > 0 ? x.bar : 0, fakeNow());
      if (on && stopAt < 0 && steam_watch::peakAheadC() >= 143 + C::kSteamPeakOverC) { stopAt = x.t; stopPeak = steam_watch::peakAheadC() - 8; } if (state() != was) { was = state(); changes.push_back({x.t, was}); } } };
  auto when = [](const std::vector<std::pair<double, SteamState>>& c, SteamState s, double from = 0) { for (const auto& p : c) if (p.second == s && p.first >= from) return p.first; return -1.0; };
  printf("His first logged steaming, 27 December 2026: a purge, then the jug\n");
  { const std::vector<Row> r = recording(data + "/steaming_2026-12-27.csv"); CHECK(r.size() > 300 && r[0].bar > 3, "the recording is there"); std::vector<std::pair<double, SteamState>> c; double stopAt, stopPeak; play(r, c, stopAt, stopPeak); const double t0 = r.empty() ? 0 : r[0].t;
    for (const auto& p : c) printf("  [debug] %6.2f s  state %d\n", p.first - t0, static_cast<int>(p.second)); printf("  [debug] the heater would stop at %.2f s, for %.1f C\n", stopAt - t0, stopPeak);
    // in the log: the purge at 20 s (shut again at 21.5 s), the jug from 26.3 s, shut at 68.6 s; V2.4.2 finished at 76 s
    const double purge = when(c, SteamState::kSteaming) - t0, jug = when(c, SteamState::kSteaming, t0 + 24) - t0, end = when(c, SteamState::kFinished) - t0;
    CHECK(purge > 19 && purge < 21.5, "the purge is seen as it happens"); CHECK(jug > 26 && jug < 27.5, "and so is the jug"); CHECK(end > 69 && end < 74, "finished within five seconds of shutting the valve, not a moment before"); }
  printf("The same day, before that: nobody steamed, and at 139 C the machine's own thermostat cut the heater\n");
  { const std::vector<Row> r = recording(data + "/steaming_2026-12-27_thermostat.csv"); CHECK(r.size() > 500, "the recording is there"); std::vector<std::pair<double, SteamState>> c; double stopAt, stopPeak; play(r, c, stopAt, stopPeak); double cutAt = -1; for (const Row& x : r) if (cutAt < 0 && x.shown >= 139) cutAt = x.t;
    CHECK(when(c, SteamState::kSteaming) < 0 && when(c, SteamState::kFinished) < 0, "V2.4.2 took that for steaming, and finished: not any more"); printf("  [debug] the heater would stop %.2f s before the thermostat did, for %.1f C\n", cutAt - stopAt, stopPeak); CHECK(stopAt > 0 && cutAt - stopAt > 5 && stopPeak < 137.5, "and the heater would have stopped in time"); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All steaming checks passed\n", failures); return failures ? 1 : 0;
}
