#include <Arduino.h>
#include <string>
#include "buzzer.h"
#include "config.h"
#include "faults.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
namespace C = config;
// run the beeper for a while, return how many sound segments (beeps) were produced
static int beeps(uint32_t ms) { size_t before = edges().size(); uint32_t start = fakeNow();
  while ((uint32_t)(fakeNow() - start) < ms) { buzzer::update(); fakeNow() += 1; }
  int n = 0; for (size_t i = before; i < edges().size(); i++) if (edges()[i].level == 1) n++; return n; }
int main() {
  buzzer::begin(); faults::begin();
  // raise: logged once, beeps start at once (every error: 2 long)
  faults::raise(FaultCode::kNoTemperature);
  CHECK(faults::isActive(FaultCode::kNoTemperature) && faults::current() == FaultCode::kNoTemperature, "E3 active");
  faults::raise(FaultCode::kNoTemperature);
  CHECK(beeps(8000) == 2, "E3 sounds two long, once at the start");
  // errors beep once and do not repeat (Skorch, 2026-12-03)
  int n = beeps(30000); CHECK(n == 0, "E3 does not repeat while it stays active");
  faults::clear(FaultCode::kNoTemperature);
  CHECK(!faults::isActive(FaultCode::kNoTemperature) && faults::current() == FaultCode::kNone, "E3 cleared");
  CHECK(beeps(13000) == 0, "a cleared error is silent");
  // once-only errors do not repeat
  faults::raise(FaultCode::kNoSdCard); CHECK(beeps(30000) == 2, "E5 (no SD) sounds once and never repeats");
  faults::raise(FaultCode::kNoWifi); CHECK(beeps(30000) == 2, "E4 (no Wi-Fi) sounds once");
  faults::raise(FaultCode::kUpdateFailed); CHECK(beeps(30000) == 2, "E9 (update failed) sounds once");
  // latched errors cannot be cleared
  faults::raise(FaultCode::kOverTemperature); CHECK(faults::isLatched(FaultCode::kOverTemperature), "E6 is latched");
  faults::clear(FaultCode::kOverTemperature); CHECK(faults::isActive(FaultCode::kOverTemperature), "E6 stays after clear()");
  faults::raise(FaultCode::kHeaterNotHeating); faults::clear(FaultCode::kHeaterNotHeating); CHECK(faults::isActive(FaultCode::kHeaterNotHeating), "E7 stays after clear()");
  CHECK(faults::current() == FaultCode::kNoWifi, "lowest active number is reported first (E4 is still active)");
  faults::clear(FaultCode::kNoWifi); faults::clear(FaultCode::kNoSdCard); faults::clear(FaultCode::kUpdateFailed);
  CHECK(faults::current() == FaultCode::kOverTemperature, "after clearing the one-off errors, E6 is first");
  CHECK((faults::activeMask() & (1u << 6)) && (faults::activeMask() & (1u << 7)) && !(faults::activeMask() & (1u << 3)), "mask shows active errors only");
  beeps(40000); int n2 = beeps(60000);
  CHECK(n2 == 0, "latched errors do not repeat either (they stay on the screen)");
  faults::raise(FaultCode::kScaleProblem); CHECK(beeps(30000) == 2 && faults::isActive(FaultCode::kScaleProblem), "E10 (scale problem) sounds once: 2 long");
  faults::clear(FaultCode::kScaleProblem); CHECK(!faults::isActive(FaultCode::kScaleProblem), "E10 clears");
  faults::begin(); CHECK(faults::current() == FaultCode::kNone, "begin() (a power cycle) clears latched errors");
  // heads-up and good news sound once
  buzzer::silence(); faults::headsUp(HeadsUpCode::kBluetoothScaleLost); CHECK(beeps(10000) == 2, "H1: two short");
  faults::goodNews(GoodNews::kSteamReady); CHECK(beeps(10000) == 1, "steam ready = 1 short beep");
  faults::goodNews(GoodNews::kSteamFinished); CHECK(beeps(10000) == 2, "steaming finished, now flush: 2 short (it needs you)"); faults::goodNews(GoodNews::kSteamHoldsPump); CHECK(beeps(10000) == 2, "steam holds the pump: 2 short");
  faults::goodNews(GoodNews::kSteamTimedOut); CHECK(beeps(10000) == 1, "steam switched off by itself: 1 short");
  CHECK(std::string(faults::name(GoodNews::kSteamFinished)) == "Steaming finished: now flush the boiler" && std::string(faults::name(GoodNews::kSteamHoldsPump)).size() > 10 && std::string(faults::name(GoodNews::kSteamTimedOut)).size() > 10, "and they say what it is");
  faults::headsUp(HeadsUpCode::kNone); faults::goodNews(GoodNews::kNone); CHECK(beeps(5000) == 0, "none is silent");
  CHECK(std::string(faults::name(FaultCode::kNoWifi)) == "No Wi-Fi" && std::string(faults::name(HeadsUpCode::kSettingsReset)) == "Settings reset to defaults", "names");
  CHECK(std::string(faults::name(GoodNews::kWifiConnected)) == "Wi-Fi connected" && std::string(faults::name(GoodNews::kSteamReady)) == "Steam ready", "good news names");
  { bool all = true; for (uint8_t n = 1; n <= 9; n++) all = all && std::string(faults::advice((FaultCode)n)).size() > 10;
    for (uint8_t n = 1; n <= 8; n++) all = all && std::string(faults::advice((HeadsUpCode)n)).size() > 10;
    CHECK(all, "every error and heads-up has a line of advice"); }

  printf("Alert history (/api/alerts):\n");
  { faults::begin(); AlertEvent ev[C::kAlertHistoryLength];
    CHECK(faults::lastEventId() == 0 && faults::recentEvents(ev, C::kAlertHistoryLength) == 0, "empty after start-up");
    fakeNow() = 50000; faults::raise(FaultCode::kNoTemperature);
    fakeNow() = 51000; faults::raise(FaultCode::kNoTemperature);                     // already active: no new event
    fakeNow() = 52000; faults::headsUp(HeadsUpCode::kBluetoothScaleLost);
    fakeNow() = 53000; faults::goodNews(GoodNews::kWifiConnected);
    faults::headsUp(HeadsUpCode::kNone); faults::goodNews(GoodNews::kNone);           // "none" is not recorded
    uint8_t n = faults::recentEvents(ev, C::kAlertHistoryLength);
    CHECK(faults::lastEventId() == 3 && n == 3, "three events: E3 once, H1, good news 2");
    CHECK(ev[0].id == 1 && ev[0].kind == BeepKind::kError && ev[0].number == 3 && ev[0].atMs == 50000, "first: E3 at 50 s");
    CHECK(ev[1].id == 2 && ev[1].kind == BeepKind::kHeadsUp && ev[1].number == 1 && ev[1].atMs == 52000, "second: H1");
    CHECK(ev[2].id == 3 && ev[2].kind == BeepKind::kGoodNews && ev[2].number == 2, "third: Wi-Fi connected (good news 2)");
    CHECK(faults::raisedAtMs(FaultCode::kNoTemperature) == 50000 && faults::raisedEventId(FaultCode::kNoTemperature) == 1, "an active error remembers when it was raised, and by which event");
    faults::clear(FaultCode::kNoTemperature);
    CHECK(faults::raisedAtMs(FaultCode::kNoTemperature) == 0 && faults::lastEventId() == 3, "clearing removes it from the active list and adds no event");
    fakeNow() = 60000; faults::raise(FaultCode::kNoTemperature);
    CHECK(faults::lastEventId() == 4 && faults::raisedAtMs(FaultCode::kNoTemperature) == 60000 && faults::raisedEventId(FaultCode::kNoTemperature) == 4, "raised again later: a new event, a new start time and a new id");
    for (int i = 0; i < 10; i++) faults::goodNews(GoodNews::kSteamReady);              // events 5 to 14
    n = faults::recentEvents(ev, C::kAlertHistoryLength);
    bool order = true; for (uint8_t i = 0; i < n; i++) order = order && ev[i].id == 14u - C::kAlertHistoryLength + 1 + i;
    CHECK(faults::lastEventId() == 14 && n == C::kAlertHistoryLength && order, "only the newest 8 are kept, oldest first (ids 7 to 14)");
    n = faults::recentEvents(ev, 3);
    CHECK(n == 3 && ev[0].id == 12 && ev[2].id == 14, "asking for fewer gives the newest ones");
    faults::begin();
    CHECK(faults::lastEventId() == 0, "ids start again at power-on"); }
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All faults checks passed\n", failures); return failures ? 1 : 0;
}
