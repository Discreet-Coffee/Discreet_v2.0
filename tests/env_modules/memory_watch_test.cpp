// Memory watch (H7 "Memory low", added 2026-12-04): sounds once per power-on when memory runs low.
#include <Arduino.h>
#include <vector>
#include "config.h"
#include "memory_watch.h"
#include "types.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
std::vector<HeadsUpCode>& fakeHeadsUps();
static int h7Count() { int n = 0; for (HeadsUpCode c : fakeHeadsUps()) if (c == HeadsUpCode::kMemoryLow) n++; return n; }
static void run(uint32_t ms) { uint32_t end = fakeNow() + ms; while (fakeNow() < end) { fakeNow() += 10; memory_watch::update(fakeNow()); } }
int main() {
  namespace C = config;
  fakeHeadsUps().clear(); fakeNow() = 1000;
  // normal running (fakes: 120 KB lowest, loop 1.5 KB spare, scale tasks 2 to 3 KB): silent
  run(60000); CHECK(h7Count() == 0 && !memory_watch::warned(), "no H7 while memory is healthy");
  // the limits, one at a time
  memory_watch::Readings r; r.lowestFreeHeapBytes = 100000; r.loopStackSpareBytes = 1500; r.scaleStackSpareBytes = 3000; r.loadCellStackSpareBytes = 2000;
  CHECK(!memory_watch::isLow(r), "healthy readings are not low");
  r.lowestFreeHeapBytes = C::kMemoryLowHeapBytes; CHECK(!memory_watch::isLow(r), "exactly 20 KB is not low");
  r.lowestFreeHeapBytes = C::kMemoryLowHeapBytes - 1; CHECK(memory_watch::isLow(r), "under 20 KB is low");
  r.lowestFreeHeapBytes = 100000; r.loopStackSpareBytes = C::kMemoryLowStackBytes - 1; CHECK(memory_watch::isLow(r), "main loop stack under 0.5 KB is low");
  r.loopStackSpareBytes = 1500; r.scaleStackSpareBytes = 100; CHECK(memory_watch::isLow(r), "Bluetooth scale stack under 0.5 KB is low");
  r.scaleStackSpareBytes = 3000; r.loadCellStackSpareBytes = 100; CHECK(memory_watch::isLow(r), "load cell stack under 0.5 KB is low");
  r.loadCellStackSpareBytes = -1; r.scaleStackSpareBytes = -1; CHECK(!memory_watch::isLow(r), "a task that is not running is ignored");
  // the free memory dips: H7 once, and only once per power-on
  fakeMinFreeHeap() = 19000; run(1500); CHECK(h7Count() == 1 && memory_watch::warned(), "H7 when the lowest free memory drops under 20 KB");
  run(120000); fakeLoopStackSpare() = 100; run(5000); CHECK(h7Count() == 1, "H7 sounds only once per power-on");
  fakeMinFreeHeap() = 120000; fakeLoopStackSpare() = 1500;
  printf("%s\n", failures ? "memory watch: FAILED" : "memory watch: H7 once when memory runs low, silent otherwise"); return failures ? 1 : 0;
}
