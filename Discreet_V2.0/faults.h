// ============================================================================
//  faults.h  -  the list of what is wrong, and what the beeper says about it
//
//  Every module that can detect a problem reports it here, so the rules for
//  beeping, repeating and clearing live in one place.
//
//  Errors (FaultCode, two long beeps then N short):
//    - Beep once when raised (no repeats since 2026-12-03; the screen keeps showing
//      them while they are active). Before that they repeated every kErrorRepeatMs, except the one-off
//      start-up and update errors (E4 no Wi-Fi, E5 no SD card, E9 update failed),
//      which sound once.
//    - E6 (over-temperature) and E7 (heater not heating) are LATCHED. Once
//      raised they cannot be cleared until the machine is turned off and on.
//  Heads-ups and good news sound once each.
//
//  The same events are also kept as a short history for the screen and the web
//  page (/api/alerts): every new error, heads-up and good news gets an id that
//  counts up from 1 at power-on. A display remembers the last id it showed and
//  shows anything newer. If the newest id is lower than the one it remembers,
//  the machine has restarted.
//
//  Calls are only made from the main loop, except headsUp()/goodNews() which are
//  also safe from tasks (they only add a beep to the waiting list and an entry to
//  the history, both under a lock).
// ============================================================================
#pragma once

#include <stdint.h>

#include "types.h"

namespace faults {

void begin();

// Call on every pass of the main loop. Does nothing at present: errors beep once
// (2026-12-03). Kept so a future repeat rule has its place.
void update(uint32_t nowMs);

// An error has been detected. Does nothing if it is already active. The first
// time, it is logged and its beeps start straight away.
void raise(FaultCode code);

// The cause has gone. Ignored for latched errors.
void clear(FaultCode code);

bool      isActive(FaultCode code);
bool      isLatched(FaultCode code);
FaultCode current();                 // the lowest-numbered active error, or kNone
uint16_t  activeMask();              // bit N is set while error number N is active

// One-off messages.
void headsUp(HeadsUpCode code);
void goodNews(GoodNews code);

// The alert history (newest last). recentEvents() copies up to max entries,
// oldest first, and returns how many it copied (at most kAlertHistoryLength).
uint32_t lastEventId();              // 0 until the first event
uint8_t  recentEvents(AlertEvent* out, uint8_t max);
uint32_t raisedAtMs(FaultCode code); // millis() when an active error was raised (0 if not active)
uint32_t raisedEventId(FaultCode code); // the history id of the event that raised it (0 if not active)

// Names for the serial log and the web pages, and one line of advice for each
// error and heads-up (the same wording as docs/beep_cheat_sheet.html).
const char* name(FaultCode code);
const char* name(HeadsUpCode code);
const char* name(GoodNews code);
const char* advice(FaultCode code);
const char* advice(HeadsUpCode code);

}  // namespace faults
