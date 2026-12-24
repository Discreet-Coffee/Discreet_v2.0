// ============================================================================
//  valve.h  -  the pressure release valve relay
//
//  When the relay is released (switched on) the feed to the solenoid is cut and
//  the pressure is dumped. It is off at power-up and after every shot.
// ============================================================================
#pragma once

namespace valve {

// Must be the first thing the firmware does, so the relay can never pulse on
// during start-up. Sets the off level before making the pin an output.
void begin();

void release();            // cut the solenoid feed
void close();              // back to normal
bool isReleased();

// The relay is fitted (the valveRelay setting, V2.4.0). Without it release() does nothing, so the
// pressure reading is not blanked for a valve that never opened. Fitted until told otherwise.
void setFitted(bool fitted);
bool fitted();

}  // namespace valve
