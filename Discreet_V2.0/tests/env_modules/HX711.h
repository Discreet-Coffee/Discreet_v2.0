#pragma once
#include <stdint.h>
struct HxFake { static bool& ready() { static bool r = true; return r; } static float& units() { static float u = 0; return u; } static float& scale() { static float s = 1; return s; } static int& tares() { static int t = 0; return t; } };
class HX711 { public: void begin(int, int) {} bool is_ready() { return HxFake::ready(); } void tare(uint8_t) { HxFake::tares()++; } float get_units(uint8_t) { return HxFake::units(); } void set_scale(float s) { HxFake::scale() = s; } };
