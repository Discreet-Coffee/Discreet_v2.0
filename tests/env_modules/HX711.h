#pragma once
#include <stdint.h>
// fitted() false: no board. Its data pin (16) then reads high with a pull-up, and floats low without one, which looks like "ready".
struct HxFake { static bool& fitted() { static bool f = true; return f; } static bool& ready() { static bool r = true; return r; } static float& units() { static float u = 0; return u; } static float& scale() { static float s = 1; return s; } static int& tares() { static int t = 0; return t; } };
class HX711 { public: void begin(int dt, int) { pinMode(dt, INPUT); } bool is_ready() { return HxFake::fitted() ? HxFake::ready() : pinModes()[16] != INPUT_PULLUP; } void tare(uint8_t) { HxFake::tares()++; } float get_units(uint8_t) { return HxFake::units(); } void set_scale(float s) { HxFake::scale() = s; } };
