#include "wifi_mode.h"

#include "config.h"

namespace wifi_mode {

namespace {
Mode      s_mode = Mode::kStarting;
OwnReason s_reason = OwnReason::kNone;
bool      s_homeSet = false;
uint32_t  s_startedAtMs = 0;
uint32_t  s_lostAtMs = 0;           // when your Wi-Fi dropped (0 = it hasn't)
bool      s_lost = false;
uint32_t  s_lastRetryMs = 0;
bool      s_homeBack = false;
bool      s_dismissed = false;      // "stay on its own network": don't ask again until it drops
volatile bool s_useHomeRequested = false;
// new Wi-Fi details from the screen (V2.2.1)
volatile bool s_tryRequested = false;
TryState  s_try = TryState::kNone;
uint32_t  s_tryId = 0;
uint32_t  s_tryAtMs = 0;
uint32_t  s_joinedAtMs = 0;
}  // namespace

void begin(bool homeSet, uint32_t nowMs) {
  s_mode = Mode::kStarting;
  s_reason = OwnReason::kNone;
  s_homeSet = homeSet;
  s_startedAtMs = nowMs;
  s_lost = false;
  s_lastRetryMs = nowMs;
  s_homeBack = false;
  s_dismissed = false;
  s_useHomeRequested = false;
}

static Action goOwn(OwnReason why, uint32_t nowMs) {
  s_mode = Mode::kOwn;
  s_reason = why;
  s_lastRetryMs = nowMs;
  s_homeBack = false;
  s_dismissed = false;
  if (s_try == TryState::kJoined) s_try = TryState::kNone;   // that hand-over is over
  return Action::kStartOwn;
}

Action finishStart(bool homeConnected, uint32_t nowMs) {
  if (s_mode != Mode::kStarting) return Action::kNone;
  if (!s_homeSet) return goOwn(OwnReason::kNotSet, nowMs);
  if (homeConnected) { s_mode = Mode::kHome; return Action::kNone; }
  return goOwn(OwnReason::kCantJoin, nowMs);
}

Action update(bool homeConnected, uint32_t nowMs) {
  // New details from the screen: try them now. Its own network stays on meanwhile.
  if (s_tryRequested) {
    s_tryRequested = false;
    s_homeSet = true;
    s_try = TryState::kTrying;
    s_tryAtMs = nowMs;
    s_homeBack = false;
    s_useHomeRequested = false;
    s_lost = false;
    if (s_mode == Mode::kStarting) s_mode = Mode::kHome;
    return Action::kTryNew;
  }
  if (s_try == TryState::kTrying) {
    if (homeConnected && nowMs - s_tryAtMs >= config::kNewWifiSettleMs) {
      s_try = TryState::kJoined;
      s_joinedAtMs = nowMs;
    } else if (nowMs - s_tryAtMs >= config::kNewWifiTryMs) {
      s_try = TryState::kFailed;
      s_lastRetryMs = nowMs;
      if (s_mode != Mode::kOwn) return goOwn(OwnReason::kCantJoin, nowMs);   // it had left your old Wi-Fi
    }
    return Action::kNone;
  }
  // Joined while on its own network: chosen on the screen, so both move to it, with no
  // question. Its own network stays on a little longer, so the screen sees it worked.
  if (s_try == TryState::kJoined && s_mode == Mode::kOwn) {
    if (!homeConnected) { s_try = TryState::kFailed; return Action::kNone; }
    if (nowMs - s_joinedAtMs < config::kNewWifiHandoverMs) return Action::kNone;
    s_mode = Mode::kHome;
    s_reason = OwnReason::kNone;
    s_homeBack = false;
    s_lost = false;
    return Action::kStopOwn;
  }
  switch (s_mode) {
    case Mode::kStarting:                       // normally ended by finishStart()
      if (homeConnected || !s_homeSet || nowMs - s_startedAtMs >= config::kWifiConnectTimeoutMs) return finishStart(homeConnected, nowMs);
      return Action::kNone;

    case Mode::kHome:
      if (homeConnected) { s_lost = false; return Action::kNone; }
      if (!s_lost) { s_lost = true; s_lostAtMs = nowMs; return Action::kNone; }
      if (nowMs - s_lostAtMs >= config::kWifiLostBeforeOwnMs) { s_lost = false; return goOwn(OwnReason::kDropped, nowMs); }
      return Action::kNone;

    case Mode::kOwn:
      if (!s_homeSet) { s_useHomeRequested = false; return Action::kNone; }
      if (homeConnected) {
        if (s_useHomeRequested) {
          s_useHomeRequested = false;
          s_mode = Mode::kHome;
          s_reason = OwnReason::kNone;
          s_homeBack = false;
          s_lost = false;
          return Action::kStopOwn;
        }
        s_homeBack = !s_dismissed;
        return Action::kNone;
      }
      // your Wi-Fi is not joined: no question, and try again now and then
      s_useHomeRequested = false;
      s_homeBack = false;
      s_dismissed = false;
      if (nowMs - s_lastRetryMs >= config::kHomeWifiRetryMs) { s_lastRetryMs = nowMs; return Action::kRetryHome; }
      return Action::kNone;
  }
  return Action::kNone;
}

uint32_t tryNew() {
  s_tryId++;
  s_tryRequested = true;
  return s_tryId;
}

TryState tryState() { return s_tryRequested ? TryState::kTrying : s_try; }
uint32_t tryId()    { return s_tryId; }

const char* tryStateName(TryState t) {
  switch (t) {
    case TryState::kNone:    return "";
    case TryState::kTrying:  return "trying";
    case TryState::kJoined:  return "joined";
    case TryState::kFailed:  return "failed";
  }
  return "";
}

void useHome() { if (s_mode == Mode::kOwn && s_homeBack) s_useHomeRequested = true; }
void stayOwn() { if (s_mode == Mode::kOwn && s_homeBack) { s_dismissed = true; s_homeBack = false; } }

Mode      mode()      { return s_mode; }
OwnReason ownReason() { return s_reason; }
bool      homeBack()  { return s_homeBack; }
bool      homeSet()   { return s_homeSet; }

const char* modeName(Mode m) {
  switch (m) {
    case Mode::kStarting: return "starting";
    case Mode::kHome:     return "home";
    case Mode::kOwn:      return "own";
  }
  return "";
}

const char* reasonName(OwnReason r) {
  switch (r) {
    case OwnReason::kNone:     return "";
    case OwnReason::kNotSet:   return "notSet";
    case OwnReason::kCantJoin: return "cantJoin";
    case OwnReason::kDropped:  return "dropped";
  }
  return "";
}

}  // namespace wifi_mode
