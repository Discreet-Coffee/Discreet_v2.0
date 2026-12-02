#include <Arduino.h>
#include <string>
#include "buzzer.h"
#include "config.h"
#include "faults.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
namespace C = config;
// run the beeper for a while, return how many sound segments (beeps) were produced
static int beeps(uint32_t ms) { size_t before = edges().size(); uint32_t start = fakeNow();
  while ((uint32_t)(fakeNow() - start) < ms) { buzzer::update(); faults::update(fakeNow()); fakeNow() += 1; }
  int n = 0; for (size_t i = before; i < edges().size(); i++) if (edges()[i].level == 1) n++; return n; }
int main() {
  buzzer::begin(); faults::begin();
  // raise: logged once, beeps start at once (E3 = long long + 3 short = 5 beeps)
  faults::raise(FaultCode::kNoTemperature);
  CHECK(faults::isActive(FaultCode::kNoTemperature) && faults::current() == FaultCode::kNoTemperature, "E3 active");
  faults::raise(FaultCode::kNoTemperature);
  CHECK(beeps(8000) == 5, "E3 sounds long, long, short, short, short once at the start");
  // repeats every 10 s while active
  int n = beeps(11000); CHECK(n == 5, "E3 repeats once, 10 seconds after it was raised");
  beeps(8000);                                  // let the repeat finish
  faults::clear(FaultCode::kNoTemperature);
  CHECK(!faults::isActive(FaultCode::kNoTemperature) && faults::current() == FaultCode::kNone, "E3 cleared");
  CHECK(beeps(C::kErrorRepeatMs + 3000) == 0, "a cleared error is silent");
  // once-only errors do not repeat
  faults::raise(FaultCode::kNoSdCard); CHECK(beeps(30000) == 2 + 5, "E5 (no SD) sounds once: 2 long + 5 short, and never repeats");
  faults::raise(FaultCode::kNoWifi); CHECK(beeps(30000) == 2 + 4, "E4 (no Wi-Fi) sounds once");
  faults::raise(FaultCode::kUpdateFailed); CHECK(beeps(30000) == 2 + 9, "E9 (update failed) sounds once");
  // latched errors cannot be cleared
  faults::raise(FaultCode::kOverTemperature); CHECK(faults::isLatched(FaultCode::kOverTemperature), "E6 is latched");
  faults::clear(FaultCode::kOverTemperature); CHECK(faults::isActive(FaultCode::kOverTemperature), "E6 stays after clear()");
  faults::raise(FaultCode::kHeaterNotHeating); faults::clear(FaultCode::kHeaterNotHeating); CHECK(faults::isActive(FaultCode::kHeaterNotHeating), "E7 stays after clear()");
  CHECK(faults::current() == FaultCode::kNoWifi, "lowest active number is reported first (E4 is still active)");
  faults::clear(FaultCode::kNoWifi); faults::clear(FaultCode::kNoSdCard); faults::clear(FaultCode::kUpdateFailed);
  CHECK(faults::current() == FaultCode::kOverTemperature, "after clearing the one-off errors, E6 is first");
  CHECK((faults::activeMask() & (1u << 6)) && (faults::activeMask() & (1u << 7)) && !(faults::activeMask() & (1u << 3)), "mask shows active errors only");
  beeps(40000); int n2 = beeps(60000);
  CHECK(n2 >= 3 * ((2 + 6) + (2 + 7)), "both latched errors keep repeating (at least 3 full rounds in 60 seconds)");
  faults::begin(); CHECK(faults::current() == FaultCode::kNone, "begin() (a power cycle) clears latched errors");
  // heads-up and good news sound once
  buzzer::silence(); faults::headsUp(HeadsUpCode::kBluetoothScaleLost); CHECK(beeps(10000) == 2, "H1: one short then one long = 2 beeps");
  faults::goodNews(GoodNews::kSteamReady); CHECK(beeps(10000) == 4, "steam ready = 4 short beeps");
  faults::headsUp(HeadsUpCode::kNone); faults::goodNews(GoodNews::kNone); CHECK(beeps(5000) == 0, "none is silent");
  CHECK(std::string(faults::name(FaultCode::kNoWifi)) == "No Wi-Fi" && std::string(faults::name(HeadsUpCode::kSettingsReset)) == "Settings reset to defaults", "names");
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All faults checks passed\n", failures); return failures ? 1 : 0;
}
