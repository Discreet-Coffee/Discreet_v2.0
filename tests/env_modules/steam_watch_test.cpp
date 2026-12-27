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
  printf("STEAM, steaming at the beep, and back to brew, on three pretend boilers:\n");
  for (int i = 0; i < 3; i++) { powerOn(PretendBoiler::set(i)); CHECK(state() == SteamState::kOff && !said(GoodNews::kSteamReady), "brewing: nothing to say");
    temperature::steam(true); CHECK(state() == SteamState::kHeating && temperature::targetDisplayC() == 135, "STEAM: on the way up"); bool full = true, purged = false; double t = 0, shutAt = 0; tick();
    for (; t < 120 && state() == SteamState::kHeating; t += 0.25) { full = full && heater(); if (!purged && temperature::displayC() >= 115) { purged = true; b.valve = 1; shutAt = t + 2; } if (purged && t >= shutAt) b.valve = 0; tick(); }
    CHECK(purged && b.valve == 0 && !b.full && state() == SteamState::kReady, "the wand is purged for 2 s on the way up: it goes on saying that it is heating up, until the beep"); CHECK(full && heater(), "with the heater on all the way");
    CHECK(t > 15 && t < 70 && temperature::displayC() > 130 && said(GoodNews::kSteamReady) == 1, "ready at 5 C under the steam temperature: one beep");
    wait(3); b.valve = 1; CHECK(until(SteamState::kSteaming, 5) <= 1 && state() == SteamState::kSteaming, "a purge: the valve is noticed within a second"); wait(2); b.valve = 0; wait(4); CHECK(temperature::steamMode() && !said(GoodNews::kSteamFinished), "but it finishes nothing");
    b.valve = 1; CHECK(until(SteamState::kSteaming, 5) <= 1 && state() == SteamState::kSteaming, "the jug: within a second again"); wait(40); CHECK(state() == SteamState::kSteaming && temperature::steamMode() && temperature::targetDisplayC() == 135 && heater(), "and steam stays on for all of it, the heater too");
    b.valve = 0; const double s = until(SteamState::kFinished, 40); printf("  [debug] boiler %d: ready after %.1f s, finished %.2f s after it was shut, hottest %.1f as shown, thermostat cut in %d times\n", i, t, s, hottest - 8, b.cuts); CHECK(s >= 1 && s < 8, "shut again: noticed within 8 s");
    CHECK(!temperature::steamMode() && temperature::targetDisplayC() == 90 && said(GoodNews::kSteamFinished) == 1 && beepFor(GoodNews::kSteamFinished) == Beep::kLook, "back to brew by itself, and two short beeps");
    wait(1); CHECK(!heater() && state() == SteamState::kFinished, "the heater is off, and it says finished until somebody has seen it"); wait(120); CHECK(state() == SteamState::kFinished && said(GoodNews::kSteamFinished) == 1, "once");
    steam_watch::dismiss(); CHECK(state() == SteamState::kOff, "seen"); }

  printf("A small jug, three purges, and a valve that is opened slowly or too early:\n");
  { const PretendBoiler::Numbers& n = PretendBoiler::set(0); readyToSteam(n); b.valve = 1; wait(12); b.valve = 0; CHECK(until(SteamState::kFinished, 15) >= 0, "12 s of steaming counts");
    readyToSteam(n); for (int i = 0; i < 3; i++) { b.valve = 1; wait(6); b.valve = 0; wait(6); } CHECK(temperature::steamMode() && !said(GoodNews::kSteamFinished), "three purges of 6 s do not");
    readyToSteam(n); for (int i = 1; i <= 12; i++) { b.valve = i / 12.0; tick(); } CHECK(until(SteamState::kSteaming, 4) >= 0, "opened over three seconds"); wait(12); b.valve = 0; CHECK(until(SteamState::kFinished, 15) >= 0, "shut");
    readyToSteam(n); b.valve = 1; while (b.cuts == 0) tick(); wait(15); CHECK(state() == SteamState::kSteaming, "the machine's own thermostat cuts the heater in the middle of the jug: still steaming"); b.valve = 0; const double s = until(SteamState::kFinished, 120); printf("  [debug] shut with the heater cut: finished %.1f s later\n", s); CHECK(s >= 0, "shut: without heat the pressure cannot double, so it finishes once the heat is back");
    powerOn(n); temperature::steam(true); while (temperature::displayC() < 100) tick(); b.valve = 1; bool wrong = false; for (int i = 0; i < 48; i++) { tick(); wrong = wrong || state() != SteamState::kHeating; } b.valve = 0; for (int i = 0; i < 12; i++) { tick(); wrong = wrong || state() != SteamState::kHeating; } CHECK(!wrong && !said(GoodNews::kSteamFinished), "a long purge of 12 s on the way up: not steaming, and nothing finishes"); CHECK(until(SteamState::kReady, 90) >= 0 && said(GoodNews::kSteamReady) == 1, "and it beeps as always");
    for (int jug = 0; jug < 2; jug++) { powerOn(n); temperature::steam(true); while (temperature::displayC() < 128) tick(); b.valve = 1; wait(0.5); CHECK(state() == SteamState::kHeating && !said(GoodNews::kSteamReady), "opened just before the beep"); CHECK(until(SteamState::kSteaming, 60) >= 0 && said(GoodNews::kSteamReady) == 1, "it beeps all the same, and from then on that is steaming");
      wait(jug ? 14 : 5); b.valve = 0; if (jug) { CHECK(until(SteamState::kFinished, 15) >= 0, "steamed on for a whole jug: the end is noticed"); } else { wait(8); CHECK(temperature::steamMode() && !said(GoodNews::kSteamFinished), "shut 5 s after the beep: that was a purge, and steam stays on"); } } }

  printf("Again, and the ways out:\n");
  { const PretendBoiler::Numbers& n = PretendBoiler::set(0); readyToSteam(n); b.valve = 1; wait(35); b.valve = 0; until(SteamState::kFinished, 40); wait(10);
    temperature::steam(true); CHECK(state() == SteamState::kHeating, "STEAM again, straight away"); until(SteamState::kReady, 60); CHECK(said(GoodNews::kSteamReady) == 2, "it beeps again when it is ready");
    b.valve = 1; wait(35); b.valve = 0; CHECK(until(SteamState::kFinished, 40) >= 0 && said(GoodNews::kSteamFinished) == 2, "the second jug is noticed too");
    temperature::steam(false); CHECK(state() == SteamState::kOff, "CLOSE on the finished message");
    readyToSteam(n); temperature::steam(false); CHECK(state() == SteamState::kOff && temperature::targetDisplayC() == 90, "CLOSE while steam is on: brew"); wait(60); CHECK(!said(GoodNews::kSteamFinished) && !said(GoodNews::kSteamTimedOut), "and nothing more is said");
    readyToSteam(n); b.valve = 1; wait(30); CHECK(state() == SteamState::kSteaming, "steaming"); temperature::steam(false); wait(30); CHECK(state() == SteamState::kOff && !said(GoodNews::kSteamFinished), "CLOSE in the middle of a jug: nothing finishes later");
    readyToSteam(n); steam_watch::dismiss(); CHECK(state() == SteamState::kReady, "dismiss() only takes away a message, never steam mode");
    settings::fakeSave(settings::fakeActive()); wait(1); CHECK(state() == SteamState::kOff && !temperature::steamMode(), "saved settings end steam mode, as before"); }

  printf("Nobody steams: the machine's own thermostat cuts in now and then, and after ten minutes it goes back to brew\n");
  for (int i = 0; i < 3; i++) { readyToSteam(PretendBoiler::set(i)); bool wrong = false; for (int k = 0; k < 4 * 595; k++) { tick(); wrong = wrong || state() == SteamState::kSteaming || state() == SteamState::kFinished; }
    CHECK(b.cuts >= 1 && !wrong && temperature::steamMode(), "9 min 55 s: still on, and the thermostat is not taken for steaming"); CHECK(!temperature::lockedOut() && !faults::isActive(FaultCode::kHeaterNotHeating), "nor for a heater that does not heat (E7)");
    printf("  [debug] boiler %d: hottest %.1f as shown, the thermostat cut in %d times\n", i, hottest - 8, b.cuts);
    wait(10); CHECK(state() == SteamState::kTimedOut && !temperature::steamMode() && temperature::targetDisplayC() == 90 && said(GoodNews::kSteamTimedOut) == 1 && beepFor(GoodNews::kSteamTimedOut) == Beep::kInfo, "10 min: back to brew, one short beep"); }
  { readyToSteam(PretendBoiler::set(1)); b.cutsAtC = 160; wait(400); b.valve = 1; wait(5); b.valve = 0; wait(300); CHECK(temperature::steamMode(), "the ten minutes start again when somebody uses it");
    readyToSteam(PretendBoiler::set(1)); b.valve = 1; wait(620); CHECK(state() == SteamState::kTimedOut && !temperature::steamMode(), "the valve left open: steam does not stay on for ever"); }

  printf("The heater: full power, whatever the PID says, and off 10 C over the steam temperature\n");
  { settings::load(); faults::begin(); temperature::begin(); PidFake::forced() = 0; auto at = [](double sensorC) { ThermoFake::value() = sensorC; fakeNow() += 250; temperature::update(fakeNow()); return heater(); };
    CHECK(!at(100), "brewing: what the PID says"); temperature::steam(true); CHECK(at(100) && at(143) && at(152.75), "steam mode: on, up to 144.75 C as shown"); CHECK(!at(153) && !at(160), "145 as shown: off"); CHECK(at(152), "and on again under it");
    Settings s = settings::active(); s.steamTempC = 150; s.tempOffsetC = 15; settings::fakeSave(s); at(100); temperature::steam(true); CHECK(at(164.75) && !at(165), "the highest settings: off at 165 at the sensor all the same"); CHECK(!faults::isActive(FaultCode::kOverTemperature), "so E6 stays out of it");
    at(171); CHECK(faults::isActive(FaultCode::kOverTemperature) && !at(100), "E6 still works in steam mode"); settings::load();
    faults::begin(); temperature::begin(); temperature::steam(true); for (uint32_t i = 0; i < C::kHeaterTestMs / 250 + 20; i++) at(60); CHECK(faults::isActive(FaultCode::kHeaterNotHeating) && !at(60), "a heater that is dead when STEAM is tapped: E7, as before"); }

  printf("STEAM arrives in the middle of a pass of the loop, so a little later than the time that pass goes by:\n");
  { powerOn(PretendBoiler::set(0)); fakeNow() += 300; temperature::steam(true); fakeNow() -= 300; tick(); CHECK(state() == SteamState::kHeating && temperature::steamMode() && !said(GoodNews::kSteamTimedOut), "that is not ten minutes with nobody steaming"); }

  printf("The brew switch goes on in steam mode: the group valve lets the pressure out\n");
  { readyToSteam(PretendBoiler::set(0)); steam_watch::brewSwitch(true); for (int i = 0; i < 60; i++) { b.bar = 0.2; b.full = false; tick(); } CHECK(temperature::steamMode() && state() != SteamState::kSteaming, "that is not steaming"); steam_watch::brewSwitch(false); wait(20); CHECK(temperature::steamMode() && !said(GoodNews::kSteamFinished), "and its coming back afterwards finishes nothing");
    b.valve = 1; CHECK(until(SteamState::kSteaming, 5) >= 0, "the steam valve is still noticed after it"); }

  printf("PID only: there may be no pressure sensor, so it never finishes by itself\n");
  { readyToSteam(PretendBoiler::set(0), true); CHECK(said(GoodNews::kSteamReady) == 1, "it beeps when it is ready"); b.valve = 1; wait(40); b.valve = 0; wait(40); CHECK(temperature::steamMode() && !said(GoodNews::kSteamFinished), "a jug: still on, until BREW or CLOSE");
    wait(600); CHECK(state() == SteamState::kTimedOut, "or the ten minutes"); }

  // His own logs of 27 December 2026: what this version would have said at each reading.
  auto play = [&](const std::vector<Row>& r) { std::vector<std::pair<double, SteamState>> changes; steam_watch::begin(); bool on = false; SteamState was = SteamState::kOff;
    for (const Row& x : r) { fakeNow() += 250; if (x.steam && !on) { on = true; steam_watch::start(); } steam_watch::update(x.shown + 8, 143, x.bar > 0 ? x.bar : 0, fakeNow()); if (state() != was) { was = state(); changes.push_back({x.t, was}); } }
    return changes; };
  auto when = [](const std::vector<std::pair<double, SteamState>>& c, SteamState s, double from = 0) { for (const auto& p : c) if (p.second == s && p.first >= from) return p.first; return -1.0; };
  printf("Skorch's first logged steaming, 27 December 2026: a purge, then the jug\n");
  { const std::vector<Row> r = recording(data + "/steaming_2026-12-27.csv"); CHECK(r.size() > 300 && r[0].bar > 3, "the recording is there"); const auto c = play(r); const double t0 = r.empty() ? 0 : r[0].t;
    for (const auto& p : c) printf("  [debug] %6.2f s  state %d\n", p.first - t0, static_cast<int>(p.second));
    // in the log: the purge at 20 s (shut again at 21.5 s), the beep at 25.9 s, the jug from 26.3 s, shut at 68.6 s; V2.4.2 finished at 76 s
    const double beep = when(c, SteamState::kReady) - t0, jug = when(c, SteamState::kSteaming) - t0, end = when(c, SteamState::kFinished) - t0;
    CHECK(beep > 25 && beep < 26.3 && jug > beep, "the purge comes before the beep, so nothing is said about it, nor as the pressure comes back"); CHECK(jug > 26.3 && jug < 27.5, "the jug is seen as it happens"); CHECK(end > 69 && end < 74, "finished within five seconds of shutting the valve, not a moment before"); }
  printf("His jug on V2.4.4, the same evening, read off his photo of the touchscreen's graph (to about 1 C and 0.1 bar): a purge on the way up, then the jug at the beep\n");
  { struct Point { double t, shown, bar; }; static const Point g[] = {{-120, 75, 0.2}, {-100, 92.5, 2.9}, {-95, 91, 3.8}, {-89.3, 87.5, 4.4}, {-85.7, 92, 4.9}, {-80.2, 99, 6.1}, {-73.3, 107, 8}, {-66, 113, 12}, {-63.5, 115.5, 12}, {-63, 116, 1.8}, {-61.6, 117, 0.2}, {-59.4, 118.5, 1.3}, {-55, 121, 2.1}, {-48.5, 126, 3}, {-41.9, 131, 4}, {-40.8, 131.5, 1.2}, {-38.3, 133, 0.95}, {-33.9, 135.5, 0.85}, {-19.3, 138, 0.8}, {-4, 140, 0.7}, {-2.8, 140.25, 2.1}, {0, 140.5, 3}, {5, 141, 3.3}};
    steam_watch::begin(); steam_watch::start(); double ready = -999, steaming = -999, finished = -999; bool early = false; int beeps = 0; size_t k = 0;
    for (double t = -89.3; t < 5; t += 0.25) { while (g[k + 1].t <= t) k++; const double part = (t - g[k].t) / (g[k + 1].t - g[k].t); fakeNow() += 250;
      const steam_watch::Event e = steam_watch::update(g[k].shown + part * (g[k + 1].shown - g[k].shown) + 8, 143, g[k].bar + part * (g[k + 1].bar - g[k].bar), fakeNow()); if (e == steam_watch::Event::kReady) { beeps++; ready = t; } early = early || (state() == SteamState::kSteaming && !beeps);
      if (state() == SteamState::kSteaming && steaming < -900) steaming = t; if (state() == SteamState::kFinished && finished < -900) finished = t; }
    printf("  [debug] beep at %.1f s, steaming from %.1f s, finished at %.1f s (the valve was shut at -4 s)\n", ready, steaming, finished); CHECK(!early && beeps == 1 && ready > -46 && ready < -41.5, "the purge says nothing, and it beeps once, at 130 C"); CHECK(steaming > ready && steaming < -40, "the jug is noticed as he opens the valve"); CHECK(finished > -4 && finished < 0, "and finished within 4 s of shutting it"); }
  printf("The same day, twice: nobody steamed, and at 139 C the machine's own thermostat cut the heater\n");
  for (const char* f : {"/steaming_2026-12-27_thermostat.csv", "/steaming_2026-12-27_thermostat_2.csv"}) { const std::vector<Row> r = recording(data + f); CHECK(r.size() > 400, "the recording is there"); const auto c = play(r); CHECK(when(c, SteamState::kReady) > 0 && when(c, SteamState::kSteaming) < 0 && when(c, SteamState::kFinished) < 0, "that is not taken for steaming"); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All steaming checks passed\n", failures); return failures ? 1 : 0;
}
