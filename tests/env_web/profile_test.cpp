// Pressure profiles: reading and checking the JSON, and keeping them on the (fake) card.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <algorithm>
#include <string>
#include <vector>
#include "profile.h"
#include "settings.h"
#include "storage.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
static bool has(const char* path) { struct stat st; return stat((fakeState().root + path).c_str(), &st) == 0; }
static void wipe() { system(("rm -rf " + fakeState().root + " && mkdir -p " + fakeState().root).c_str()); storage::begin(); }
static std::vector<std::string> g_names;
static void collect(const char* name, size_t, void*) { g_names.push_back(name); }
static std::vector<std::string> names() { g_names.clear(); profile::forEach(collect, nullptr); std::sort(g_names.begin(), g_names.end()); return g_names; }
static const char* parseText(const std::string& json, profile::Profile& p) { return profile::parse(json.c_str(), json.size(), p); }

static const std::string kExample =
    "{\"name\":\"Bloom 10 to 7\",\"temperatureC\":93,\"stopAtWeightG\":30,\"atWeight\":\"rampDown\",\"steps\":["
    "{\"name\":\"Pre-infusion\",\"pressureBar\":3,\"seconds\":8,\"untilPressureBar\":3},"
    "{\"name\":\"Bloom\",\"pump\":\"off\",\"seconds\":5},"
    "{\"pressureBar\":10,\"seconds\":5,\"transition\":\"ramp\"},"
    "{\"pressureBar\":7,\"seconds\":5,\"transition\":\"ramp\",\"untilWeightG\":25}]}";

static std::string withSteps(int n) {
  std::string s = "{\"name\":\"Many\",\"temperatureC\":93,\"steps\":[";
  for (int i = 0; i < n; i++) s += std::string(i ? "," : "") + "{\"pressureBar\":6,\"seconds\":2}";
  return s + "]}";
}

int main() {
  char tmpl[] = "/tmp/proflXXXXXX"; fakeState().root = mkdtemp(tmpl); wipe();
  settings::load();
  profile::Profile p;

  printf("Reading a profile:\n");
  { CHECK(parseText(kExample, p) == nullptr, "the example profile is accepted");
    CHECK(std::string(p.name) == "Bloom 10 to 7" && p.temperatureC == 93 && p.stopAtWeightG == 30 && p.rampDownAtWeight && p.stepCount == 4, "name, temperature, stop weight, at-weight choice and 4 steps");
    CHECK(std::string(p.steps[0].name) == "Pre-infusion" && !p.steps[0].pumpOff && p.steps[0].pressureBar == 3 && !p.steps[0].ramp && p.steps[0].seconds == 8 && p.steps[0].untilPressureBar == 3 && p.steps[0].untilWeightG == 0, "step 1: 3 bar jump, 8 s, until 3 bar");
    CHECK(p.steps[1].pumpOff && p.steps[1].seconds == 5 && !p.steps[1].ramp, "step 2: pump off 5 s");
    CHECK(p.steps[2].ramp && p.steps[2].pressureBar == 10 && p.steps[3].ramp && p.steps[3].pressureBar == 7 && p.steps[3].untilWeightG == 25, "steps 3 and 4: ramps, the last until 25 g");
    CHECK(parseText("{\"name\":\"Plain\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":9,\"seconds\":30}]}", p) == nullptr && p.stopAtWeightG == 0 && !p.rampDownAtWeight,
          "optional parts left out: no stop weight, dump at the weight"); }

  printf("Refusing bad profiles (each with a reason):\n");
  { const char* bad[] = {
        "not json", "[1,2]", "{\"temperatureC\":93,\"steps\":[{\"pressureBar\":9,\"seconds\":5}]}",
        "{\"name\":\"../x\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":9,\"seconds\":5}]}",
        "{\"name\":\"A name that is far too long to be a file name here\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":9,\"seconds\":5}]}",
        "{\"name\":\"T\",\"steps\":[{\"pressureBar\":9,\"seconds\":5}]}",
        "{\"name\":\"T\",\"temperatureC\":130,\"steps\":[{\"pressureBar\":9,\"seconds\":5}]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"steps\":[]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":13,\"seconds\":5}]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":0.5,\"seconds\":5}]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"steps\":[{\"seconds\":5}]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":9}]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":9,\"seconds\":0}]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":9,\"seconds\":91}]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":9,\"seconds\":5,\"transition\":\"wiggle\"}]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"steps\":[{\"pump\":\"maybe\",\"seconds\":5}]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":9,\"seconds\":5,\"untilWeightG\":500}]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"atWeight\":\"explode\",\"steps\":[{\"pressureBar\":9,\"seconds\":5}]}",
        "{\"name\":\"T\",\"temperatureC\":93,\"stopAtWeightG\":-1,\"steps\":[{\"pressureBar\":9,\"seconds\":5}]}"};
    int refused = 0;
    for (const char* b : bad) { const char* why = profile::parse(b, strlen(b), p); if (why != nullptr && strlen(why) > 5) refused++; else printf("  accepted: %s\n", b); }
    CHECK(refused == (int)(sizeof(bad) / sizeof(bad[0])), "every bad profile is refused with a reason");
    const char* why = parseText("{\"name\":\"T\",\"temperatureC\":93,\"steps\":[{\"pressureBar\":9,\"seconds\":5},{\"pressureBar\":15,\"seconds\":5}]}", p);
    CHECK(why != nullptr && std::string(why).find("step 2") == 0, "the reason names the step (\"step 2: ...\")");
    CHECK(parseText(withSteps(20), p) == nullptr && p.stepCount == 20, "20 steps are allowed");
    CHECK(parseText(withSteps(21), p) != nullptr, "21 steps are refused"); }

  printf("Writing a profile back out:\n");
  { parseText(kExample, p); char text[config::kProfileJsonBytes]; size_t n = profile::toJson(p, text, sizeof(text));
    profile::Profile q; CHECK(n > 0 && profile::parse(text, n, q) == nullptr, "the written text reads back");
    bool same = std::string(q.name) == p.name && q.temperatureC == p.temperatureC && q.stopAtWeightG == p.stopAtWeightG && q.rampDownAtWeight == p.rampDownAtWeight && q.stepCount == p.stepCount;
    for (int i = 0; i < p.stepCount; i++) { const auto &a = p.steps[i], &b = q.steps[i];
      same = same && std::string(a.name) == b.name && a.pumpOff == b.pumpOff && a.pressureBar == b.pressureBar && a.ramp == b.ramp && a.seconds == b.seconds && a.untilPressureBar == b.untilPressureBar && a.untilWeightG == b.untilWeightG; }
    CHECK(same, "and is the same profile"); }

  printf("Profiles on the card:\n");
  { CHECK(names().empty() && profile::active() == nullptr && std::string(profile::activeName()) == "", "nothing on the card: Classic");
    char saved[64] = {0};
    CHECK(profile::save(kExample.c_str(), kExample.size(), saved) == nullptr && std::string(saved) == "Bloom 10 to 7", "saved");
    CHECK(has("/profiles/Bloom 10 to 7.json") && !has("/profiles/Bloom 10 to 7.tmp"), "as profiles/Bloom 10 to 7.json (the folder is made)");
    std::string two = "{\"name\":\"Lever\",\"temperatureC\":92,\"steps\":[{\"pressureBar\":9,\"seconds\":10},{\"pressureBar\":6,\"seconds\":20,\"transition\":\"ramp\"}]}";
    profile::save(two.c_str(), two.size(), nullptr);
    profile::save(two.c_str(), two.size(), nullptr);            // saved twice: a .bak is left beside it
    auto list = names(); CHECK(list.size() == 2 && list[0] == "Bloom 10 to 7" && list[1] == "Lever", "listed by name (no .json, no backup files)");
    CHECK(profile::load("Lever", p) == nullptr && p.stepCount == 2 && p.temperatureC == 92, "loaded");
    CHECK(profile::load("Missing", p) != nullptr && profile::load("../config", p) != nullptr, "a missing or unsafe name is refused");
    { const char* badText = "{\"name\":\"Bad\",\"temperatureC\":93,\"steps\":[]}"; CHECK(profile::save(badText, strlen(badText), nullptr) != nullptr && !has("/profiles/Bad.json"), "a bad profile is not saved"); } }

  printf("Selecting:\n");
  { CHECK(profile::select("Lever") == nullptr && profile::active() != nullptr && std::string(profile::activeName()) == "Lever", "Lever selected");
    CHECK(std::string(settings::active().profile) == "Lever", "and remembered as a setting");
    CHECK(profile::select("Missing") != nullptr && std::string(profile::activeName()) == "Lever", "selecting a missing profile is refused, the choice stays");
    settings::load(); profile::begin();                             // power cut and back on
    CHECK(std::string(profile::activeName()) == "Lever" && profile::active()->stepCount == 2, "after a restart Lever is still in use");
    std::string changed = "{\"name\":\"Lever\",\"temperatureC\":91,\"steps\":[{\"pressureBar\":8,\"seconds\":10}]}";
    profile::save(changed.c_str(), changed.size(), nullptr);
    CHECK(profile::active()->temperatureC == 91 && profile::active()->stepCount == 1, "saving the selected profile updates it at once (for the next shot)");
    CHECK(profile::remove("Lever") && profile::active() == nullptr && std::string(settings::active().profile) == "", "deleting the selected profile goes back to Classic");
    CHECK(!has("/profiles/Lever.json") && !has("/profiles/Lever.bak") && !profile::remove("Lever"), "its files are gone; deleting again says no");
    CHECK(profile::select("Bloom 10 to 7") == nullptr, "select another");
    system(("rm \"" + fakeState().root + "/profiles/Bloom 10 to 7.json\"").c_str());
    settings::load(); profile::begin();
    CHECK(profile::active() == nullptr, "its file vanished: Classic is used at the next start");
    CHECK(profile::select("") == nullptr && std::string(settings::active().profile) == "", "selecting \"\" chooses Classic"); }

  printf("Maintenance is built in (V2.4.0):\n");
  { wipe(); settings::load(); profile::begin(); CHECK(std::string(profile::activeName()) == "Maintenance" && profile::active()->temperatureC == 30 && profile::active()->stopAtWeightG == 0 && profile::active()->steps[0].pressureBar == 11, "an empty card starts in it: 30 C, 11 bar, no stop weight");
    CHECK(profile::select("") == nullptr && profile::active() == nullptr && profile::select("maintenance") == nullptr && std::string(profile::activeName()) == "Maintenance", "it can be left and chosen again, whatever the case");
    char json[512]; CHECK(profile::toJson(*profile::active(), json, sizeof(json)) > 0 && profile::parse(json, strlen(json), p) == nullptr, "it is a valid profile");
    const std::string mine = "{\"name\":\"Maintenance\",\"temperatureC\":95,\"steps\":[{\"pressureBar\":6,\"seconds\":9}]}"; CHECK(profile::save(mine.c_str(), mine.size(), nullptr) != nullptr, "it cannot be saved over"); CHECK(!profile::remove("Maintenance") && std::string(profile::activeName()) == "Maintenance", "or deleted");
    FILE* f = fopen((fakeState().root + "/profiles/Maintenance.json").c_str(), "w"); fputs(mine.c_str(), f); fclose(f);
    CHECK(names().empty(), "a file of that name is not listed"); CHECK(profile::load("Maintenance", p) == nullptr && p.temperatureC == 30, "nor used");
    fakeState().mountOk = false; storage::end(); storage::begin(); settings::load(); profile::begin(); CHECK(std::string(profile::activeName()) == "Maintenance", "with no card at all: Maintenance"); CHECK(profile::select("") != nullptr && profile::active() == nullptr, "Classic can be used then, though it cannot be saved"); fakeState().mountOk = true; storage::begin(); }

  system(("rm -rf " + fakeState().root).c_str());
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All profile checks passed\n", failures); return failures ? 1 : 0;
}
