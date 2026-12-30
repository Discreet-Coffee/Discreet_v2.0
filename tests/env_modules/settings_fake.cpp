// A stand-in for the settings module, so the control modules can be tested on their own.
#include "settings.h"
namespace settings {
static Settings s_a; static LiveSettings s_l; static uint32_t s_rev = 0, s_save = 0;
LoadSource load() { s_a = Settings(); s_a.pidKp = 75; s_a.pidKi = 3; s_a.pidKd = 40; s_a.brewTempC = 90; s_a.tempOffsetC = 8; s_a.steamTempC = 135; s_a.targetWeightG = 36; s_a.weightOffsetG = 1; s_a.tankLitres = 2.1f; s_a.loadCellFactor = -642.9802f; s_a.weighWith = ScaleSource::kLoadCell;
  s_l.preinfusionS = 8; s_l.bloomS = 0; s_l.extractionPressureBar = 9; s_l.preinfusionPressureBar = 3; return LoadSource::kDefaults; }
const Settings& saved() { return s_a; } const Settings& active() { return s_a; } const LiveSettings& live() { return s_l; }
uint32_t revision() { return s_rev; } uint32_t saveCount() { return s_save; }
SaveResult saveFromJson(const char*, size_t) { return SaveResult::kSaved; }
bool setLoadCellFactor(float f) { s_a.loadCellFactor = f; s_rev++; return true; }
bool setWeighWith(ScaleSource what) { s_a.weighWith = what; s_rev++; return true; }
bool setValveRelay(bool on) { s_a.valveRelay = on; s_rev++; return true; }
bool setValveRelayHigh(bool high) { s_a.valveRelayHigh = high; s_rev++; return true; }
bool setPredictTrimG(float g) { s_a.predictTrimG = g; s_rev++; return true; }
bool setLogShots(bool on) { s_a.logShots = on || (s_a.weighWith == ScaleSource::kPredict && !s_a.predictLearned); s_rev++; return true; }
bool setPredictLearned(bool done) { s_a.predictLearned = done; s_rev++; return true; }
size_t toJson(char*, size_t, bool) { return 0; }
bool adjust(Id id, int d) { if (id == Id::kTargetWeightG) { s_a.targetWeightG += d; return true; } if (id == Id::kWeightOffsetG) { s_a.weightOffsetG += d; return true; } return false; }
bool adjustLive(LiveId id, int d) { int* t = id == LiveId::kPreinfusionS ? &s_l.preinfusionS : id == LiveId::kBloomS ? &s_l.bloomS : id == LiveId::kExtractionPressureBar ? &s_l.extractionPressureBar : &s_l.preinfusionPressureBar; *t += d; return true; }
// test hooks
void fakeSave(const Settings& s) { s_a = s; s_rev++; s_save++; }
Settings& fakeActive() { return s_a; } LiveSettings& fakeLive() { return s_l; }
}
