#include <stdlib.h>
#include <math.h>
#include <string>
#include <string.h>
#include "config.h"
#include "settings.h"
#include "storage.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
static bool near(float a, float b) { return fabsf(a - b) < 0.001f; }

static void put(const char* path, const std::string& s) { FILE* f = fopen((fakeState().root + path).c_str(), "w"); if (f) { fwrite(s.data(), 1, s.size(), f); fclose(f); } }
static std::string get(const char* path) { FILE* f = fopen((fakeState().root + path).c_str(), "r"); if (!f) return ""; std::string s; char b[256]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); return s; }
static bool has(const char* path) { struct stat st; return stat((fakeState().root + path).c_str(), &st) == 0; }
static void wipe() { system(("rm -rf " + fakeState().root + " && mkdir -p " + fakeState().root).c_str()); storage::begin(); }
static bool contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

static const char* kLegacyFile = "{\"ssid\":\"MyNet\",\"password\":\"pw123456\",\"Kp\":80,\"Ki\":6,\"Kd\":55,\"setpoint\":93,\"targetWeight\":40,\"weightOffset\":2,\"offset\":9,\"steamSetpoint\":140,\"PIDonly\":true}";

int main() {
  char tmpl[] = "/tmp/setsdXXXXXX"; fakeState().root = mkdtemp(tmpl);
  using namespace settings;

  printf("Loading:\n");
  { wipe(); LoadSource s = load();
    CHECK(s == LoadSource::kDefaults, "empty card must give defaults");
    const Settings& a = active();
    CHECK(near(a.pidKp, 75) && near(a.pidKi, 3) && near(a.pidKd, 40) && near(a.brewTempC, 90) && near(a.tempOffsetC, 8) &&
          near(a.steamTempC, 135) && near(a.targetWeightG, 36) && near(a.weightOffsetG, 1) && !a.pidOnly && near(a.loadCellFactor, -642.9802f), "default values");
    CHECK(live().preinfusionS == 8 && live().bloomS == 0 && live().extractionPressureBar == 9 && live().preinfusionPressureBar == 3, "live defaults"); }
  { wipe(); put("/config.json", kLegacyFile); LoadSource s = load();
    const Settings& a = saved();
    CHECK(s == LoadSource::kMainFile, "old format file loads normally");
    CHECK(near(a.pidKp, 80) && near(a.pidKi, 6) && near(a.pidKd, 55) && near(a.brewTempC, 93) && near(a.targetWeightG, 40) && near(a.weightOffsetG, 2) &&
          near(a.tempOffsetC, 9) && near(a.steamTempC, 140) && a.pidOnly, "old key names are read");
    CHECK(near(a.loadCellFactor, -642.9802f), "missing new key gets its default");
    CHECK(std::string(a.wifiSsid) == "MyNet" && std::string(a.wifiPassword) == "pw123456", "wifi details from old keys");
    CHECK(near(active().pidKp, 80), "active copy equals saved after load"); }
  { wipe(); put("/config.json", "{\"pidKp\":61,\"Kp\":99,\"targetWeightG\":30,\"targetWeight\":77}"); load();
    CHECK(near(saved().pidKp, 61) && near(saved().targetWeightG, 30), "standard name wins when both are present"); }
  { wipe(); put("/config.json", "{\"Kp\":9999,\"Ki\":5,\"steamSetpoint\":100,\"targetWeight\":-5,\"loadCellFactor\":0,\"Kd\":\"abc\"}"); load();
    const Settings& a = saved();
    CHECK(near(a.pidKp, 75), "Kp over the limit becomes the default, not the limit");
    CHECK(near(a.pidKi, 5), "valid value kept");
    CHECK(near(a.steamTempC, 135), "steam temp under the minimum becomes the default");
    CHECK(near(a.targetWeightG, 36), "negative weight becomes the default");
    CHECK(near(a.loadCellFactor, -642.9802f), "zero load cell factor refused");
    CHECK(near(a.pidKd, 40), "text instead of a number becomes the default"); }

  { wipe(); put("/config.json", "{\"brewTempC\":100.5,\"steamTempC\":151,\"tempOffsetC\":15.5,\"pidKi\":5}"); load(); const Settings& a = saved();
    CHECK(near(a.brewTempC, 90) && near(a.steamTempC, 135) && near(a.tempOffsetC, 8) && near(a.pidKi, 5), "over 100 C to brew, 150 to steam or 15 of offset: refused, the defaults instead"); }

  printf("Recovery order:\n");
  { wipe(); put("/config.tmp", kLegacyFile); LoadSource s = load();
    CHECK(s == LoadSource::kTempFile && near(saved().pidKp, 80), "complete config.tmp is recovered");
    CHECK(has("/config.json") && !has("/config.tmp"), "interrupted save is finished: tmp became the main file"); }
  { wipe(); put("/config.json", std::string(kLegacyFile).substr(0, 60)); put("/config.bak", kLegacyFile); LoadSource s = load();
    CHECK(s == LoadSource::kBackup && near(saved().pidKp, 80), "damaged main file falls back to the backup");
    CHECK(get("/config.json") == kLegacyFile && has("/config.bak"), "main file rebuilt from the backup, backup kept"); }
  { wipe(); put("/config.json", "{\"hello\":1}"); put("/config.bak", kLegacyFile); LoadSource s = load();
    CHECK(s == LoadSource::kBackup, "valid JSON with no settings in it is not accepted"); }

  printf("Saving:\n");
  { wipe(); load(); uint32_t rev = revision(), cnt = saveCount();
    SaveResult r = saveFromJson("{\"pidKp\":99}", 12);
    CHECK(r == SaveResult::kSaved, "partial save accepted");
    CHECK(near(saved().pidKp, 99) && near(active().pidKp, 99) && near(saved().pidKi, 3), "only the sent key changed");
    CHECK(revision() > rev && saveCount() == cnt + 1, "counters move");
    std::string f = get("/config.json");
    CHECK(contains(f, "\"pidKp\":99") && contains(f, "\"brewTempC\":90") && contains(f, "\"loadCellFactor\":-642.98") && contains(f, "\"pidOnly\":false"), "file holds every setting under standard names");
    CHECK(!contains(f, "\"Kp\""), "file has no prototype key names");
    CHECK(contains(f, "\"weighWith\":4") && saved().weighWith == ScaleSource::kNotChosen && !contains(f, "weightOn") && !contains(f, "predictOn"), "what weighs the shots: not chosen yet; the two old switches are gone"); }
  { wipe(); load();
    CHECK(setWeighWith(ScaleSource::kNone) && saved().weighWith == ScaleSource::kNone && active().weighWith == ScaleSource::kNone && contains(get("/config.json"), "\"weighWith\":0"), "a choice is saved at once");
    load(); CHECK(active().weighWith == ScaleSource::kNone, "and it is still there after a restart");
    const char* j = "{\"weighWith\":2}"; CHECK(saveFromJson(j, strlen(j)) == SaveResult::kSaved && active().weighWith == ScaleSource::kLoadCell, "a settings save can change it");
    j = "{\"weighWith\":7}"; CHECK(saveFromJson(j, strlen(j)) == SaveResult::kSavedWithDefaults && active().weighWith == ScaleSource::kNotChosen, "out of range: not chosen");
    wipe(); put("/config.json", "{\"pidKp\":75,\"weightOn\":false}"); load(); CHECK(active().weighWith == ScaleSource::kNone, "an older file with weighing off: off");
    wipe(); put("/config.json", "{\"pidKp\":75,\"weightOn\":true,\"predictOn\":false}"); load(); CHECK(active().weighWith == ScaleSource::kNotChosen, "with it on: not chosen, so a load cell chooses itself"); }
  { wipe(); load(); const char* j = "{\"Kp\":1000,\"Ki\":2,\"offset\":3}";
    SaveResult r = saveFromJson(j, strlen(j));
    CHECK(r == SaveResult::kSavedWithDefaults, "out of range value reported");
    CHECK(near(saved().pidKp, 75) && near(saved().pidKi, 2) && near(saved().tempOffsetC, 3), "bad value defaulted, good ones applied, old key names accepted"); }
  { wipe(); load(); uint32_t cnt = saveCount(); float kp = saved().pidKp;
    CHECK(saveFromJson("not json", 8) == SaveResult::kInvalidJson && near(saved().pidKp, kp) && saveCount() == cnt, "invalid JSON changes nothing");
    CHECK(saveFromJson("[1,2]", 5) == SaveResult::kInvalidJson, "a JSON list is not settings"); }
  { wipe(); load(); std::string s32(32, 'a'), s33(33, 'a'), p63(63, 'b'), p64(64, 'b');
    std::string j1 = "{\"wifiSsid\":\"" + s32 + "\",\"wifiPassword\":\"" + p63 + "\"}"; CHECK(saveFromJson(j1.c_str(), j1.size()) == SaveResult::kSaved && std::string(saved().wifiSsid) == s32 && std::string(saved().wifiPassword) == p63, "limit length wifi details accepted");
    std::string j2 = "{\"ssid\":\"" + s33 + "\",\"password\":\"" + p64 + "\"}"; CHECK(saveFromJson(j2.c_str(), j2.size()) == SaveResult::kSavedWithDefaults && std::string(saved().wifiSsid) == s32 && std::string(saved().wifiPassword) == p63, "too long wifi details refused, old ones kept"); }
  { wipe(); load();
    CHECK(!setLoadCellFactor(0) && !setLoadCellFactor(NAN) && !setLoadCellFactor(1e9f), "bad factors refused");
    CHECK(setLoadCellFactor(-700.5f) && near(active().loadCellFactor, -700.5f) && contains(get("/config.json"), "-700.5"), "good factor stored and saved"); }
  { wipe(); load(); storage::end();
    SaveResult r = saveFromJson("{\"pidKp\":120}", 13);
    CHECK(r == SaveResult::kWriteFailed && near(active().pidKp, 120), "no card: reported, value still in force");
    storage::begin(); }

  printf("Buttons:\n");
  { wipe(); load();
    CHECK(adjust(Id::kTargetWeightG, 1) && near(active().targetWeightG, 37) && near(saved().targetWeightG, 36), "button changes active only");
    for (int i = 0; i < 200; i++) adjust(Id::kTargetWeightG, 1);  CHECK(near(active().targetWeightG, 100), "target weight stops at 100");
    for (int i = 0; i < 200; i++) adjust(Id::kTargetWeightG, -1); CHECK(near(active().targetWeightG, 0), "target weight stops at 0");
    for (int i = 0; i < 50; i++) adjust(Id::kWeightOffsetG, 1);   CHECK(near(active().weightOffsetG, 20) && near(saved().weightOffsetG, 1), "weight offset button goes to 20 (wider than the saved limit of 10)");
    CHECK(!adjust(Id::kPidKp, 1), "settings without a button are refused");
    saveFromJson("{\"targetWeightG\":33,\"weightOffsetG\":2}", 38);
    CHECK(near(active().targetWeightG, 33) && near(active().weightOffsetG, 2), "a save overrides button changes for the keys it holds"); }
  { wipe(); load();
    for (int i = 0; i < 50; i++) adjustLive(LiveId::kPreinfusionS, 1);          CHECK(live().preinfusionS == 20, "pre-infusion stops at 20");
    for (int i = 0; i < 50; i++) adjustLive(LiveId::kBloomS, -1);               CHECK(live().bloomS == 0, "bloom stops at 0");
    for (int i = 0; i < 50; i++) adjustLive(LiveId::kExtractionPressureBar, 1); CHECK(live().extractionPressureBar == 12, "pressure stops at 12");
    for (int i = 0; i < 50; i++) adjustLive(LiveId::kExtractionPressureBar, -1);CHECK(live().extractionPressureBar == 3, "pressure stops at 3");
    for (int i = 0; i < 50; i++) adjustLive(LiveId::kPreinfusionPressureBar, 1);CHECK(live().preinfusionPressureBar == 9, "pre-infusion pressure stops at 9"); }

  printf("JSON out:\n");
  { wipe(); put("/config.json", kLegacyFile); load(); char buf[config::kConfigJsonBytes];
    size_t n = toJson(buf, sizeof(buf), true); std::string legacy(buf, n);
    CHECK(contains(legacy, "\"Kp\":80") && contains(legacy, "\"setpoint\":93") && contains(legacy, "\"PIDonly\":true") && contains(legacy, "\"ssid\":\"MyNet\""), "prototype key names for the old screen");
    CHECK(!contains(legacy, "loadCellFactor") && !contains(legacy, "pidKp"), "prototype output has no new keys");
    n = toJson(buf, sizeof(buf), false); std::string standard(buf, n);
    CHECK(contains(standard, "\"pidKp\":80") && contains(standard, "\"loadCellFactor\"") && contains(standard, "\"wifiSsid\""), "standard key names");
    char tiny[10]; CHECK(toJson(tiny, sizeof(tiny), false) == 0, "buffer too small is reported");
    // round trip: what we write can be read back to the same settings
    Settings before = saved(); put("/config.json", standard); load();
    CHECK(near(saved().pidKp, before.pidKp) && near(saved().brewTempC, before.brewTempC) && saved().pidOnly == before.pidOnly && std::string(saved().wifiSsid) == before.wifiSsid && near(saved().loadCellFactor, before.loadCellFactor), "round trip"); }

  printf("Predicted weight's first learning keeps LOG SHOTS on (Skorch, 2026-12-21):\n");
  { wipe(); put("/config.json", "{\"pidKp\":50,\"valveRelay\":true}"); load();   // it needs the valve relay (V2.4.0)
    const char on[] = "{\"weighWith\":3}";
    saveFromJson(on, strlen(on));
    CHECK(active().weighWith == ScaleSource::kPredict && active().logShots && saved().logShots, "predicted weight on for the first time: learning comes on with it");
    const char off[] = "{\"logShots\":false}";
    saveFromJson(off, strlen(off));
    CHECK(active().logShots && saved().logShots, "and cannot be switched off before the first 5 shots");
    setLogShots(false);
    CHECK(active().logShots, "nor through LOG SHOTS");
    put("/config.json", "{\"predictOn\":true,\"logShots\":false}"); load();
    CHECK(saved().logShots, "a card file with it off is read as on");
    setPredictLearned(true);
    CHECK(setLogShots(false) && !active().logShots && !saved().predictLearned == false, "after the first 5: off whenever");
    load();
    CHECK(saved().predictLearned && !saved().logShots, "and that is kept through a restart"); }

  printf("Power cut during a save (cut before every operation and mid-write):\n");
  { int cuts = 0, defaultsSeen = 0;
    for (long cut = 0; cut < 40; cut++) {
      wipe(); put("/config.json", "{\"pidKp\":50}"); put("/config.bak", "{\"pidKp\":40}"); load();
      fakeState().ops = 0; fakeState().cutAt = cut; bool done = false;
      try { saveFromJson("{\"pidKp\":99}", 12); done = true; } catch (const PowerCut&) { cuts++; }
      fakeState().cutAt = -1;
      LoadSource s = load();                       // reboot
      if (s == LoadSource::kDefaults) { defaultsSeen++; }
      float kp = saved().pidKp;
      if (!(near(kp, 50) || near(kp, 99))) { printf("FAIL: cut %ld gave Kp=%.1f\n", cut, kp); failures++; }
      if (done) { CHECK(near(kp, 99) && s == LoadSource::kMainFile, "completed save must load as the new settings"); break; }
    }
    CHECK(defaultsSeen == 0, "never fall back to defaults when a copy existed");
    printf("  cut at %d points, defaults never used, result always the old or the new setting\n", cuts); }

  printf("The 3-way valve relay, and starting in Maintenance (V2.4.0):\n");
  { wipe(); load(); CHECK(std::string(active().profile) == "Maintenance" && !active().valveRelay && near(active().brewTempC, 90), "no settings: Maintenance, relay not fitted, Classic still 90 C");
    wipe(); put("/config.json", kLegacyFile); load(); CHECK(active().profile[0] == 0, "an old file with no profile in it: Classic, as before");
    put("/config.json", "{\"pidKp\":75,\"profile\":\"Turbo Shot\"}"); load(); CHECK(std::string(active().profile) == "Turbo Shot", "a file with one keeps it");
    wipe(); put("/config.json", "{\"predictOn\":true,\"predictLearned\":true}"); load(); CHECK(active().valveRelay && active().weighWith == ScaleSource::kPredict, "from before V2.4.0 with predicted weight on: the relay must be fitted");
    wipe(); put("/config.json", "{\"predictOn\":true,\"valveRelay\":false}"); load(); CHECK(!active().valveRelay && active().weighWith != ScaleSource::kPredict, "no relay: predicted weight stays off");
    CHECK(setValveRelay(true) && active().valveRelay && active().weighWith != ScaleSource::kPredict && contains(get("/config.json"), "\"valveRelay\":true"), "switched on: saved at once");
    CHECK(!active().valveRelayHigh && contains(get("/config.json"), "\"valveRelayHigh\":false"), "its jumper: on L unless told otherwise (V2.4.8), so a machine that is updated carries on as it was");
    CHECK(setValveRelayHigh(true) && active().valveRelayHigh && contains(get("/config.json"), "\"valveRelayHigh\":true"), "on H: saved at once"); load(); CHECK(active().valveRelayHigh && active().valveRelay, "and still there after a restart");
    CHECK(setValveRelayHigh(false) && !active().valveRelayHigh, "and back to L");
    const char* j = "{\"weighWith\":3}"; saveFromJson(j, strlen(j)); CHECK(active().weighWith == ScaleSource::kPredict, "now predicted weight can go on");
    CHECK(setValveRelay(false) && active().weighWith != ScaleSource::kPredict && saved().weighWith != ScaleSource::kPredict, "relay off takes predicted weight with it"); saveFromJson(j, strlen(j)); CHECK(active().weighWith != ScaleSource::kPredict, "and it cannot be switched on without it");
    std::string longest = "{\"wifiSsid\":\"" + std::string(32, '\"').replace(0, 32, std::string(32, 'W')) + "\",\"wifiPassword\":\"" + std::string(63, 'P') + "\",\"profile\":\"" + std::string(40, 'N') + "\",\"loadCellFactor\":-12345.678,\"pidKi\":123.4567}";
    CHECK(saveFromJson(longest.c_str(), longest.size()) == SaveResult::kSaved, "the longest settings still fit the file"); }

  system(("rm -rf " + fakeState().root).c_str());
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "\nAll settings checks passed\n", failures);
  return failures ? 1 : 0;
}
