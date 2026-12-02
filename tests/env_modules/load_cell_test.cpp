#include <Arduino.h>
#include <HX711.h>
#include "config.h"
#include "load_cell.h"
#include "settings.h"
namespace settings { Settings& fakeActive(); void fakeSave(const Settings&); }
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
static bool near(float a, float b, float t = 0.001f) { return fabsf(a - b) < t; }
int main() {
  settings::load(); load_cell::begin();
  CHECK(HxFake::scale() == -642.9802f, "begin() gives the HX711 the saved calibration factor");
  CHECK(!load_cell::valid(), "not valid before any reading");
  uint32_t t = 100000; load_cell::step(t);
  CHECK(HxFake::tares() == 1 && !load_cell::valid(), "the first pass does the one-off boot tare (and is not a reading)");
  HxFake::units() = 10; t += 100; load_cell::step(t);
  CHECK(load_cell::valid() && near(load_cell::weightG(), 2.0f) && load_cell::sampleCount() == 1, "first reading is smoothed: 0.2 x 10 = 2");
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
  // calibration factor changes: weight must not jump
  float before = load_cell::weightG(); Settings s = settings::active(); s.loadCellFactor = -321.4901f; settings::fakeSave(s);
  HxFake::units() = 30; t += 100; load_cell::step(t);   // the amplifier now reports twice the units for the same raw counts
  CHECK(HxFake::scale() == -321.4901f, "the new factor is passed to the amplifier");
  CHECK(near(load_cell::weightG(), before * 2.0f, 0.05f), "no transient: the first reading after the change is already right");
  HxFake::units() = 30; for (int i = 0; i < 80; i++) { t += 100; load_cell::step(t); }
  CHECK(near(load_cell::weightG(), before * 2.0f, 0.1f), "after halving the factor the same load reads double (10 g), with no jump or stray tare from rescaling");
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All load cell checks passed\n", failures); return failures ? 1 : 0;
}
