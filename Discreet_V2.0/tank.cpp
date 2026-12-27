// ============================================================================
//  tank.cpp  -  see tank.h.
// ============================================================================
#include "tank.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>
#include <string.h>

#include "config.h"
#include "predict.h"
#include "pressure.h"
#include "pump.h"
#include "settings.h"
#include "shot.h"
#include "storage.h"

namespace tank {

namespace {

constexpr size_t kTextBytes = 128;   // room for /tank.json

struct Count {
  float countedG = 0;       // water counted since the last refill
  float rate = config::kTankFirstRate;   // real water / water counted
  float offsetG = 0;        // what the rate alone could not explain when the user last said how much is left
  float table = 0;          // which pump table the rate was learnt with (tableMark)
  int   remindIn = 0;       // shots that go ahead without asking, though little is left
};

Count    s_count;
double   s_runG = 0;        // this brew-switch-on, not in the count yet
uint32_t s_lastMs = 0;
bool     s_wasOn = false;
bool     s_isShot = false;  // this brew-switch-on is a shot, not a flush or a test

float limited(float v, float low, float high) { return v < low ? low : (v > high ? high : v); }

float countedG() { return s_count.countedG + static_cast<float>(s_runG); }

// A number that changes when the pump's flow table does: a new pump test, or back to the built-in one.
float tableMark() {
  const predict::Calibration& c = predict::calibration();
  float sum = 0;
  for (uint8_t i = 0; i < c.rowCount; i++) sum += c.rows[i].gPerS * static_cast<float>(c.rows[i].power);
  return roundf(sum);
}

// {"countedG":1234.5,"rate":0.912,"offsetG":0,"table":7654,"remindIn":0}
bool save() {
  JsonDocument doc;
  doc["countedG"] = roundf(countedG() * 10.0f) / 10.0f;
  doc["rate"] = roundf(s_count.rate * 1000.0f) / 1000.0f;
  doc["offsetG"] = roundf(s_count.offsetG * 10.0f) / 10.0f;
  doc["table"] = s_count.table;
  doc["remindIn"] = s_count.remindIn;
  char text[kTextBytes];
  const size_t length = serializeJson(doc, text, sizeof(text));
  const bool saved = storage::writeAtomic(config::kTankFile, config::kTankTempPath, config::kTankBackupPath, text, length);
  if (!saved) Serial.println("[tank] could not save /tank.json on the card");
  return saved;
}

bool parse(const char* text, size_t length, Count& c) {
  JsonDocument doc;
  if (deserializeJson(doc, text, length)) return false;
  c.countedG = doc["countedG"] | -1.0f;
  c.rate = doc["rate"] | 0.0f;
  c.offsetG = doc["offsetG"] | 0.0f;
  c.table = doc["table"] | 0.0f;
  c.remindIn = constrain(doc["remindIn"] | 0, 0, config::kTankRemindMax);   // (not there before V2.4.6)
  return c.countedG >= 0 && c.countedG < 1000000.0f && c.rate >= config::kTankMinRate && c.rate <= config::kTankMaxRate &&
         fabsf(c.offsetG) < 1000000.0f;
}

bool isUsableText(const char* text, size_t length) {
  Count c;
  return parse(text, length, c);
}

}  // namespace

void begin() {
  static const char* const kPaths[] = {config::kTankFile, config::kTankTempPath, config::kTankBackupPath};
  char text[kTextBytes];
  uint8_t used = 0;
  Count c;
  s_count = storage::readFirstValid(kPaths, 3, isUsableText, text, sizeof(text), &used) && parse(text, strlen(text), c) ? c : Count();
  s_runG = 0;
  s_wasOn = false;
  if (watched()) Serial.printf("[tank] about %.1f of %.1f litres left\n", static_cast<double>(leftG()) / 1000.0, static_cast<double>(sizeG()) / 1000.0);
}

void update(uint32_t nowMs) {
  const uint32_t dtMs = nowMs - s_lastMs;
  s_lastMs = nowMs;
  const bool on = shot::brewSwitchOn();            // the pump gets its mains through the brew switch: off = no water, whatever its last power was
  if (on) {
    if (!s_wasOn) s_runG = 0;
    s_isShot = !shot::flushing() && !shot::testRunning();
    const uint32_t onMs = dtMs < config::kLoopStallMs ? dtMs : config::kLoopStallMs;   // as in predict::update()
    s_runG += static_cast<double>(predict::flowGPerS(pump::appliedPower(), pressure::bar())) * onMs / 1000.0;
  } else if (s_wasOn) {
    const bool pumped = s_runG >= 1.0;
    s_count.countedG = countedG();
    s_runG = 0;
    if (pumped && s_isShot && s_count.remindIn > 0) s_count.remindIn--;
    if (pumped && watched()) save();
  }
  s_wasOn = on;
}

bool  watched() { return settings::active().tankLitres > 0 && !settings::active().pidOnly; }
float sizeG()   { return settings::active().tankLitres * 1000.0f; }
float rate()    { return s_count.table == tableMark() ? s_count.rate : config::kTankFirstRate; }
float leftG()   { return limited(sizeG() - (rate() * countedG() + s_count.offsetG), 0.0f, sizeG()); }

bool low() {
  if (!watched()) return false;
  const float part = sizeG() * config::kTankWarnPart;
  return leftG() < (part < config::kTankWarnG ? part : config::kTankWarnG);
}

bool mustAsk()  { return low() && s_count.remindIn == 0; }
int  remindIn() { return s_count.remindIn; }

void putOff(int shots) {                           // (kept on the card when the shot is over, with the water it used)
  s_count.remindIn = constrain(shots, 0, config::kTankRemindMax);
  Serial.printf("[tank] not empty yet: asks again in %d\n", s_count.remindIn);
}

bool refilled() {
  s_count.countedG = 0;
  s_count.offsetG = 0;                             // the rate stays: it belongs to the pump, not to this tankful
  s_count.remindIn = 0;
  s_runG = 0;
  Serial.println("[tank] refilled");
  return save();
}

bool tellLeft(float part) {
  const float usedG = sizeG() * (1.0f - limited(part, 0.0f, 1.0f));
  const float counted = countedG();
  s_count.rate = rate();
  s_count.table = tableMark();
  // Early in a tankful a small misreading of the level would swing the rate, so then only the level is set
  if (counted >= sizeG() * config::kTankLearnPart) s_count.rate = limited(usedG / counted, config::kTankMinRate, config::kTankMaxRate);
  s_count.offsetG = usedG - s_count.rate * counted;   // so exactly this much is left now, whatever the rate
  s_count.remindIn = 0;
  Serial.printf("[tank] told %.2f of the tank is left: rate %.2f\n", static_cast<double>(part), static_cast<double>(s_count.rate));
  return save();
}

}  // namespace tank
