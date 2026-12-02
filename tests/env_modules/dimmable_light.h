#pragma once
#include <stdint.h>
#include <vector>
struct DimHistory { static std::vector<int>& v() { static std::vector<int> h; return h; } static int& last() { static int l = 0; return l; } };
class DimmableLight { public: DimmableLight(int) {} void setBrightness(uint8_t b) { DimHistory::last() = b; DimHistory::v().push_back(b); } static void setSyncPin(int) {} static void begin() {} };
