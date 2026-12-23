// probe.h - small helpers shared by the Pumpz tests. SPDX-License-Identifier: MIT
#pragma once
#include "pump_engine.h"
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>
using namespace pmp;
inline float dbfsToAmp(float d) { return std::pow(10.0f, d / 20.0f); }
inline float dbuAmp(float dbu) { return 1.0954f * std::pow(10.0f, dbu / 20.0f) / ckt::kFullScale; }   // sample peak of a sine of that level
inline Settings base()          // everything out of the way: a clean unity unit
{
    Settings s; std::copy(kProgs[0].v, kProgs[0].v + kNumUser, s.v);
    for (int c : { kA, kB }) { float* k = s.v + c; k[oThreshold] = 20; k[oRatio] = 0.5f; k[oAttack] = 0.1f; k[oRelease] = 50; k[oOutput] = 0; k[oGate] = -50; k[oGateRate] = 20; k[oDetector] = 1; k[oKnee] = 1; k[oMeter] = 0; k[oBypass] = 0; }
    s.v[kHiss] = 0; s.v[kThump] = 0;
    return s;
}
inline Settings both(Settings s, int off, float v) { s.v[kA + off] = v; s.v[kB + off] = v; return s; }
struct Run
{
    std::unique_ptr<Engine> e{ new Engine }; float fs; Clock clk; double t = 0; std::vector<float> L, R;
    explicit Run(float rate = 48000.0f) : fs(rate) { e->prepare(rate); }
    void go(const Settings& s, float sec, const std::function<void(double, float&, float&)>& src, int block = 128)
    {
        std::vector<float> a((size_t)block), b((size_t)block), c((size_t)block), d((size_t)block);
        for (int left = (int)(sec * fs); left > 0; left -= block)
        {
            const int n = std::min(left, block);
            for (int i = 0; i < n; ++i) { src(t, a[(size_t)i], b[(size_t)i]); t += 1.0 / fs; }
            e->process(s, clk, a.data(), b.data(), c.data(), d.data(), n);
            if (clk.valid) clk.ppq += n * clk.bpm / 60.0 / fs;
            L.insert(L.end(), c.begin(), c.begin() + n); R.insert(R.end(), d.begin(), d.begin() + n);
        }
    }
    float rms(const std::vector<float>& x, double from, double to) const
    { double q = 0; size_t a = (size_t)(from * fs), b = std::min((size_t)(to * fs), x.size()); for (size_t i = a; i < b; ++i) q += x[i] * x[i]; return (float)std::sqrt(q / (double)(b - a)); }
};
inline std::function<void(double, float&, float&)> sine(float hz, float amp) { return [=](double t, float& l, float& r) { l = r = amp * (float)std::sin(6.283185307 * hz * t); }; }
inline float toDb(float x) { return 20.0f * std::log10(std::max(x, 1e-9f)); }
