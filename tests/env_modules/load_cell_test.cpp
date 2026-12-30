#include <Arduino.h>
#include <HX711.h>
#include "config.h"
#include "load_cell.h"
#include "pins.h"
#include "settings.h"
namespace settings { Settings& fakeActive(); void fakeSave(const Settings&); }
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
static bool near(float a, float b, float t = 0.001f) { return fabsf(a - b) < t; }
int main() {
  settings::load(); load_cell::begin();
  // nothing connected to the pins (audit S10): the data pin floats unless it has a pull-up
  { HxFake::fitted() = false; uint32_t t = 1000; for (int i = 0; i < 3000; i++) { t += 20; load_cell::step(t); if (load_cell::valid()) break; }
    CHECK(!load_cell::valid() && load_cell::sampleCount() == 0 && HxFake::tares() == 0, "no load cell fitted: none is found, in a whole minute");
    CHECK(pinModes()[pins::kLoadCellData] == INPUT_PULLUP, "the pull-up stays on while there is none");
    HxFake::fitted() = true; HxFake::ready() = false; for (int i = 0; i < 20; i++) { t += 20; load_cell::step(t); }
    HxFake::ready() = true; for (int i = 0; i < 4; i++) { t += 20; load_cell::step(t); }
    HxFake::ready() = false; t += 20; load_cell::step(t); CHECK(HxFake::tares() == 0, "a short dip on the pin is not a board");
    HxFake::ready() = true; for (int i = 0; i < 4; i++) { t += 20; load_cell::step(t); }
    CHECK(HxFake::tares() == 0 && pinModes()[pins::kLoadCellData] == INPUT_PULLUP, "a board that answers is looked at for 0.1 s first"); }
  CHECK(HxFake::scale() == -642.9802f, "begin() gives the HX711 the saved calibration factor");
  CHECK(!load_cell::valid(), "not valid before any reading");
  uint32_t t = 100000; load_cell::step(t);
  CHECK(HxFake::tares() == 1 && !load_cell::valid(), "then the first pass does the one-off boot tare (and is not a reading)");
  CHECK(pinModes()[pins::kLoadCellData] == INPUT, "and the readings are made without the pull-up, as the library wants on an ESP32");
  HxFake::units() = 10; t += 100; load_cell::step(t);
  CHECK(load_cell::valid() && near(load_cell::weightG(), 5.0f) && load_cell::sampleCount() == 1, "first reading is smoothed: 0.5 x 10 = 5");
  for (int i = 0; i < 60; i++) { t += 100; load_cell::step(t); }
  CHECK(near(load_cell::weightG(), 10.0f, 0.01f), "the smoothed weight settles on the real weight");
  load_cell::requestTare(); t += 100; load_cell::step(t);
  CHECK(near(load_cell::weightG(), 0.0f, 0.01f), "tare: the next reading becomes zero");
  HxFake::units() = 15; for (int i = 0; i < 60; i++) { t += 100; load_cell::step(t); }
  CHECK(near(load_cell::weightG(), 5.0f, 0.01f), "after tare, extra weight reads as the difference");
  uint32_t c = load_cell::sampleCount(); HxFake::ready() = false; t += 500; load_cell::step(t);
  CHECK(load_cell::sampleCount() == c && load_cell::valid(), "no new reading: count unchanged, still valid for a while");
  t += 600; load_cell::step(t); CHECK(!load_cell::valid(), "no readings for a second: not valid");
  HxFake::ready() = true; t += 100; load_cell::step(t); CHECK(load_cell::valid(), "valid again when readings return");
  // the same weight for the screens: it stands still until the weight has moved by 0.1 g
  { int odd = 0; auto feed = [&](float g, int n) { for (int k = 0; k < n; k++) { HxFake::units() = g + (++odd % 2 ? 0.05f : -0.05f); t += 100; load_cell::step(t); } };
    feed(10, 60); load_cell::requestTare(); feed(10, 1); CHECK(load_cell::shownG() == 0, "zeroed with the scale");
    feed(10, 60); bool moved = false; const float still = load_cell::shownG(); for (int k = 0; k < 600; k++) { feed(10, 1); if (load_cell::shownG() != still) moved = true; } CHECK(!moved && fabsf(still) < 0.15f, "a good load cell with nothing happening: the number does not move in a minute");
    CHECK(load_cell::noiseG() > 0.02f && load_cell::noiseG() < 0.08f, "and its noise is about 0.05 g");
    feed(110, 40); CHECK(near(load_cell::shownG(), 100.0f, 0.15f), "100 g put on: there"); feed(110.4f, 40); CHECK(near(load_cell::shownG(), 100.4f, 0.15f), "0.4 g more: seen");
    HxFake::units() = 10; for (int i = 0; i < 80; i++) { t += 100; load_cell::step(t); } load_cell::requestTare(); t += 100; load_cell::step(t); HxFake::units() = 15; for (int i = 0; i < 80; i++) { t += 100; load_cell::step(t); } }   // 5 g, for what follows
  // calibration factor changes: weight must not jump
  float before = load_cell::weightG(); Settings s = settings::active(); s.loadCellFactor = -321.4901f; settings::fakeSave(s);
  HxFake::units() = 30; t += 100; load_cell::step(t);   // the amplifier now reports twice the units for the same raw counts
  CHECK(HxFake::scale() == -321.4901f, "the new factor is passed to the amplifier");
  CHECK(near(load_cell::weightG(), before * 2.0f, 0.05f), "no transient: the first reading after the change is already right");
  HxFake::units() = 30; for (int i = 0; i < 80; i++) { t += 100; load_cell::step(t); }
  CHECK(near(load_cell::weightG(), before * 2.0f, 0.1f), "after halving the factor the same load reads double (10 g), with no jump or stray tare from rescaling");
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All load cell checks passed\n", failures); return failures ? 1 : 0;
}
