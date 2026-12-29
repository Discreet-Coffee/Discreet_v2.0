#include "shown_weight.h"

#include <math.h>
#include <stdlib.h>

#include "config.h"

namespace shown_weight {

namespace {

float    s_w[config::kShownPourReadings];   // the last readings, oldest first, each the middle one of three: one wild reading never counts
uint8_t  s_n = 0;
float    s_last = 0, s_before = 0;          // the last two as they came, for that middle one
int8_t   s_far = 0;                         // how many in a row were a long way above the rest (+) or below it (-)
float    s_drift = 0;                       // how far zero has wandered since zero()

// A fast HX711 board gives several readings in the time of one: their average counts as one
float    s_sum = 0;
uint8_t  s_count = 0;
uint32_t s_sinceMs = 0;

volatile float s_shownG = 0;
volatile float s_noiseG = 0;

float middleOf(float a, float b, float c) { return fmaxf(fminf(a, b), fminf(fmaxf(a, b), c)); }

// Forgets the oldest until n are left
void keep(uint8_t n) {
  if (s_n <= n) return;
  const uint8_t gone = s_n - n;
  for (uint8_t i = 0; i < n; i++) s_w[i] = s_w[i + gone];
  s_n = n;
}

float average() {
  float sum = 0;
  for (uint8_t i = 0; i < s_n; i++) sum += s_w[i];
  return sum / s_n;
}

// How much the straight line through the readings climbs from one to the next
float slope() {
  const float mid = (s_n - 1) / 2.0f;
  float sum = 0;
  for (uint8_t i = 0; i < s_n; i++) sum += (i - mid) * s_w[i];
  return sum * 12.0f / (static_cast<float>(s_n) * (static_cast<float>(s_n) * s_n - 1.0f));
}

}  // namespace

void zero() {
  s_n = 0;
  s_last = s_before = 0;
  s_far = 0;
  s_drift = 0;
  s_sum = 0;
  s_count = 0;
  s_shownG = 0;
}

void add(float g, uint32_t nowMs, bool pouring) {
  s_sum += g;
  s_count++;
  if (nowMs - s_sinceMs < config::kShownReadingMs && s_count < 255) return;
  g = s_sum / s_count;
  s_sum = 0;
  s_count = 0;
  s_sinceMs = nowMs;

  const float newest = middleOf(g, s_last, s_before) - s_drift;
  s_before = s_last;
  s_last = g;
  keep(static_cast<uint8_t>((pouring ? config::kShownPourReadings : config::kShownStillReadings) - 1));
  s_w[s_n++] = newest;

  // Still: the average. Climbing: the end of the straight line through them. In a shot coffee is expected, so a small climb
  // will do; with no shot running it has to be a clear one.
  float v = average(), line = v;
  bool climbing = false;
  if (s_n >= config::kShownLineReadings) {
    const float perReading = slope();
    line += perReading * ((s_n - 1) / 2.0f + 1.0f);                              // (+ 1: the middle one of three is one behind)
    climbing = perReading * (s_n - 1) > fmaxf(config::kShownClimbG, (pouring ? 1.0f : 3.0f) * s_noiseG);
    if (climbing) {
      const float a = s_w[s_n - 1], b = s_w[s_n - 2], c = s_w[s_n - 3];
      v = fminf(line, fmaxf(a, fmaxf(b, c)) + s_noiseG);                         // when the pour stops, so does the number
    }
  }

  // Put on or lifted off: a long way from the rest, on the same side. The number waits for two in a row that agree, so
  // it never shows a weight in between (or for the fourth: it is still moving, being filled fast).
  const float away = newest - v, limit = fmaxf(config::kShownChangeG, config::kShownChangeNoises * s_noiseG);
  if (fabsf(away) > limit) {
    s_far = away > 0 ? (s_far > 0 ? s_far + 1 : 1) : (s_far < 0 ? s_far - 1 : -1);
    const bool agree = s_n > 1 && fabsf(newest - s_w[s_n - 2]) <= limit;
    if (abs(s_far) < (agree ? 2 : 4)) return;
    keep(agree ? 2 : 1);
    s_far = 0;
    s_shownG = average();
    return;
  }
  s_far = 0;

  // How far one reading is from the line, by itself (1.25: from the average distance to the usual spread). Never more than
  // the limit: a cup being put down, or one wild reading, is not noise.
  s_noiseG = s_noiseG + config::kShownNoiseShare * (1.25f * fminf(fabsf(g - s_drift - line), limit) - s_noiseG);
  const float hold = fmaxf(config::kShownHoldG, config::kShownHoldNoises * s_noiseG);

  if ((climbing && v > s_shownG) || fabsf(v - s_shownG) >= hold) s_shownG = v;

  // Zero wanders a little as a load cell warms up: follow it, but only with no shot running and next to nothing on it
  if (!pouring && s_n >= config::kShownLineReadings && fabsf(v) < config::kShownZeroG) {
    const float step = config::kShownZeroShare * v;
    s_drift += step;
    for (uint8_t i = 0; i < s_n; i++) s_w[i] -= step;
    if (fabsf(s_shownG) <= fmaxf(0.3f, hold)) s_shownG = 0;
  }
}

float grams()  { return s_shownG; }
float noiseG() { return s_noiseG; }

}  // namespace shown_weight
