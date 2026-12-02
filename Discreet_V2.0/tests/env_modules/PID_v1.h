#pragma once
#define DIRECT 0
#define AUTOMATIC 1
struct PidFake { static double& forced() { static double f = -1; return f; } static double& gain() { static double g = 20; return g; } static int& computes() { static int c = 0; return c; } };
class PID { public: PID(double* in, double* out, double* set, double, double, double, int) : in_(in), out_(out), set_(set) {}
  void SetSampleTime(int) {} void SetOutputLimits(double, double) {} void SetMode(int) {} void SetTunings(double, double, double) {}
  bool Compute() { PidFake::computes()++; double o = PidFake::forced() >= 0 ? PidFake::forced() : (*set_ - *in_) * PidFake::gain(); if (o < 0) o = 0; if (o > 255) o = 255; *out_ = o; return true; }
 private: double *in_, *out_, *set_; };
