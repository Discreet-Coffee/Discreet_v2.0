#include <stdlib.h>
#include <string>
#include "storage.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } } while (0)

// text that is only "valid" when complete: starts with { and ends with }
static bool isJsonish(const char* t, size_t n) { return n >= 2 && t[0] == '{' && t[n - 1] == '}'; }
static std::string makeData(const char* tag) { return std::string("{\"gen\":\"") + tag + "\",\"pad\":\"" + std::string(180, 'x') + "\",\"ok\":true}"; }

static void put(const char* path, const std::string& s) { FILE* f = fopen((fakeState().root + path).c_str(), "w"); if (f) { fwrite(s.data(), 1, s.size(), f); fclose(f); } }
static bool has(const char* path) { struct stat st; return stat((fakeState().root + path).c_str(), &st) == 0; }
static void wipe() { system(("rm -rf " + fakeState().root + " && mkdir -p " + fakeState().root).c_str()); }

static const char* kMain = "/config.json"; static const char* kTmp = "/config.tmp"; static const char* kBak = "/config.bak";

// what the settings module will do at start-up
static bool recover(std::string* out, int* idx) {
  const char* paths[] = {kMain, kTmp, kBak}; char buf[512]; uint8_t used = 0;
  if (!storage::readFirstValid(paths, 3, isJsonish, buf, sizeof(buf), &used)) return false;
  *out = buf; *idx = used; return true;
}

static void powerCutSweep(const char* name, bool hasMain, bool hasBak) {
  std::string OLD = makeData("OLD"), OLDER = makeData("OLDER"), NEW = makeData("NEW");
  int cutsTried = 0, lostEverything = 0;
  for (long cut = 0; cut < 40; cut++) {
    wipe();
    if (hasMain) put(kMain, OLD);
    if (hasBak) put(kBak, OLDER);
    fakeState().ops = 0; fakeState().cutAt = cut;
    bool completed = false;
    try { completed = storage::writeAtomic(kMain, kTmp, kBak, NEW.c_str(), NEW.size()); } catch (const PowerCut&) { cutsTried++; }
    fakeState().cutAt = -1;                         // power is back
    std::string got; int idx = -1;
    bool found = recover(&got, &idx);
    if (!found) {
      // allowed only when there never was a complete copy to lose (very first save, cut before the new file was complete)
      if (hasMain || hasBak) { printf("FAIL: %s cut=%ld lost every copy\n", name, cut); failures++; }
      lostEverything++;
    } else {
      bool ok = (got == NEW) || (hasMain && got == OLD);
      if (!ok) { printf("FAIL: %s cut=%ld recovered unexpected content (idx %d)\n", name, cut, idx); failures++; }
    }
    if (completed) { CHECK(found && got == NEW && idx == 0, "completed save must leave NEW in config.json"); CHECK(!has(kTmp), "temp file must be gone after a completed save"); break; }
  }
  printf("  %-44s power cut tried at %2d points, copies lost at %d\n", name, cutsTried, lostEverything);
}

int main() {
  char tmpl[] = "/tmp/storsdXXXXXX"; fakeState().root = mkdtemp(tmpl);
  storage::begin();

  printf("Power-cut sweeps (cut before every file operation, and in the middle of every write):\n");
  powerCutSweep("existing config + backup", true, true);
  powerCutSweep("existing config, no backup", true, false);
  powerCutSweep("first ever save (nothing on the card)", false, false);

  printf("Other checks:\n");
  { // damaged main file falls back to the backup
    wipe(); std::string OLD = makeData("OLD"); put(kMain, OLD.substr(0, 90)); put(kBak, OLD);
    std::string got; int idx = -1; CHECK(recover(&got, &idx) && got == OLD && idx == 2, "damaged config.json must fall back to config.bak"); }
  { // missing main but complete tmp is recovered
    wipe(); std::string N = makeData("NEW"); put(kTmp, N);
    std::string got; int idx = -1; CHECK(recover(&got, &idx) && got == N && idx == 1, "complete config.tmp must be recovered when config.json is missing"); }
  { // a second save after recovery works and replaces the backup
    wipe(); put(kMain, makeData("A")); put(kBak, makeData("B"));
    std::string C = makeData("C"); CHECK(storage::writeAtomic(kMain, kTmp, kBak, C.c_str(), C.size()), "save must succeed");
    std::string got; int idx; recover(&got, &idx); CHECK(got == C, "new config in place");
    char buf[512]; storage::readText(kBak, buf, sizeof(buf), nullptr); CHECK(std::string(buf) == makeData("A"), "backup must be the previous config"); }
  { // read limits
    wipe(); put("/big.txt", std::string(100, 'a')); char small[50]; size_t len = 0;
    CHECK(!storage::readText("/big.txt", small, sizeof(small), &len), "file larger than the buffer must be refused");
    char ok[200]; CHECK(storage::readText("/big.txt", ok, sizeof(ok), &len) && len == 100 && ok[100] == 0, "fitting file must be read with a terminating zero");
    CHECK(!storage::readText("/missing.txt", ok, sizeof(ok), &len), "missing file must report failure"); }
  { // rename over an existing file
    wipe(); put("/a.txt", "AAA"); put("/b.txt", "BBB"); CHECK(storage::rename("/a.txt", "/b.txt"), "rename over existing must work");
    char buf[16]; storage::readText("/b.txt", buf, sizeof(buf), nullptr); CHECK(std::string(buf) == "AAA" && !has("/a.txt"), "target must hold the renamed file"); }
  { // listing skips folders
    wipe(); put("/one.css", "1"); put("/two.js", "22"); system(("mkdir " + fakeState().root + "/folder").c_str());
    std::vector<std::string> names; storage::forEachFile([](const char* n, size_t, void* c) { ((std::vector<std::string>*)c)->push_back(n); }, &names);
    CHECK(names.size() == 2, "listing must show the 2 files and skip the folder"); }
  { // file name safety
    const char* good[] = {"Theme-Gold.css", "gauge.min.js", "wall.png", "my file_1.txt", "index.html"};
    const char* bad[] = {"", "../config.json", "/config.json", "a/b.css", ".hidden", "a..b", "name\\x.css", "x;rm.css", "wall%2e.png"};
    for (auto g : good) CHECK(storage::isSafeFileName(g), g);
    for (auto b : bad) CHECK(!storage::isSafeFileName(b), b);
    CHECK(!storage::isSafeFileName(std::string(65, 'a').c_str()), "65 character name must be refused");
    CHECK(storage::isSafeFileName(std::string(64, 'a').c_str()), "64 character name must be accepted"); }
  { // unmounted card
    storage::end(); CHECK(!storage::exists("/x") && !storage::writeText("/x", "a", 1) && !storage::isMounted(), "everything must fail safely when unmounted");
    CHECK(!storage::openRead("/x"), "openRead must return an empty file when unmounted"); }

  system(("rm -rf " + fakeState().root).c_str());
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "\nAll storage checks passed\n", failures);
  return failures ? 1 : 0;
}
