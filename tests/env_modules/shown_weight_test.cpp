// The weight the displays show (shown_weight.cpp, V2.4.8), on Skorch's 13 logged shots (tests/data) with noise added, next to the smoothing it had
// before (0.2 of each new reading). Ten readings a second, and a display that looks three times a second.
#include <math.h>
#include <stdio.h>
#include <algorithm>
#include <random>
#include <string>
#include <vector>
#include "config.h"
#include "shown_weight.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
static uint32_t T = 5000000;
static std::mt19937 rng(1);
static float gauss() { static std::normal_distribution<float> n(0, 1); return n(rng); }
static float add(float g, bool pouring = false) { T += 100; shown_weight::add(g, T, pouring); return shown_weight::grams(); }
static std::string text(float g) { char b[16]; snprintf(b, sizeof(b), "%.1f", fabsf(g) < 0.05f ? 0.0f : g); return b; }

// the coffee in the cup, ten times a second
static std::vector<float> coffee(int n, const char* dir) {
  char path[300]; snprintf(path, sizeof(path), "%s/shotlog_%d.csv", dir, n); FILE* f = fopen(path, "r"); std::vector<std::pair<double, float>> r; std::vector<float> c; if (!f) return c;
  char line[200]; double t, bar; int power; float g; while (fgets(line, sizeof(line), f)) if (sscanf(line, "%lf,%d,%lf,%f", &t, &power, &bar, &g) == 4) r.push_back({t, g}); fclose(f); if (r.size() < 10) return c;
  size_t i = 0; for (double s = 0; s <= r.back().first; s += 0.1) { while (i + 2 < r.size() && r[i + 1].first < s) i++; const double k = std::min(1.0, std::max(0.0, (s - r[i].first) / (r[i + 1].first - r[i].first))); c.push_back(r[i].second + (float)k * (r[i + 1].second - r[i].second)); }
  return c; }

struct Seen { double changes, off, off95, back; };       // still: changes in % of the looks; a shot: off by (typical, 95%), and steps back a minute
static Seen still(float noise, float weight, bool before) { shown_weight::zero(); float old = 0; std::string last; int looks = 0, changes = 0; std::vector<float> err;
  for (int i = 0; i < 3200; i++) { const float g = weight + noise * gauss(), v = add(g); old = 0.2f * g + 0.8f * old; if (i < 200 || i % 3) continue; const float s = before ? old : v; looks++; if (!last.empty() && last != text(s)) changes++; last = text(s); err.push_back(fabsf(s - weight)); }
  std::sort(err.begin(), err.end()); return {100.0 * changes / looks, err[err.size() / 2], err[err.size() * 95 / 100], 0}; }
static Seen shots(float noise, const std::vector<std::vector<float>>& all, bool before) { std::vector<float> err; int back = 0; double seconds = 0;
  for (auto& c : all) { shown_weight::zero(); float old = 0, last = 0; for (int i = 0; i < 100; i++) add(noise * gauss()); shown_weight::zero(); for (int i = 0; i < 10; i++) add(noise * gauss());
    for (size_t i = 0; i < c.size(); i++) { const float g = c[i] + noise * gauss(), v = add(g, true); old = 0.2f * g + 0.8f * old; if (i % 3 || c[i] < 1) continue; const float s = before ? old : v; seconds += 0.3; err.push_back(fabsf(s - c[i])); if (s < last - 0.15f) back++; last = s; } }
  std::sort(err.begin(), err.end()); return {0, err[err.size() / 2], err[err.size() * 95 / 100], 60 * back / seconds}; }

int main(int argc, char** argv) {
  std::vector<std::vector<float>> all; for (int n = 1; n <= 13; n++) { auto c = coffee(n, argc > 1 ? argv[1] : "tests/data"); if (c.size() > 50) all.push_back(c); }
  CHECK(all.size() == 13, "the 13 logged shots are there");

  printf("A good load cell (0.05 g):\n");
  { Seen s = still(0.05f, 0, false); CHECK(s.changes < 0.5 && s.off < 0.01, "nothing on it: 0.0, and it stays 0.0");
    s = still(0.05f, 212.4f, false); CHECK(s.changes < 0.5 && s.off < 0.06, "a cup: its weight, and the number does not move");
    shown_weight::zero(); for (int i = 0; i < 100; i++) add(0.05f * gauss()); float v = 0; for (int i = 0; i < 3; i++) v = add(212.4f + 0.05f * gauss()); CHECK(fabsf(v - 212.4f) < 0.3f, "a cup put on it: there in three readings, a third of a second");
    for (int i = 0; i < 20; i++) add(212.4f); for (int i = 0; i < 3; i++) v = add(0); CHECK(fabsf(v) < 0.3f, "and gone as quickly when it is lifted");
    v = 0; float most = 0; for (int i = 0; i < 12; i++) { v = add(i < 2 ? 60.0f * (i + 1) : 212.4f); if (v > 1 && v < 211) most = v; } CHECK(most == 0 && fabsf(v - 212.4f) < 0.1f, "a cup put down slowly: no weights in between");
    shown_weight::zero(); for (int i = 0; i < 30; i++) add(0); int moved = 0; float last = 0; for (int i = 1; i <= 40; i++) { v = add(i * 5.0f); if (v != last) moved++; last = v; } CHECK(moved >= 8 && fabsf(v - 200) < 25, "a jug filled fast (50 g a second): the number keeps moving with it");
    const Seen now = shots(0.05f, all, false), before = shots(0.05f, all, true); printf("  a shot: %.2f g from the cup (it was %.2f), 95%% of the time under %.2f (%.2f), %.1f steps back a minute (%.1f)\n", now.off, before.off, now.off95, before.off95, now.back, before.back);
    CHECK(now.off < 0.15 && now.off95 < 0.4 && now.back < 1.5 && now.off < before.off / 3, "a real shot: it keeps up with the cup, where it used to trail half a gram behind"); }

  printf("One that jumps about by a gram (28 December 2026, a new board):\n");
  { Seen now = still(1.5f, 0, false), before = still(1.5f, 0, true); printf("  still: the number changes in %.0f%% of the looks (it was %.0f%%), %.2f g off (%.2f)\n", now.changes, before.changes, now.off, before.off);
    CHECK(now.changes < 3 && before.changes > 80 && now.off95 < 1.6, "nothing on it: the number stays put");
    now = still(1.5f, 212.4f, false); CHECK(now.changes < 3 && now.off95 < 1.8, "with a cup on it as well, within about a gram and a half");
    now = shots(1.5f, all, false); before = shots(1.5f, all, true); printf("  a shot: %.2f g from the cup (it was %.2f), 95%% of the time under %.2f (%.2f), %.1f steps back a minute (%.1f)\n", now.off, before.off, now.off95, before.off95, now.back, before.back);
    CHECK(now.off < 0.75 && now.off95 < 2 && now.back < before.back / 5, "a shot: the number climbs, and hardly ever steps back"); }

  printf("How noisy it is:\n");
  for (float noise : {0.05f, 0.4f, 1.5f, 3.0f}) { still(noise, 30, false); const float n = shown_weight::noiseG(); printf("  %.2f g is measured as %.2f\n", noise, n); CHECK(n > noise * 0.75f && n < noise * 1.3f + 0.02f, "measured about right"); }
  { still(0.05f, 0, false); for (int i = 0; i < 6; i++) add(200); CHECK(shown_weight::noiseG() < 0.2f, "a cup put on it does not count as noise"); }

  printf("Odd readings, and zero:\n");
  { shown_weight::zero(); for (int i = 0; i < 60; i++) add(30); float worst = 0; for (float g : {500.0f, 30.0f, 30.0f, -400.0f, 30.0f, 30.0f, 30.0f}) worst = std::max(worst, fabsf(add(g) - 30)); CHECK(worst < 0.05f, "one wild reading at a time is not seen");
    for (int i = 0; i < 60; i++) add(0.1f); shown_weight::zero(); CHECK(shown_weight::grams() == 0 && add(0) == 0, "the scale is zeroed: 0 at once");
    float v = 0; for (int i = 0; i < 900; i++) v = add(i * 0.003f); CHECK(fabsf(v) < 0.05f, "zero wandering off by 2.7 g in a minute and a half: still 0.0");
    for (int i = 0; i < 40; i++) v = add(900 * 0.003f + 18); CHECK(fabsf(v - 18) < 0.3f, "and what is put on it is weighed from there");
    shown_weight::zero(); for (int i = 0; i < 900; i++) v = add(i * 0.003f, true); CHECK(v > 2.4f, "in a shot nothing is taken for wandering: very slow drops are all counted");
    shown_weight::zero(); float a = 0; for (int i = 0; i < 100; i++) a = add(i < 60 ? i * 0.2f : 12.0f, true); CHECK(fabsf(a - 12) < 0.1f, "the pour stops: so does the number"); }

  printf("A fast board (50 readings a second) shows the same:\n");
  { shown_weight::zero(); float v = 0, most = 0; for (int i = 0; i < 1500; i++) { T += 20; const float c = i < 500 ? 0 : (i - 500) * 0.04f; shown_weight::add(c + 0.4f * gauss(), T, true); v = shown_weight::grams(); if (i > 700) most = std::max(most, fabsf(v - c)); } CHECK(most < 1.3f && fabsf(v - 40) < 0.8f, "2 g a second, followed all the way"); }

  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All shown weight checks passed\n", failures); return failures ? 1 : 0;
}
