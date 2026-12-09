// The machine's own Wi-Fi (V2.2.0, wifi_mode.h): when it starts "Discreet Coffee", and that
// it asks before going back to your Wi-Fi.
#include <stdio.h>
#include <string>
#include "config.h"
#include "wifi_mode.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
using namespace wifi_mode;
static uint32_t now = 1000;
static Action step(bool joined, uint32_t ms) { Action last = Action::kNone; uint32_t end = now + ms; while (now < end) { now += 100; Action a = update(joined, now); if (a != Action::kNone) last = a; } return last; }
int main() {
  namespace C = config;
  CHECK(C::kWifiConnectTimeoutMs == 10000 && C::kWifiLostBeforeOwnMs == 10000, "10 s to join at start-up, 10 s gone before its own network");

  // no Wi-Fi set: its own network straight away, never retries, never asks
  begin(false, now); CHECK(finishStart(false, now) == Action::kStartOwn && mode() == Mode::kOwn && ownReason() == OwnReason::kNotSet, "no Wi-Fi set: own network, reason notSet");
  CHECK(step(false, 300000) == Action::kNone && !homeBack(), "no Wi-Fi set: no retries and no question");
  useHome(); CHECK(step(true, 1000) == Action::kNone && mode() == Mode::kOwn, "no Wi-Fi set: wifiUseHome does nothing");

  // joined at start-up: home, nothing else
  begin(true, now); CHECK(finishStart(true, now) == Action::kNone && mode() == Mode::kHome && ownReason() == OwnReason::kNone, "joined at start-up: on your Wi-Fi");
  CHECK(step(true, 60000) == Action::kNone, "stays on your Wi-Fi");
  // a short blip is ignored; 10 s gone starts its own network
  CHECK(step(false, 5000) == Action::kNone && mode() == Mode::kHome, "a 5 s blip does not start its own network");
  step(true, 1000);
  CHECK(step(false, 10500) == Action::kStartOwn && mode() == Mode::kOwn && ownReason() == OwnReason::kDropped, "10 s without your Wi-Fi: own network, reason dropped");

  // couldn't join at start-up: own network, retries once a minute
  begin(true, now); CHECK(finishStart(false, now) == Action::kStartOwn && ownReason() == OwnReason::kCantJoin, "can't join at start-up: own network, reason cantJoin");
  CHECK(step(false, 59000) == Action::kNone && step(false, 2000) == Action::kRetryHome, "tries your Wi-Fi again after a minute");
  int retries = 0; for (int i = 0; i < 50; i++) { now += 100; if (update(false, now) == Action::kRetryHome) retries++; } CHECK(retries == 0, "not more often than that");

  // your Wi-Fi is back: it asks, and does not switch by itself
  CHECK(step(true, 120000) == Action::kNone && mode() == Mode::kOwn && homeBack(), "your Wi-Fi back: asks, and stays on its own network");
  // no: the question goes; it comes back only after your Wi-Fi drops and returns
  stayOwn(); CHECK(!homeBack() && step(true, 60000) == Action::kNone && !homeBack() && mode() == Mode::kOwn, "STAY: no more question, still on its own network");
  step(false, 500); CHECK(!homeBack(), "your Wi-Fi gone again: no question");
  step(true, 500); CHECK(homeBack(), "back again: asks again");
  // yes: closes its own network
  useHome(); CHECK(update(true, now += 100) == Action::kStopOwn && mode() == Mode::kHome && !homeBack() && ownReason() == OwnReason::kNone, "SWITCH BACK: own network closed, on your Wi-Fi");
  // yes, but your Wi-Fi went again before it happened: stays
  step(false, 10500); step(true, 500); useHome(); CHECK(update(false, now += 100) == Action::kNone && mode() == Mode::kOwn, "SWITCH BACK while your Wi-Fi is gone: stays on its own network");
  // useHome with no question showing does nothing
  begin(true, now); finishStart(false, now); useHome(); CHECK(update(true, now += 100) == Action::kNone && mode() == Mode::kOwn && homeBack(), "wifiUseHome before the question is ignored");

  // new details from the screen (V2.2.1), from its own network: tried at once, own network kept
  begin(false, now); finishStart(false, now);
  uint32_t id = tryNew(); CHECK(id >= 1 && tryState() == TryState::kTrying, "tryNew: trying straight away");
  CHECK(update(false, now += 100) == Action::kTryNew && mode() == Mode::kOwn, "the join starts; its own network stays on");
  CHECK(step(true, 1000) == Action::kNone && tryState() == TryState::kTrying, "the first 2 s still count as trying");
  CHECK(step(true, 2000) == Action::kNone && tryState() == TryState::kJoined && mode() == Mode::kOwn && !homeBack(), "joined: no question, own network still on for the screen");
  CHECK(step(true, 15000) == Action::kStopOwn && mode() == Mode::kHome, "15 s later its own network closes by itself (both move to the new Wi-Fi)");
  CHECK(tryState() == TryState::kJoined && step(true, 60000) == Action::kNone, "stays on the new Wi-Fi");
  // wrong password, from its own network: failed, still on its own network
  begin(false, now); finishStart(false, now); id = tryNew(); update(false, now += 100);
  CHECK(step(false, 20500) == Action::kNone && tryState() == TryState::kFailed && mode() == Mode::kOwn, "not joined in 20 s: failed, still on its own network");
  CHECK(tryId() == id && homeSet(), "the try number stays, and the new details are now 'set' (retried once a minute)");
  // changed while on your Wi-Fi, and the new one fails: back to its own network
  begin(true, now); finishStart(true, now); tryNew(); update(true, now += 100);
  CHECK(step(false, 20500) == Action::kStartOwn && mode() == Mode::kOwn && ownReason() == OwnReason::kCantJoin && tryState() == TryState::kFailed, "from your Wi-Fi, new one fails: its own network (never lost)");
  // changed while on your Wi-Fi and it works: just stays on Wi-Fi
  begin(true, now); finishStart(true, now); tryNew(); update(true, now += 100);
  CHECK(step(true, 3000) == Action::kNone && tryState() == TryState::kJoined && mode() == Mode::kHome, "from your Wi-Fi, new one joins: on it");
  // an old "joined" does not close its own network after a later drop
  step(false, 10500); CHECK(mode() == Mode::kOwn && tryState() == TryState::kNone, "a later drop clears the old hand-over");
  CHECK(step(true, 30000) == Action::kNone && mode() == Mode::kOwn && homeBack(), "and when your Wi-Fi is back it asks again, as before");
  CHECK(std::string(tryStateName(TryState::kJoined)) == "joined", "try state names");
  CHECK(std::string(modeName(Mode::kOwn)) == "own" && std::string(reasonName(OwnReason::kCantJoin)) == "cantJoin", "names for /api/status");
  printf("%s\n", failures ? "wifi mode: FAILED" : "wifi mode: own network when needed, asks before going back"); return failures ? 1 : 0;
}
