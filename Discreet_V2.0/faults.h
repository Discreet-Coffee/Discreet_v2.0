// Errors, heads-ups and good news: every module reports here. Each beeps once.
// E6 and E7 are latched: only switching the machine off and on clears them.
// All of them go into a short history for the screens (/api/alerts). Ids count up from 1 at power-on, so a display shows what is newer
// than the last id it knows, and a lower id means the machine has restarted.
// Main loop only, except headsUp() and goodNews(), which are safe from tasks.
#pragma once

#include <stdint.h>

#include "types.h"

namespace faults {

void begin();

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
