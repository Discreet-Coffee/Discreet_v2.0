// ============================================================================
//  temperature.h  -  the thermocouple, the PID controller and the heater
//
//  Reads the temperature every 250 ms, runs the PID, switches the heater (a solid
//  state relay), and knows the brew and steam targets. Also raises:
//    E3 no temperature reading, E6 over-temperature, E7 heater not heating
//  announces "steam ready", and goes back to brew by itself once steaming is over (steam_watch.h).
//
//  Two kinds of temperature are used:
//    sensor  what the thermocouple reads. The heater works in these.
//    display what you see: the sensor value minus the sensor offset (the probe
//            sits away from the water, so it reads higher than the real water).
// ============================================================================
#pragma once

#include <stdint.h>

namespace temperature {

void begin();                       // after settings::load()

// Switches the heater relay off immediately. Safe to call before begin(): used at
// the very start of setup() so the pin is never left floating, and when a Wi-Fi
// update or a file upload starts (the main loop stops while either runs).
void heaterOff();
// For the loop guard (loop_guard.h), from its own task: the relay off, nothing else changed,
// so the loop sets it again at its next PID step once it carries on.
void heaterOffNow();
void update(uint32_t nowMs);        // every pass of the main loop

double displayC();
double targetSensorC();             // what the heater is aiming for now
double targetDisplayC();
bool   heaterOn();
bool   steamMode();                 // the steam target is selected
bool   lockedOut();                 // E6 or E7 has switched the heater off until power-off

// The + and - buttons for brew temperature (change the heater target now, not
// the saved setting). Kept between 10 and 96 as displayed.
void adjustBrewTarget(int deltaC);

// The Brew and Steam buttons. Steam mode also ends by itself: when the steam valve is shut again after
// steaming, and when nobody steams for 10 minutes (steam_watch.h).
void steam(bool on);

// A profile was selected (or Classic): the brew target goes to its temperature
// (the +/- buttons can still nudge it). Steam mode is left alone.
void useBrewDefault();

// The new install test (install_test.h) holds the boiler at its own target (as displayed). Until it
// is cleared, saves, the +/- buttons, Steam and profiles do not move the heater. Clearing goes back
// to the brew target. Every safety check (E3, E6, E7) works the same.
void setTestTarget(double displayC);
void clearTestTarget();

}  // namespace temperature
