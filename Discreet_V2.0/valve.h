// ============================================================================
//  valve.h  -  the pressure release valve relay
//
//  When the relay is released (switched on) the feed to the solenoid is cut and
//  the pressure is dumped. It is off at power-up and after every shot.
//
//  A relay module switches on with a low signal or with a high one: that is what the
//  jumper marked L and H on it is for, and the valveRelayHigh setting says which (V2.4.8).
//  On L, some 5 V modules never quite switch off: the ESP32's high is only 3.3 V. On H
//  there is no such trouble.
// ============================================================================
#pragma once

namespace valve {

// Must be the first thing the firmware does. The pin is left alone: with no signal the relay
// stays off, whichever way its jumper is. (Driving it now would switch half of them on.)
void begin();

// Which signal switches the relay on: high (jumper on H) or low (jumper on L). The first call, once
// the settings are read, drives the pin: the off level first, then the output. After that it can be
// called at any time.
void setOnHigh(bool onHigh);

void release();            // cut the solenoid feed
void close();              // back to normal
bool isReleased();

// The relay is fitted (the valveRelay setting, V2.4.0). Without it release() does nothing, so the
// pressure reading is not blanked for a valve that never opened. Fitted until told otherwise.
void setFitted(bool fitted);
bool fitted();

}  // namespace valve
