// Skorch's 13 logged shots (18 to 23 Dec 2026, tests/data), played again through the real predict.cpp: what would have been in
// the cup, had predicted weight stopped them? A scale stopped every one of them at about 36 g and wrote its reading down all the
// way, so for any smaller target the answer is in the log; for a bigger one the shot is carried on at its last flow.
#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include "config.h"
#include "predict.h"
#include "settings.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)

struct Row { double t; int power; double bar, scale; };
struct Shot { std::vector<Row> rows; std::vector<double> pumped; int end = 0; double cup = 0; };   // end: the last row with the pump on

static Shot read(int n, const char* dir) {
  Shot s; char path[300]; snprintf(path, sizeof(path), "%s/shotlog_%d.csv", dir, n);
  FILE* f = fopen(path, "r"); if (!f) return s;
  char line[200];
  while (fgets(line, sizeof(line), f)) { Row r; if (sscanf(line, "%lf,%d,%lf,%lf", &r.t, &r.power, &r.bar, &r.scale) == 4) s.rows.push_back(r); }
  fclose(f);
  // through the firmware: the log has a row every 0.2 s, the firmware counts every pass (here every 10 ms)
  const uint32_t t0 = 1000000; predict::startShot(t0); uint32_t now = t0;
  for (size_t i = 0; i < s.rows.size(); i++) {
    s.pumped.push_back(predict::pumpedG());
    if (s.rows[i].power > 0) s.end = (int)i;
    if (s.rows[i].scale > s.cup) s.cup = s.rows[i].scale;
    const uint32_t next = t0 + (uint32_t)lround((i + 1 < s.rows.size() ? s.rows[i + 1].t : s.rows[i].t) * 1000);
    while (now < next) { now += 10; predict::update(now, (uint8_t)s.rows[i].power, s.rows[i].bar); }
  }
  return s;
}
// the reading of the scale once the prediction (water pumped - held) has reached the target
static double stoppedAt(const Shot& s, double held, double target) {
  for (int i = 0; i <= s.end; i++) if (s.pumped[i] - held >= target) return s.rows[i + 3 <= s.end ? i + 3 : s.end].scale;   // the scale is about 0.6 s behind
  int a = s.end; while (a > 0 && s.rows[a].t > s.rows[s.end].t - 3) a--;
  const double dt = s.rows[s.end].t - s.rows[a].t, pumping = (s.pumped[s.end] - s.pumped[a]) / dt, pouring = (s.rows[s.end].scale - s.rows[a].scale) / dt;
  return s.rows[s.end].scale + (target - (s.pumped[s.end] - held)) / (pumping > 0.05 ? pumping : 0.05) * pouring;
}

int main(int argc, char** argv) {
  settings::load();
  std::vector<Shot> shots;
  for (int n = 1; n <= 13; n++) shots.push_back(read(n, argc > 1 ? argv[1] : "data"));
  for (const Shot& s : shots) CHECK(s.rows.size() > 100 && s.cup > 34 && s.cup < 39, "each log is read, and ends near 36 g");
  if (failures) { printf("%d CHECK(S) FAILED\n", failures); return 1; }

  const double targets[] = {20, 25, 30, 36, 45};
  auto judge = [&](const char* what, bool learnt, double worstTypical, int atLeastWithin5) {
    int within5 = 0, count = 0; double all = 0, worst = 0;
    for (double target : targets) {
      double sum = 0;
      for (size_t n = 0; n < shots.size(); n++) {
        double held = config::kPredictRetainG;
        if (learnt) { held = 0; for (size_t m = 0; m < shots.size(); m++) if (m != n) held += shots[m].pumped[shots[m].end] - shots[m].cup; held /= shots.size() - 1; }   // from the other twelve
        const double off = stoppedAt(shots[n], held, target) - target;
        sum += off * off; all += off * off; count++; if (fabs(off) <= 5) within5++; if (fabs(off) > fabs(worst)) worst = off;
      }
      printf("  %s, target %2.0f g: typically %.1f g off\n", what, target, sqrt(sum / shots.size()));
      if (learnt && target == 36) {                      // the numbers behind the website's chart
        printf("    in the cup:");
        for (size_t n = 0; n < shots.size(); n++) { double held = 0; for (size_t m = 0; m < shots.size(); m++) if (m != n) held += shots[m].pumped[shots[m].end] - shots[m].cup; printf(" %.1f", stoppedAt(shots[n], held / (shots.size() - 1), target)); }
        printf("\n");
      }
      CHECK(sqrt(sum / shots.size()) < worstTypical, "right at every target, not only at 36 g");
    }
    printf("  %s: %d of %d within 5 g, typically %.1f g off, worst %+.1f g\n", what, within5, count, sqrt(all / count), worst);
    CHECK(within5 >= atLeastWithin5, "most of them within 5 g");
  };
  judge("built-in numbers", false, 5.5, 48);
  judge("learnt from the other shots", true, 5.5, 48);

  // while it pours, the prediction has to rise as fast as the cup fills, or a small error in time becomes a big one in the cup
  double pumping = 0, pouring = 0; int windows = 0;
  for (const Shot& s : shots)
    for (int i = 0; i + 10 <= s.end; i += 5) {
      if (s.rows[i].scale < 8) continue;
      pumping += (s.pumped[i + 10] - s.pumped[i]) / (s.rows[i + 10].t - s.rows[i].t); pouring += (s.rows[i + 10].scale - s.rows[i].scale) / (s.rows[i + 10].t - s.rows[i].t); windows++;
    }
  printf("  while it pours: the prediction rises %.2f g/s, the cup %.2f g/s (%d stretches of 2 s)\n", pumping / windows, pouring / windows, windows);
  CHECK(fabs(pumping / pouring - 1) < 0.15, "the prediction rises as fast as the cup fills");

  printf(failures ? "%d CHECK(S) FAILED\n" : "All real shot checks passed\n", failures); return failures ? 1 : 0;
}
