// ============================================================================
//  pins.h  -  every GPIO assignment on the Discreet controller, in one place
//
//  If a wire moves, this is the only file that changes.
//  Board: ESP32 DevKit (ESP-WROOM-32).
// ============================================================================
#pragma once

#include <stdint.h>

namespace pins {

// ---- SD card (SPI) ---------------------------------------------------------
constexpr uint8_t kSdCs   = 32;
constexpr uint8_t kSdMosi = 25;
constexpr uint8_t kSdMiso = 26;
constexpr uint8_t kSdSck  = 33;

// ---- Heater (solid state relay) -------------------------------------------
constexpr uint8_t kHeaterSsr = 13;

// ---- Pump dimmer (zero-cross sync in, thyristor out) ----------------------
constexpr uint8_t kDimmerSync     = 19;   // zero-cross input. LOW = brew switch is on
constexpr uint8_t kDimmerThyristor = 18;  // thyristor gate output

// ---- Thermocouple (MAX6675, SPI) ------------------------------------------
constexpr uint8_t kThermoCs  = 22;
constexpr uint8_t kThermoClk = 23;
constexpr uint8_t kThermoDo  = 21;

// ---- Pressure sensor (0 to 3.3 V analogue) --------------------------------
constexpr uint8_t kPressureSensor = 34;   // ADC1, input only

// ---- Buzzer ----------------------------------------------------------------
constexpr uint8_t kBuzzer = 4;

// ---- Load cell amplifier (HX711) ------------------------------------------
constexpr uint8_t kLoadCellData  = 16;    // DT
constexpr uint8_t kLoadCellClock = 17;    // SCK

// ---- Pressure release valve relay -----------------------------------------
constexpr uint8_t kValveRelay = 27;
// The relay module switches ON when the pin is LOW. Set to false if you fit an
// active-high module.
constexpr bool kValveRelayActiveLow = true;

// ---- Spare pins (for the notes of whoever extends this) ---------------------
//  Free and safe to use:   14
//  Input only (no output): 35, 36, 39
//  Avoid (boot pins):      0, 2, 5, 12, 15

}  // namespace pins
