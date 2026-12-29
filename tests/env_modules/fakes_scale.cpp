// Test doubles for the load cell, the Bluetooth scale and the faults list, with controls for the tests.
#include <vector>
#include "ble_scale.h"
#include "faults.h"
#include "load_cell.h"
#include "settings.h"
struct LC { static float& trueW() { static float w = 0; return w; } static float& offset() { static float o = 0; return o; } static float& w() { static float x = 0; return x; }
  static bool& valid() { static bool v = true; return v; } static uint32_t& count() { static uint32_t c = 1000; return c; } static bool& pending() { static bool p = false; return p; } static bool& pouring() { static bool p = false; return p; } static int& tares() { static int t = 0; return t; } };
struct BLE { static bool& connected() { static bool c = false; return c; } static float& w() { static float x = 0; return x; } static int& tares() { static int t = 0; return t; } static ble_scale::Event& ev() { static ble_scale::Event e = ble_scale::Event::kNone; return e; } };
struct FD { static std::vector<HeadsUpCode>& heads() { static std::vector<HeadsUpCode> v; return v; } static std::vector<GoodNews>& good() { static std::vector<GoodNews> v; return v; } };
namespace load_cell {
  void begin() {} float weightG() { return LC::w(); } bool valid() { return LC::valid(); } uint32_t sampleCount() { return LC::count(); }
  void requestTare() { LC::pending() = true; LC::tares()++; } void step(uint32_t) {} int32_t stackSpareBytes() { return 2000; }
  float shownG() { return LC::w() + 0.25f; } float noiseG() { return 0.046f; } void setPouring(bool on) { LC::pouring() = on; }   // (0.25 more, to tell the two apart)
}
bool fakeLoadCellPouring() { return LC::pouring(); }
void fakeLoadCellSample(float trueWeight) { LC::trueW() = trueWeight; if (LC::pending()) { LC::offset() = trueWeight; LC::pending() = false; } LC::w() = trueWeight - LC::offset(); LC::count()++; }
void fakeLoadCellValid(bool v) { LC::valid() = v; }
int  fakeLoadCellTares() { return LC::tares(); }
void fakeLoadCellReset() { LC::offset() = 0; LC::w() = 0; LC::valid() = true; LC::pending() = false; LC::tares() = 0; }
namespace ble_scale {
  void begin() {} bool connected() { return BLE::connected(); } float weightG() { return BLE::w(); } void requestTare() { BLE::tares()++; }
  Event takeEvent() { Event e = BLE::ev(); BLE::ev() = Event::kNone; return e; } int32_t stackSpareBytes() { return 3000; }
}
void fakeBle(bool connected, float w) { BLE::connected() = connected; BLE::w() = w; }
void fakeBleEvent(ble_scale::Event e) { BLE::ev() = e; }
int  fakeBleTares() { return BLE::tares(); }
static uint16_t g_faultMask = 0;
namespace faults {
  void begin() { g_faultMask = 0; } void update(uint32_t) {} void raise(FaultCode c) { g_faultMask |= (1u << (int)c); } void clear(FaultCode c) { g_faultMask &= ~(1u << (int)c); } bool isActive(FaultCode c) { return (g_faultMask >> (int)c) & 1; } bool isLatched(FaultCode) { return false; } FaultCode current() { for (int n = 1; n <= kHighestFaultCode; n++) if ((g_faultMask >> n) & 1) return (FaultCode)n; return FaultCode::kNone; } uint16_t activeMask() { return g_faultMask; }
  void headsUp(HeadsUpCode c) { FD::heads().push_back(c); } void goodNews(GoodNews c) { FD::good().push_back(c); }
  const char* name(FaultCode) { return "fault"; } const char* name(HeadsUpCode) { return "heads-up"; } const char* name(GoodNews) { return "good news"; }
  const char* advice(FaultCode) { return "fault advice"; } const char* advice(HeadsUpCode) { return "heads-up advice"; }
  // the alert history, filled by the test through fakeAlertEvents()
  static std::vector<AlertEvent>& events() { static std::vector<AlertEvent> v; return v; }
  uint32_t lastEventId() { return events().empty() ? 0 : events().back().id; }
  uint8_t recentEvents(AlertEvent* out, uint8_t max) { uint8_t n = 0; size_t from = events().size() > max ? events().size() - max : 0; for (size_t i = from; i < events().size(); i++) out[n++] = events()[i]; return n; }
  uint32_t raisedAtMs(FaultCode c) { return isActive(c) ? 1000 : 0; }
  uint32_t raisedEventId(FaultCode c) { return isActive(c) ? 43 : 0; }
}
std::vector<HeadsUpCode>& fakeHeadsUps() { return FD::heads(); } std::vector<GoodNews>& fakeGoodNews() { return FD::good(); }
std::vector<AlertEvent>& fakeAlertEvents() { return faults::events(); }
