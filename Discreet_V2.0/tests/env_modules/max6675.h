#pragma once
#include <math.h>
struct ThermoFake { static double& value() { static double v = 20; return v; } };
class MAX6675 { public: MAX6675(int, int, int) {} double readCelsius() { return ThermoFake::value(); } };
