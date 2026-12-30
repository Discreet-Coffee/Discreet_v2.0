// The water tank (tank.h, Skorch 2026-12-23): counting, remembering, the warning, refilling, and being taught.
#include <Arduino.h>
#include <dimmable_light.h>
#include <sys/stat.h>
#include <math.h>
#include <string>
#include "config.h"
#include "faults.h"
#include "pins.h"
#include "predict.h"
#include "pressure.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "storage.h"
#include "tank.h"
namespace settings { Settings& fakeActive(); }
void fakeLoadCellSample(float); void fakeLoadCellValid(bool); void fakeLoadCellReset(); void fakeBle(bool, float);
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
static bool near(double a, double b, double by) { return fabs(a - b) <= by; }

static double g_bar = 0.8, g_pumped = 0;                   // the pressure, and the water worked out here from the same rule
static void tick(bool brewOn, uint32_t ms = 1) {
  fakeNow() += ms; const uint32_t now = fakeNow();
  pinInputs()[pins::kDimmerSync] = brewOn ? ((now % 10 != 9) ? 0 : 1) : 1;
  analogValues()[pins::kPressureSensor] = (int)(g_bar / 12.0 * 4095);
  scale::update(now); pressure::update(shot::pressureReadable(), now); shot::update(now); tank::update(now);
  if (shot::brewSwitchOn()) g_pumped += predict::flowGPerS(pump::appliedPower(), pressure::bar()) * ms / 1000.0;
}
static void run(long ms, bool brewOn) { for (long i = 0; i < ms; i++) tick(brewOn); }
static void flush(long ms) { g_bar = 0.8; shot::setFlushMode(true); run(ms, true); run(300, false); shot::setFlushMode(false); }   // flat out, no pressure: about 8 g/s
static void useUp(float untilLeftG) { g_bar = 0.8; shot::setFlushMode(true); while (tank::leftG() > untilLeftG) tick(true); run(300, false); shot::setFlushMode(false); }
static std::string file() { FILE* f = fopen((fakeState().root + "/tank.json").c_str(), "r"); if (!f) return ""; char b[200] = ""; size_t n = fread(b, 1, 199, f); b[n] = 0; fclose(f); return b; }
static void put(const char* path, const char* text) { FILE* f = fopen((fakeState().root + path).c_str(), "w"); fputs(text, f); fclose(f); }
static void gone(const char* path) { remove((fakeState().root + path).c_str()); }

int main() {
  char tmpl[] = "/tmp/tankXXXXXX"; fakeState().root = mkdtemp(tmpl); fakeState().mountOk = true; storage::begin();
  settings::load(); settings::setWeighWith(ScaleSource::kNone); pump::begin(); pressure::begin(); shot::begin(); fakeLoadCellReset(); fakeLoadCellValid(false); fakeBle(false, 0); fakeNow() = 500000;
  settings::fakeActive().tankLitres = 2.1f; settings::fakeActive().pidOnly = false; settings::fakeActive().targetWeightG = 100;
  run(200, false);

  const float first = config::kTankFirstRate;       // until it is taught it counts a tenth more than the pump table says
  printf("Counting:\n");
  tank::begin();
  CHECK(tank::watched() && near(tank::leftG(), 2100, 0.1) && !tank::low() && tank::rate() == first, "no file on the card: a full tank");
  { g_bar = 2.6; g_pumped = 0; run(8000, true); g_bar = 7.4; run(17000, true); const float during = tank::leftG(); run(300, false);
    CHECK(g_pumped > 30 && near(2100 - tank::leftG(), g_pumped * first, 0.5) && near(during, tank::leftG(), 1), "a shot: all the water pumped and a tenth more, live while it runs: better early than dry");
    CHECK(file().find("\"countedG\":") != std::string::npos, "saved on the card as the brew switch goes off"); }
  { const float before = tank::leftG(); g_pumped = 0; flush(5000); CHECK(near(before - tank::leftG(), g_pumped * first, 0.5) && g_pumped > 30, "a 5 s flush counts too");
    const float after = tank::leftG(); run(60000, false); CHECK(tank::leftG() == after && DimHistory::last() >= 0, "a minute with the brew switch off: nothing, whatever the pump's last power was");
    tank::begin(); CHECK(near(tank::leftG(), after, 0.2), "a restart remembers it"); }
  { const float before = tank::leftG(); g_bar = 9.6; run(30000, true); run(300, false); CHECK(tank::leftG() <= before + 0.01f && tank::leftG() > before - 60, "a backflush (pressure, hardly any flow) uses little, and never adds water to the tank"); }
  { const float before = tank::leftG(); g_bar = 0.8; shot::setFlushMode(true); run(2000, true); const float two = before - tank::leftG(); tick(true, 60000); const float jump = before - two - tank::leftG(); run(300, false); shot::setFlushMode(false);
    CHECK(jump > 0 && jump <= first * 8.4f * config::kLoopStallMs / 1000.0f + 0.1f, "a pass that took a minute counts only as long as the loop guard lets the pump run"); }

  printf("The warning:\n");
  { useUp(301); CHECK(!tank::low(), "just over 300 g left: no warning"); useUp(299); CHECK(tank::low(), "under 300 g (about 3 shots): it warns");
    settings::fakeActive().tankLitres = 0; CHECK(!tank::watched() && !tank::low(), "a tank size of 0 (plumbed in): never"); settings::fakeActive().tankLitres = 2.1f;
    settings::fakeActive().pidOnly = true; CHECK(!tank::watched() && !tank::low(), "PID only: the machine does not run the pump, so never"); settings::fakeActive().pidOnly = false; }
  { CHECK(tank::refilled() && near(tank::leftG(), 2100, 0.1) && !tank::low(), "refilled: full again"); CHECK(file().find("\"countedG\":0") != std::string::npos, "and saved");
    settings::fakeActive().tankLitres = 0.8f; useUp(201); CHECK(!tank::low(), "a 0.8 l tank with 201 g left: not yet"); useUp(199); CHECK(tank::low(), "a small tank warns at a quarter");
    settings::fakeActive().tankLitres = 3.0f; CHECK(near(tank::leftG(), 3000 - 601, 2) && !tank::low(), "a bigger size typed in: the water used stays the same"); settings::fakeActive().tankLitres = 2.1f; }

  printf("Not empty yet, remind me later (Skorch, 2026-12-27):\n");
  { tank::refilled(); useUp(250); CHECK(tank::low() && tank::mustAsk() && tank::remindIn() == 0, "little left: the next shot asks"); auto shot = [](long ms) { g_bar = 7; run(ms, true); run(300, false); };
    tank::putOff(3); CHECK(tank::low() && !tank::mustAsk() && tank::remindIn() == 3, "remind me in 3 shots: the shot that is waiting goes ahead"); shot(8000); CHECK(tank::remindIn() == 2 && !tank::mustAsk(), "that one is over: the next one goes ahead too");
    flush(3000); CHECK(tank::remindIn() == 2, "a flush is not a shot"); shot(0); CHECK(tank::remindIn() == 2, "nor is a brew switch that pumped nothing"); CHECK(file().find("\"remindIn\":2") != std::string::npos, "it is on the card");
    tank::begin(); CHECK(tank::remindIn() == 2 && tank::low() && !tank::mustAsk(), "switched off and on: it still knows"); shot(8000); CHECK(tank::remindIn() == 1 && !tank::mustAsk(), "the second one goes ahead"); shot(8000); CHECK(tank::remindIn() == 0 && tank::mustAsk(), "and the third one after the question asks again");
    tank::putOff(1); CHECK(!tank::mustAsk(), "remind me next shot: this one goes ahead"); shot(8000); CHECK(tank::mustAsk(), "and the next one asks"); tank::putOff(5); for (int i = 0; i < 4; i++) shot(6000); CHECK(!tank::mustAsk(), "in 5: four more after this one"); shot(6000); CHECK(tank::mustAsk(), "then it asks");
    tank::putOff(5); tank::tellLeft(0); CHECK(tank::remindIn() == 0 && tank::mustAsk(), "it's empty: no more putting off"); tank::putOff(5); tank::refilled(); CHECK(tank::remindIn() == 0 && !tank::mustAsk(), "refilled: that is over, and there is plenty");
    tank::putOff(500); CHECK(tank::remindIn() == config::kTankRemindMax, "never put off for ever"); tank::putOff(-3); CHECK(tank::remindIn() == 0, "nor less than nothing"); }

  printf("Empty is what teaches it:\n");
  { put("/tank.json", "{\"countedG\":0,\"rate\":0.792,\"offsetG\":0,\"table\":0}"); tank::begin(); useUp(250); for (int i = 0; i < 3; i++) { tank::putOff(3); flush(9000); } const float counted = (2100 - tank::leftG()) / tank::rate(); CHECK(tank::low() && tank::leftG() < 100, "not empty yet, for as long as the user says so");
    CHECK(tank::tellLeft(0) && tank::leftG() < 0.5f && near(tank::rate(), 2100 / counted, 0.01), "it's empty: the whole tank has gone for that count"); const float learnt = tank::rate(); tank::refilled(); CHECK(near(tank::rate(), learnt, 0.001) && near(tank::leftG(), 2100, 0.1), "and the next tankful is counted with it");
    put("/tank.json", "{\"countedG\":0,\"rate\":1,\"offsetG\":0}"); tank::begin(); CHECK(tank::rate() == first, "(untaught again, for the checks below)"); }

  printf("Being told how much is really left (touchscreens before V1.5.4):\n");
  { tank::refilled(); useUp(300); const float counted = (2100 - tank::leftG()) / first;
    CHECK(tank::tellLeft(1.0f / 3) && near(tank::leftG(), 700, 0.5) && !tank::low(), "it thought 300 g, a third is left: now 700 g");
    CHECK(near(tank::rate(), 1400 / counted, 0.005), "and it learns that it counts too much");
    tank::begin(); CHECK(near(tank::leftG(), 700, 1) && near(tank::rate(), 1400 / counted, 0.005), "kept through a restart");
    CHECK(tank::tellLeft(0.5f) && near(tank::leftG(), 1050, 0.5) && near(tank::rate(), 1050 / counted, 0.005), "the wrong button first: the second answer replaces it");
    tank::tellLeft(1.0f / 3); tank::refilled(); CHECK(near(tank::leftG(), 2100, 0.1) && near(tank::rate(), 1400 / counted, 0.005), "refilled: the level goes back to full, what it learnt stays");
    g_pumped = 0; flush(200000); CHECK(near(2100 - tank::leftG(), g_pumped * 1400 / counted, 5), "the next tankful is counted with it"); }
  { tank::refilled(); put("/tank.json", "{\"countedG\":0,\"rate\":1,\"offsetG\":0}"); tank::begin(); flush(20000); const float used = 2100 - tank::leftG(); CHECK(used > 100 && used < 500, "early in a tankful");
    tank::tellLeft(2.0f / 3); CHECK(near(tank::leftG(), 1400, 0.5) && tank::rate() == first, "the level is set, but the rate is not learnt from so little");
    const float left = tank::leftG(); g_pumped = 0; flush(5000); CHECK(near(left - tank::leftG(), g_pumped * first, 0.5), "and it carries on from there"); }
  { tank::refilled(); useUp(900); const float counted = (2100 - tank::leftG()) / first; tank::tellLeft(0); CHECK(tank::leftG() < 0.5f && tank::low() && near(tank::rate(), 2100 / counted, 0.01) && tank::rate() > 1.5f, "it ran dry with no warning: it counts too little, and learns that");
    put("/tank.json", "{\"countedG\":0,\"rate\":1,\"offsetG\":0}"); tank::begin(); useUp(100); tank::tellLeft(0.95f); CHECK(near(tank::rate(), config::kTankMinRate, 0.001) && near(tank::leftG(), 1995, 0.5), "nearly full after a whole tankful (it was topped up): the rate is held at its limit, the level is still what they said"); }

  printf("The file on the card:\n");
  { tank::refilled(); useUp(900); tank::tellLeft(0.5f); const float r = tank::rate(); tank::begin(); CHECK(near(tank::leftG(), 1050, 1) && near(tank::rate(), r, 0.002) && r != first, "read back, with what it learnt");
    predict::Calibration c = predict::calibration(); const predict::Calibration was = c; c.rows[c.rowCount - 1].gPerS += 0.5f; CHECK(predict::setCalibration(c) && tank::rate() == first, "a new pump test changes the table: what was learnt with the old one no longer counts");
    tank::refilled(); useUp(900); tank::tellLeft(0.5f); CHECK(tank::rate() != first && near(tank::leftG(), 1050, 0.5), "and it can be taught again"); predict::setCalibration(was); CHECK(tank::rate() == first, "back to the first table: not mixed up with that one either");
    put("/tank.json", "{\"countedG\":10,\"rate\":1,\"offsetG\":0,\"remindIn\":900}"); tank::begin(); CHECK(tank::remindIn() == config::kTankRemindMax, "a damaged reminder is held at its limit"); put("/tank.json", "{\"countedG\":10,\"rate\":1,\"offsetG\":0}"); tank::begin(); CHECK(tank::remindIn() == 0 && near(tank::leftG(), 2100 - 10 * first, 0.5), "a file from before V2.4.6: no reminder");
    const char* bad[] = {"", "rubbish", "{\"countedG\":-5,\"rate\":1}", "{\"countedG\":5,\"rate\":9}", "{\"rate\":1}"};
    gone("/tank.bak"); gone("/tank.tmp"); for (const char* b : bad) { put("/tank.json", b); tank::begin(); CHECK(near(tank::leftG(), 2100, 0.1) && tank::rate() == first, "a damaged file: it starts full, at the normal rate"); }
    gone("/tank.json"); put("/tank.tmp", "{\"countedG\":300,\"rate\":1,\"offsetG\":0}"); tank::begin(); CHECK(near(tank::leftG(), 2100 - 300 * first, 0.5), "a save cut off part way: the new copy is used");
    storage::end(); fakeState().mountOk = false; storage::begin(); CHECK(!tank::refilled() && near(tank::leftG(), 2100, 0.1), "no card: it says it could not save, and still counts from full"); }

  if (system(("rm -rf " + fakeState().root).c_str()) != 0) printf("(could not delete the test card folder)\n");
  printf(failures ? "%d tank check(s) FAILED\n" : "All tank checks passed\n", failures); return failures ? 1 : 0;
}
