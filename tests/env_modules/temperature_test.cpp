#include <Arduino.h>
#include <PID_v1.h>
#include <max6675.h>
#include "buzzer.h"
#include "config.h"
#include "faults.h"
#include "pins.h"
#include "settings.h"
#include "temperature.h"
namespace settings { void fakeSave(const Settings&); Settings& fakeActive(); }
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
namespace C = config;
static uint32_t T = 1000000;
static void step(uint32_t ms, double reading) { for (uint32_t i = 0; i < ms; i++) { ThermoFake::value() = reading; fakeNow() = T++; temperature::update(fakeNow()); buzzer::update(); } }
static int heater() { return pinLevels()[pins::kHeaterSsr]; }
int main() {
  settings::load(); buzzer::begin(); faults::begin(); temperature::begin();
  CHECK(temperature::targetSensorC() == 98 && temperature::targetDisplayC() == 90, "brew target = 90 + offset 8");
  CHECK(pinModes()[pins::kHeaterSsr] == OUTPUT && heater() == LOW, "the heater relay's pin is driven, and off: not left floating");
  CHECK(PidFake::mode() == AUTOMATIC && PidFake::tunings()[0] == 75 && PidFake::tunings()[1] == 3 && PidFake::tunings()[2] == 40, "the PID runs, with Kp, Ki and Kd each in its own place");

  printf("Heater drive (output threshold 127, same as the prototype):\n");
  PidFake::forced() = 126; step(300, 50); CHECK(heater() == LOW, "output 126 = heater off");
  PidFake::forced() = 127; step(300, 50); CHECK(heater() == HIGH, "output 127 = heater on");
  PidFake::forced() = 255; step(300, 50); CHECK(heater() == HIGH, "output 255 = heater on");
  PidFake::forced() = 0; step(300, 50); CHECK(heater() == LOW, "output 0 = heater off");
  PidFake::forced() = 255; step(300, 165); CHECK(heater() == HIGH && !temperature::lockedOut(), "165 C is allowed now (the prototype forced the heater off above 160)");
  step(300, 170.0); CHECK(heater() == HIGH && !faults::isActive(FaultCode::kOverTemperature), "exactly 170 C is not over-temperature");

  printf("E3 no temperature reading:\n");
  PidFake::forced() = 255; step(300, 60); CHECK(heater() == HIGH, "heater on with a good reading");
  step(260, NAN); CHECK(heater() == LOW && !faults::isActive(FaultCode::kNoTemperature), "one bad reading: heater off at once, no error yet");
  step(600, NAN); CHECK(faults::isActive(FaultCode::kNoTemperature), "three bad readings in a row raise E3");
  step(500, 60); CHECK(heater() == LOW && faults::isActive(FaultCode::kNoTemperature), "good readings return but the heater stays off for 5 seconds");
  step(5200, 60); CHECK(!faults::isActive(FaultCode::kNoTemperature) && heater() == HIGH, "E3 clears after 5 seconds of good readings and the heater resumes");
  for (int i = 0; i < 10; i++) { step(250, NAN); step(250, 60); } CHECK(!faults::isActive(FaultCode::kNoTemperature) && heater() == HIGH, "single bad readings with good ones between them never add up to E3");
  step(260, -3.0); step(600, -3.0); CHECK(faults::isActive(FaultCode::kNoTemperature), "a negative reading counts as no reading");
  step(6000, 60); CHECK(!faults::isActive(FaultCode::kNoTemperature), "recovered again");
  // MC-01 (audit 2026-12-16): the MAX6675 library gives NaN only for an open thermocouple. With its data
  // line stuck low it reads all zeros, which it returns as exactly 0.0 C: that must not drive the heater.
  PidFake::forced() = 255; step(300, 60); CHECK(heater() == HIGH, "heater on again with a good reading");
  step(260, 0.0); CHECK(heater() == LOW, "a reading of exactly 0.0 C turns the heater off at once");
  step(600, 0.0); CHECK(faults::isActive(FaultCode::kNoTemperature), "exactly 0.0 C (data line stuck low) counts as no reading: E3");
  step(6000, 60); CHECK(!faults::isActive(FaultCode::kNoTemperature), "recovered again");

  printf("E6 over-temperature (latched):\n");
  step(300, 170.5); CHECK(faults::isActive(FaultCode::kOverTemperature) && temperature::lockedOut() && heater() == LOW, "above 170 C: E6 raised, heater off");
  step(5000, 60); CHECK(faults::isActive(FaultCode::kOverTemperature) && heater() == LOW, "stays locked out after cooling down");
  temperature::steam(true); step(1000, 60); CHECK(heater() == LOW, "and STEAM does not get round it"); temperature::steam(false);
  faults::begin(); CHECK(!temperature::lockedOut(), "only a power cycle (begin) releases it");

  printf("E7 heater not heating:\n");
  faults::begin(); temperature::begin(); PidFake::forced() = 255; step(C::kHeaterTestMs - 2000, 60); CHECK(!faults::isActive(FaultCode::kHeaterNotHeating), "no error before 5 minutes");
  step(3000, 60.2); CHECK(faults::isActive(FaultCode::kHeaterNotHeating) && heater() == LOW, "full output for 5 minutes with no rise: E7, heater off");
  faults::begin(); temperature::begin(); PidFake::forced() = 255; double t = 30; uint32_t until = T + C::kHeaterTestMs + 5000; while (T < until) { t += 0.01; step(100, t); }
  CHECK(!faults::isActive(FaultCode::kHeaterNotHeating), "a normal warm-up (rising 6 C a minute) never raises E7");
  faults::begin(); temperature::begin(); PidFake::forced() = 100; step(C::kHeaterTestMs + 5000, 60); CHECK(!faults::isActive(FaultCode::kHeaterNotHeating), "output below 250 never counts");

  printf("Steam ready beep and the targets:\n");
  faults::begin(); buzzer::silence(); settings::load(); temperature::begin(); PidFake::forced() = 0;
  size_t e0 = edges().size(); step(300, 139); step(2000, 139); CHECK(edges().size() == e0, "not in steam mode: never a beep"); step(300, 100);
  temperature::steam(true); step(300, 100); CHECK(edges().size() == e0, "STEAM, at 100 C: no beep (steam target is 143)");
  e0 = edges().size(); step(300, 139); step(8000, 139); int beeps = 0; for (size_t i = e0; i < edges().size(); i++) if (edges()[i].level == 1) beeps++;
  CHECK(beeps == 1, "above steam target minus 5: steam ready (good news 4, renumbered 2026-12-02), once");
  e0 = edges().size(); step(8000, 142); CHECK(edges().size() == e0, "no second beep while it stays hot");
  temperature::steam(false); step(300, 128); temperature::steam(true); step(300, 139); step(8000, 139); beeps = 0; for (size_t i = e0; i < edges().size(); i++) if (edges()[i].level == 1) beeps++;
  CHECK(beeps == 1, "STEAM tapped again while it is still hot: it beeps again when it is ready (2026-12-27; before, only after it had fallen 20 C)");
  temperature::steam(true); CHECK(temperature::targetSensorC() == 143 && temperature::steamMode(), "Steam: target = 135 + 8");
  temperature::steam(false); CHECK(temperature::targetSensorC() == 98 && !temperature::steamMode(), "Brew: back to 90 + 8");
  temperature::adjustBrewTarget(3); CHECK(temperature::targetDisplayC() == 93 && temperature::targetSensorC() == 101, "+3 buttons: 93 displayed");
  temperature::adjustBrewTarget(500); CHECK(temperature::targetDisplayC() == 96, "limited to 96");
  temperature::adjustBrewTarget(-500); CHECK(temperature::targetDisplayC() == 10, "limited to 10");
  temperature::adjustBrewTarget(83); temperature::steam(true); temperature::steam(false); CHECK(temperature::targetDisplayC() == 93, "Brew returns to the adjusted temperature");
  // the brew temperature buttons are ignored while steaming (the prototype dropped the target into the brew range)
  { temperature::steam(true); const double steamTarget = temperature::targetDisplayC(); temperature::adjustBrewTarget(1);
    CHECK(temperature::targetDisplayC() == steamTarget && temperature::steamMode(), "+ while steaming is ignored: the steam target stays");
    temperature::steam(false); CHECK(temperature::targetDisplayC() == 93, "and Brew returns to the brew temperature as it was"); }
  // a save puts the target back to the saved brew temperature and refreshes steam
  Settings s = settings::active(); s.brewTempC = 88; s.steamTempC = 140; s.tempOffsetC = 9; s.pidKp = 61; s.pidKi = 2; s.pidKd = 33; settings::fakeSave(s);
  step(10, 100); CHECK(temperature::targetSensorC() == 97 && !temperature::steamMode(), "after a save: target = new brew temp + new offset, steam mode off"); CHECK(PidFake::tunings()[0] == 61 && PidFake::tunings()[1] == 2 && PidFake::tunings()[2] == 33, "and the PID gets the new values");
  temperature::steam(true); CHECK(temperature::targetSensorC() == 149, "steam target follows the saved steam temp and offset");

  printf("The new install test's own target (V2.4.0):\n");
  { const double before = temperature::targetSensorC(); temperature::setTestTarget(40);
    CHECK(temperature::targetDisplayC() == 40 && !temperature::steamMode(), "its target, and steam mode ends");
    temperature::steam(true); temperature::adjustBrewTarget(3); temperature::useBrewDefault(); settings::fakeSave(settings::fakeActive()); step(300, 60);
    CHECK(temperature::targetDisplayC() == 40 && !temperature::steamMode(), "nothing else moves it");
    temperature::clearTestTarget(); CHECK(temperature::targetSensorC() != before && !temperature::steamMode() && temperature::targetDisplayC() == settings::active().brewTempC, "cleared: the brew target"); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All temperature checks passed\n", failures); return failures ? 1 : 0;
}
