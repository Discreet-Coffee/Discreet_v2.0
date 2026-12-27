// A pretend boiler with a steam valve, for the steaming tests (steam_watch_test.cpp and the whole-firmware test). Three masses:
// the heating element, the metal the sensor sits in, and the water. Fitted to Skorch's machine (tests/data/steaming_2026-12-22.csv),
// each set in its own way, and none with the numbers the firmware's own model has. In sensor degrees (shown + 8).
#pragma once
#include <math.h>
struct PretendBoiler {
  struct Numbers { double heat, k1, k2, k3, k5, loss, sensorS, lagS, steam; };
  static const Numbers& set(int i) {
    static const Numbers sets[] = {{9.075, 0.1026, 0.1638, 0.3852, 0.02264, 0.0001433, 0.8489, 2.655, 2.478}, {5.239, 0.1311, 0.3151, 0.3104, 0.02407, 0.0002513, 0.2091, 3.330, 4.290},
                                   {7.134, 0.3087, 0.2895, 0.1815, 0.03225, 0.00163, 1.715, 2.512, 3.104}};
    return sets[i];
  }
  Numbers n; double element, metal, water, sensor, was[40]; int at; bool valveOpen;
  void begin(const Numbers& numbers, double sensorC) { n = numbers; element = metal = sensor = sensorC; water = sensorC - 5; at = 0; valveOpen = false; for (double& w : was) w = sensorC; }
  // a quarter of a second; what the thermocouple says at the end of it, in its steps of 0.25
  double step(bool heaterOn) {
    for (int i = 0; i < 2; i++) { const double dt = 0.125, shown = water - 8, bar = pow(10, 5.11564 - 1687.537 / (shown + 230.17));   // the steam's pressure at this heat, absolute
      const double gone = valveOpen && shown > 100 ? n.steam * (bar - 0.6) / 1.87 : 0;
      const double e = n.heat * heaterOn - n.k1 * (element - metal), m = n.k2 * (element - metal) - n.k3 * (metal - water) - n.loss * (metal - 30), w = n.k5 * (metal - water) - gone - n.loss * 0.3 * (water - 30);
      element += e * dt; metal += m * dt; water += w * dt; sensor += (metal - sensor) / n.sensorS * dt; at = (at + 1) % 40; was[at] = sensor; }
    return round(was[(at - (int)(n.lagS / 0.125) + 40) % 40] * 4) / 4;
  }
};
