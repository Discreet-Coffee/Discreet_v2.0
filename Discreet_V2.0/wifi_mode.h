// ============================================================================
//  wifi_mode.h  -  which Wi-Fi the machine is on: your home Wi-Fi, or its own
//
//  The machine always works, with or without your Wi-Fi (Skorch's decision,
//  2026-12-09, V2.2.0). If no Wi-Fi is set in config.json, or it can't join it
//  within 10 seconds at start-up, or your Wi-Fi drops for 10 seconds later on, the
//  machine starts its own network, "Discreet Coffee" (config.h). The screen, or a
//  phone, can join that and everything works (the web page is at 192.168.4.1).
//
//  While on its own network it keeps trying your Wi-Fi about once a minute. When
//  your Wi-Fi is back it does NOT switch by itself: it asks ("homeBack" in
//  /api/status), and only closes its own network once someone says yes (the
//  "wifiUseHome" command). "wifiStayOwn" says no, and the question goes away until
//  your Wi-Fi drops and comes back again.
//
//  This file only makes the decisions (so it can be tested on a computer).
//  network.cpp does what it says.
// ============================================================================
#pragma once

#include <stdint.h>

namespace wifi_mode {

enum class Mode : uint8_t {
  kStarting,   // start-up: trying your Wi-Fi
  kHome,       // on your Wi-Fi only
  kOwn,        // its own network is on (and your Wi-Fi too, if it has joined it again)
};

enum class OwnReason : uint8_t {
  kNone,       // not on its own network
  kNotSet,     // no Wi-Fi set in config.json
  kCantJoin,   // couldn't join your Wi-Fi at start-up
  kDropped,    // your Wi-Fi dropped while it was running
};

// What network.cpp should do now.
enum class Action : uint8_t {
  kNone,
  kStartOwn,       // start "Discreet Coffee" (and keep trying your Wi-Fi if one is set)
  kStopOwn,        // close "Discreet Coffee": back on your Wi-Fi only
  kRetryHome,      // try joining your Wi-Fi again
  kTryNew,         // new details from the screen: use them (settings::active()) and join now
};

// New Wi-Fi details sent from the screen (V2.2.1, POST /api/wifi). They are saved first, then
// tried at once while its own network stays on. Joined: if it was on its own network, it
// closes that after kNewWifiHandoverMs (the screen moves too, no question). Not joined within
// kNewWifiTryMs: "failed", and it stays on (or goes back to) its own network.
enum class TryState : uint8_t { kNone, kTrying, kJoined, kFailed };

// Start-up. homeSet: a Wi-Fi name is set in config.json.
void begin(bool homeSet, uint32_t nowMs);

// End of start-up (after trying your Wi-Fi for up to 10 s): your Wi-Fi, or its own network.
Action finishStart(bool homeConnected, uint32_t nowMs);

// Call on every pass of the main loop with whether it is on your Wi-Fi now.
Action update(bool homeConnected, uint32_t nowMs);

// The new details are saved: try them now. Returns the number of this try (/api/status
// "wifi.tryId"), so the screen can tell its own try from an older one.
uint32_t tryNew();
TryState tryState();
uint32_t tryId();
const char* tryStateName(TryState t);   // "", "trying", "joined", "failed"

// From the screen or the web page (commands "wifiUseHome" and "wifiStayOwn").
void useHome();   // yes: switch back to your Wi-Fi (only if it is joined)
void stayOwn();   // no: stay on its own network, and stop asking

Mode      mode();
OwnReason ownReason();
bool      homeBack();   // your Wi-Fi is back: ask whether to switch
bool      homeSet();

const char* modeName(Mode m);            // "starting", "home", "own"
const char* reasonName(OwnReason r);     // "", "notSet", "cantJoin", "dropped"

}  // namespace wifi_mode
