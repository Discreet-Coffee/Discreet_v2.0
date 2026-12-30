// The 3-way valve relay. Switched on, it cuts the solenoid's power and the pressure is dumped. Off at power-up and after every shot.
// Its jumper (L or H) says which signal switches it on: the valveRelayHigh setting. On L some 5 V modules never quite switch off.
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

// The relay is fitted (the valveRelay setting). Without it release() does nothing, so the
// pressure reading is not blanked for a valve that never opened. Fitted until told otherwise.
void setFitted(bool fitted);
bool fitted();

}  // namespace valve
