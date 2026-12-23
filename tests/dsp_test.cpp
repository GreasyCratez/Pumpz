// dsp_test.cpp - Pumpz engine tests. SPDX-License-Identifier: MIT
//   dsp_test            everything      dsp_test curves|timing|gate|bent|robust|programs   one group (run_tests.py runs them side by side)
// Reference numbers: the unit's printed specifications, and the published step timings of an independent circuit model of
// the same schematic that was checked against ngspice (docs/DESIGN.md).
#include "probe.h"
#include <chrono>
#include <cstring>
#include <string>

static int bad = 0, count = 0;
static void check(bool ok, const char* what, double got, double lo, double hi)
{ ++count; if (!ok) ++bad; std::printf("%s  %-62s %9.3f  (%g .. %g)\n", ok ? "ok  " : "FAIL", what, got, lo, hi); }
static void in(const char* what, double got, double lo, double hi) { check(got >= lo && got <= hi, what, got, lo, hi); }

static float gainAt(Settings s, float dbu, float hz = 1000.0f, float sec = 0.9f)
{ Run r; const float a = dbuAmp(dbu); r.go(s, sec, sine(hz, a)); return toDb(r.rms(r.L, sec - 0.3f, sec) * 1.41421f / a); }
static double thd(Settings s, float dbu, float hz, float fs = 48000.0f)
{
    Run r(fs); r.go(s, 2.0f, sine(hz, dbuAmp(dbu)));
    double re[8] = {}, im[8] = {}; const int n = (int)fs;
    for (int i = 0; i < n; ++i) for (int h = 1; h < 8; ++h) { const double p = 6.283185307179586 * hz * h * i / fs; re[h] += r.L[(size_t)(n + i)] * std::cos(p); im[h] += r.L[(size_t)(n + i)] * std::sin(p); }
    double q = 0; for (int h = 2; h < 8; ++h) q += re[h] * re[h] + im[h] * im[h];
    return 100.0 * std::sqrt(q) / std::hypot(re[1], im[1]);
}
static void curves()
{
    for (float d : { -40.0f, -20.0f, 4.0f, 18.0f }) in("unity: gain at 1:1, dB", gainAt(both(base(), oRatio, 0), d), -0.05, 0.05);
    for (float thr : { -40.0f, -10.0f, 10.0f })
    {
        Settings s = both(both(both(base(), oThreshold, thr), oRatio, 1.0f), oDetector, 0);
        in("RMS hard: reduction 10 dB under THRESHOLD", gainAt(s, thr - 10), -0.1, 0.05);
        in("RMS hard: reduction at THRESHOLD (onset)", gainAt(s, thr), -1.6, -0.5);
        s = both(s, oKnee, 0);
        in("RMS soft: starts about 10 dB earlier", gainAt(s, thr - 10), -1.6, -0.4);
    }
    const float rot[4] = { 0.333f, 0.5f, 0.667f, 0.833f }, lo[4] = { 1.9f, 3.2f, 4.6f, 9.0f }, hi[4] = { 2.7f, 4.6f, 7.2f, 20.0f };
    for (int i = 0; i < 4; ++i)
    {
        Settings s = both(both(base(), oThreshold, -30), oRatio, rot[i]);
        in("RATIO at the panel's 2:1 / 4:1 / 6:1 / 10:1 marks", 10.0 / (10.0 + gainAt(s, 10) - gainAt(s, 0)), lo[i], hi[i]);
    }
    { Settings s = both(both(base(), oThreshold, -30), oRatio, 1); in("RATIO fully up: +10 dB in gives this much out", 10.0 + gainAt(s, 10) - gainAt(s, 0), -1.2, 0.3); }
    for (float o : { -20.0f, -10.0f, 6.0f, 12.0f }) in("OUTPUT: gain minus the dial", gainAt(both(base(), oOutput, o), -10) - o, -0.1, 0.1);
    { Settings s = both(both(base(), oThreshold, -30), oOutput, 20); s = both(s, oBypass, 1); in("BYPASS: unity whatever the knobs say", gainAt(s, 0), -0.05, 0.05); }
    in("THD, +4 dBu, no reduction, %", thd(base(), 4, 1000), 0.0, 0.05);
    { Settings s = both(both(both(base(), oThreshold, -3), oRatio, 1), oDetector, 0); in("THD, +4 dBu, about 6 dB of reduction, RMS, %", thd(s, 4, 1000), 0.0, 0.05); s.v[kVca] = 1; in("THD, the same, MODDED, %", thd(s, 4, 1000), 0.0, 0.01); }
    { Settings s = both(base(), oRatio, 0); s.v[kOpLevel] = 1; in("-10 dBV: unity below clipping", gainAt(s, 0), -0.05, 0.05); in("-10 dBV: full scale is clipped hard, THD %", thd(s, 21.5f, 1000), 10, 45); }
    for (float hz : { 20.0f, 10000.0f, 18000.0f }) in("response re 1 kHz, dB", gainAt(both(base(), oRatio, 0), 0, hz) - gainAt(both(base(), oRatio, 0), 0), -0.6, 0.1);
    { // aliasing: a 7 kHz tone at full scale into clipping, energy that is not a harmonic
        Settings s = base(); s.v[kInput] = 6; Run r; r.go(s, 2, sine(7000, 0.9f)); double tot = 0, har = 0; const int n = 48000;
        for (int i = 0; i < n; ++i) tot += (double)r.L[(size_t)(n + i)] * r.L[(size_t)(n + i)];
        for (int h : { 7000, 14000, 21000 }) { double re = 0, im = 0; for (int i = 0; i < n; ++i) { const double p = 6.283185307179586 * h * i / n; re += r.L[(size_t)(n + i)] * std::cos(p); im += r.L[(size_t)(n + i)] * std::sin(p); } har += 2 * (re * re + im * im) / n; }
        in("aliasing with 6 dB of clipping at 7 kHz, dB", 10 * std::log10(std::max((tot - har) / tot, 1e-12)), -120, -28); }
}

// 1 kHz, -30 dBu then +10 dBu, THRESHOLD -10, RATIO fully up, hard knee: times to 63 % and 95 % of the change in dB
static void stepTimes(Settings s, float hold, float rel, double t[4])
{
    Run r; const float lo = dbuAmp(-30), hi = dbuAmp(10);
    r.go(s, 0.5f, sine(1000, lo)); r.go(s, hold, sine(1000, hi)); r.go(s, rel, sine(1000, lo));
    std::vector<float> g; const int w = 48;     // gain per millisecond
    for (size_t i = 0; i + w <= r.L.size(); i += w) { double o = 0, a = 0; const double amp = (i >= 24000 && i < 24000 + (size_t)(hold * 48000)) ? hi : lo; for (int k = 0; k < w; ++k) o += r.L[i + (size_t)k] * r.L[i + (size_t)k]; a = amp * amp * 0.5 * w; g.push_back((float)(10 * std::log10(o / a))); }
    const size_t on = 500, off = on + (size_t)(hold * 1000); const float full = g[off - 1];
    int k = 0; for (double f : { 0.63, 0.95 }) { size_t i = on; while (i < off && g[i] > full * f) ++i; t[k++] = (double)(i - on) + 1; }
    for (double f : { 0.37, 0.05 }) { size_t i = off + 3;   // the loud tone's last wiggle through the filters is over
        while (i < g.size() && g[i] < full * f) ++i;
        t[k++] = (double)(i - off) + 1; }
}
static void timing()
{
    double t[4]; Settings s = both(both(both(base(), oThreshold, -10), oRatio, 1), oGate, -50); s.v[kLink] = 0;   // one channel's detector: linked halves its time
    stepTimes(s, 1, 1, t);
    in("PEAK, ATTACK min: 63 % in ms (reference 3)", t[0], 1, 5); in("PEAK, ATTACK min: 95 % in ms (reference 43)", t[1], 28, 58);
    in("PEAK, RELEASE min: 63 % in ms (reference 38)", t[2], 26, 50); in("PEAK, RELEASE min: 95 % in ms (reference 86)", t[3], 60, 112);
    stepTimes(both(both(s, oAttack, 200), oRelease, 3000), 2, 6, t);
    in("PEAK, ATTACK max: 63 % in ms (reference 72)", t[0], 50, 94); in("PEAK, ATTACK max: 95 % in ms (reference 170)", t[1], 119, 221);
    in("PEAK, RELEASE max: 63 % in ms (reference 977)", t[2], 684, 1270); in("PEAK, RELEASE max: 95 % in ms (reference 2880)", t[3], 2016, 3744);
    double a[4], b[4]; Settings q = both(s, oDetector, 0);
    stepTimes(q, 1, 1, a); stepTimes(both(both(q, oAttack, 200), oRelease, 3000), 1, 1, b);
    in("RMS: attack 63 % in ms (reference 30)", a[0], 14, 42); in("RMS: attack 95 % in ms (reference 96)", a[1], 60, 130);
    in("RMS: release 63 % in ms (reference 109)", a[2], 76, 142); in("RMS: release 95 % in ms (reference 175)", a[3], 122, 228);
    double d = 0; for (int i = 0; i < 4; ++i) d += std::fabs(a[i] - b[i]);
    in("RMS: ATTACK and RELEASE do nothing (difference, ms)", d, 0, 0);
    // stereo link: only the left is loud, both must duck alike
    for (int link = 0; link < 2; ++link)
    {
        Settings k = both(both(base(), oThreshold, -20), oRatio, 1); k.v[kLink] = (float)link; Run r; const float hi = dbuAmp(5), lo = dbuAmp(-30);
        r.go(k, 1, [=](double x, float& l, float& rr) { const float w = (float)std::sin(6283.185307 * x); l = hi * w; rr = lo * w; });
        const float gl = toDb(r.rms(r.L, 0.7, 1) * 1.41421f / hi), gr = toDb(r.rms(r.R, 0.7, 1) * 1.41421f / lo);
        if (link) in("linked: left minus right reduction, dB", gl - gr, -0.02, 0.02); else in("dual mono: the quiet side is left alone, dB", gr, -0.05, 0.05);
    }
    { // ghost kick: reduction must repeat with the clock, at the right spacing
        Settings k = both(both(base(), oThreshold, -20), oRatio, 0.9f); k = both(k, oRelease, 150); k.v[kKeySource] = 1; k.v[kKickLength] = 80; k.v[kClockRate] = 1;
        Run r; r.clk.valid = r.clk.playing = true; r.clk.bpm = 120; r.go(k, 4, sine(1000, 0.05f)); std::vector<int> hits; float prev = 0; bool armed = true;
        for (size_t i = 0; i + 480 < r.L.size(); i += 480) { double q2 = 0; for (size_t j = 0; j < 480; ++j) q2 += r.L[i + j] * r.L[i + j]; const float g = (float)(10 * std::log10(q2 / 480 / (0.05 * 0.05 / 2))); if (armed && g < -8) { hits.push_back((int)(i / 480)); armed = false; } if (g > -5) armed = true; prev = g; }
        (void)prev; in("ghost kick: hits in 4 s at 120 BPM, 1/4", (double)hits.size(), 7, 9);
        double worst = 0; for (size_t i = 2; i < hits.size(); ++i) worst = std::max(worst, std::fabs((hits[i] - hits[i - 1]) - 50.0)); in("ghost kick: spacing error, x 10 ms", worst, 0, 1); }
}
static void gates()
{
    for (float thr : { -10.0f, -30.0f })
    {
        Settings s = both(base(), oGate, thr); s = both(s, oRatio, 0);
        in("gate: 2 dB over the dial is open, dB", gainAt(s, thr + 2), -0.2, 0.1);
        in("gate: 9 dB under the dial is shut, dB", gainAt(s, thr - 9), -36, -28);
        Run r; r.go(s, 0.5f, sine(1000, dbuAmp(thr + 6))); r.go(s, 0.5f, sine(1000, dbuAmp(thr - 5)));
        in("gate: 5 dB under still holds once open (hysteresis 6.8)", toDb(r.rms(r.L, 0.8, 1) * 1.41421f / dbuAmp(thr - 5)), -0.2, 0.1);
    }
    in("gate OFF: a very quiet tone passes, dB", gainAt(both(both(base(), oGate, -50), oRatio, 0), -70), -0.1, 0.1);
    Settings s = both(both(both(base(), oGate, -20), oRatio, 0), oGateRate, 20); Run r; const float hi = dbuAmp(0), lo = dbuAmp(-40);
    r.go(s, 0.5f, sine(1000, hi)); r.go(s, 0.5f, sine(1000, lo)); auto g = [&](double t) { return toDb(r.rms(r.L, t, t + 0.004) * 1.41421f / lo); };
    in("gate: 30 ms after the signal stops it is still open", g(0.530), -0.5, 0.5); in("gate: 120 ms after, at the fastest RATE, it is shut", g(0.620), -36, -25);
}
static void bent()
{
    Rng q(77); double diff = 0; auto noise = [&](double t, float& l, float& r) { const float e = (float)std::exp(-8.0 * std::fmod(t, 0.25)); l = 0.6f * e * q.next(); r = 0.6f * e * q.next(); };
    for (int k = 0; k < kNumProgs; ++k)
    {
        Settings a; std::copy(kProgs[k].v, kProgs[k].v + kNumUser, a.v); a.v[kBend] = 0; Settings b = a; for (int i = kSag; i < kCap; ++i) { a.v[i] = 0; b.v[i] = 37.0f + (float)i; } a.v[kCap] = 0; b.v[kCap] = 2;
        Run x, y; q = Rng(77); x.go(a, 0.5f, noise); q = Rng(77); y.go(b, 0.5f, noise);
        for (size_t i = 0; i < x.L.size(); ++i) diff += (x.L[i] != y.L[i]) + (x.R[i] != y.R[i]);
    }
    in("BEND off: samples that differ, whatever the bend knobs say", diff, 0, 0);
    Settings on; std::copy(kProgs[2].v, kProgs[2].v + kNumUser, on.v); for (int i = kSag; i <= kCap; ++i) on.v[i] = 0; Settings off = on; on.v[kBend] = 1;
    { Run x, y; q = Rng(77); x.go(on, 0.5f, noise); q = Rng(77); y.go(off, 0.5f, noise); double d = 0; for (size_t i = 0; i < x.L.size(); ++i) d += x.L[i] != y.L[i]; in("BEND on with every bend at zero: samples that differ", d, 0, 0); }
    for (int i = kSag; i <= kCap; ++i)
    {
        Settings s = on; s.v[i] = i == kCap ? 1.0f : 80.0f; s.v[kA + oDetector] = i == kCap ? 0.0f : 1.0f; Settings ref = off; ref.v[kA + oDetector] = s.v[kA + oDetector];
        Run x, y; q = Rng(77); x.go(s, 1, noise); q = Rng(77); y.go(ref, 1, noise); double d = 0, e = 0; for (size_t k = 0; k < x.L.size(); ++k) { d += (double)(x.L[k] - y.L[k]) * (x.L[k] - y.L[k]); e += (double)y.L[k] * y.L[k]; }
        char name[64]; std::snprintf(name, sizeof name, "bend %d is heard: difference re the stock sound, dB", i - kSag); in(name, 10 * std::log10(d / e + 1e-12), -45, 25);
    }
}
static void robust()
{
    Rng q(5); double worst = 0; int nan = 0; const float span[kNumUser][2] = { { -24, 12 }, { -40, 20 }, { 0, 1 }, { .1f, 200 }, { 50, 3000 }, { -20, 20 }, { -50, -10 }, { 20, 2000 }, { 0, 1 }, { 0, 1 }, { 0, 1 }, { 0, 1 },
        { -40, 20 }, { 0, 1 }, { .1f, 200 }, { 50, 3000 }, { -20, 20 }, { -50, -10 }, { 20, 2000 }, { 0, 1 }, { 0, 1 }, { 0, 1 }, { 0, 1 }, { 0, 1 }, { -12, 24 }, { 0, 100 },
        { 0, 2 }, { 20, 500 }, { 0, 1 }, { 0, 4 }, { -20, 20 }, { 10, 400 }, { -50, 50 }, { 0, 1 }, { 0, 1 }, { 0, 3 }, { 0, 100 },
        { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 2 }, { 0, 1 } };
    for (float fs : { 44100.0f, 48000.0f, 96000.0f })
    {
        Run r(fs); r.clk.valid = true; r.clk.playing = true;
        for (int k = 0; k < 2500; ++k)
        {
            Settings s; for (int i = 0; i < kNumUser; ++i) { const float u = q.next() * 0.5f + 0.5f; s.v[i] = span[i][0] + (span[i][1] - span[i][0]) * (u < 0.1f ? 0 : u > 0.9f ? 1 : u); }
            s.v[kLevel] = 0; const int kind = k % 7; const float a = kind == 3 ? 40.0f : 1.0f;
            r.L.clear(); r.R.clear();
            r.go(s, (float)(32 + (k * 37) % 480) / fs, [&](double, float& l, float& rr) { l = kind == 0 ? 0.0f : kind == 5 ? NAN : kind == 6 ? INFINITY : a * q.next(); rr = kind == 1 ? 1.0f : a * q.next(); }, 512);
            for (float x : r.L) { if (!std::isfinite(x)) ++nan; worst = std::max(worst, (double)std::fabs(x)); } for (float x : r.R) { if (!std::isfinite(x)) ++nan; worst = std::max(worst, (double)std::fabs(x)); }
        }
        Settings s; std::copy(kProgs[0].v, kProgs[0].v + kNumUser, s.v); r.L.clear(); r.R.clear(); r.go(s, 3, [](double, float& l, float& rr) { l = rr = 0; });
        in("after 2500 random blocks, 3 s of silence is silent, dBFS", toDb(r.rms(r.L, 2, 3)), -200, -90);
        r.L.clear(); r.R.clear(); r.t = 0; r.go(both(base(), oRatio, 0), 1.0f, sine(1000, 0.3f)); in("... and it works again: unity, dB", toDb(r.rms(r.L, 0.7, 1) * 1.41421f / 0.3f), -0.1, 0.1);
    }
    in("NaN or infinite samples", nan, 0, 0); in("largest sample (the dry path passes +32 dBFS input)", worst, 0, 100);
    Settings s; std::copy(kProgs[2].v, kProgs[2].v + kNumUser, s.v); Run a, b; q = Rng(9); std::vector<float> n(48000); for (float& x : n) x = q.next() * 0.4f; auto src = [&](double t, float& l, float& r) { l = r = n[(size_t)(t * 48000 + 0.5) % n.size()]; };
    a.go(s, 1, src, 32); b.go(s, 1, src, 480); double d = 0; for (size_t i = 0; i < 47000; ++i) d = std::max(d, (double)std::fabs(a.L[i] - b.L[i])); in("block size 32 against 480: largest difference", d, 0, 1e-6);
}
// a plain drum-and-chord loop at a sensible track level, made here
static void loop(double t, float& l, float& r)
{
    static Rng n(3); const double b = std::fmod(t, 0.5), h = std::fmod(t, 0.125), s = std::fmod(t + 0.5, 1.0);
    const double kick = std::exp(-b * 14) * std::sin(6.2832 * (48 * b + 3.2 * (1 - std::exp(-b * 38)))), sn = std::exp(-s * 22) * (0.6 * n.next() + 0.4 * std::sin(6.2832 * 190 * s)), hat = std::exp(-h * 70) * n.next();
    const double ch = std::sin(6.2832 * 220 * t) + std::sin(6.2832 * 277.2 * t) + std::sin(6.2832 * 329.6 * t);
    l = (float)(0.42 * kick + 0.28 * sn + 0.07 * hat + 0.05 * ch); r = (float)(0.42 * kick + 0.26 * sn + 0.08 * hat + 0.05 * ch);
}
#if defined(__SANITIZE_ADDRESS__)
constexpr double kCpuLimit = 100;      // the sanitizers slow the code several times over: only "keeps up" can be asked here
#else
constexpr double kCpuLimit = 12;
#endif
static void external()          // SC 1..4: the detector hears another track, not the input
{
    Settings s = both(both(both(base(), oThreshold, -10), oRatio, 1), oRelease, 50); s.v[kKeySource] = 3;
    auto level = [&](const float* key, Settings q) { Engine e; e.prepare(48000); std::vector<float> a(24000), l(24000), r(24000); for (int i = 0; i < 24000; ++i) a[(size_t)i] = dbuAmp(0) * std::sin(0.1308997f * (float)i);
        e.process(q, Clock(), a.data(), a.data(), l.data(), r.data(), 24000, key); double p = 0; for (int i = 12000; i < 24000; ++i) p += l[(size_t)i] * l[(size_t)i]; return toDb((float)std::sqrt(p / 12000) * 1.41421f / dbuAmp(0)); };
    std::vector<float> key(24000); for (int i = 0; i < 24000; ++i) key[(size_t)i] = dbuAmp(10) * std::sin(0.0065f * (float)i);
    in("SC: no sender, a loud input is left alone, dB", level(nullptr, s), -0.05, 0.05);
    in("SC: a +10 dBu key over a -10 dBu threshold ducks, dB", level(key.data(), s), -24, -14);
    s.v[kKeySource] = 0; in("INPUT: the same key is ignored (input 10 over), dB", level(key.data(), s) - level(nullptr, s), -0.001, 0.001);
    s.v[kKeySource] = 6; s.v[kKeyCut] = 500; in("SC with LOW CUT: a 50 Hz key hardly ducks, dB", level(key.data(), s), -3, 0.05);
}
static void programs()
{
    std::vector<float> dl; { double e = 0, p = 0; for (int i = 0; i < 48000 * 4; ++i) { float l, r; loop(i / 48000.0, l, r); if (i >= 48000) { e += l * l; p = std::max(p, (double)std::fabs(l)); } } dl.push_back((float)std::sqrt(e / 144000)); std::printf("loop: %.1f dBFS rms, %.2f peak\n", toDb(dl[0]), p); }
    double cpu = 0;
    for (int k = 0; k < kNumProgs; ++k)
    {
        Settings s; std::copy(kProgs[k].v, kProgs[k].v + kNumUser, s.v); Run r; r.clk.valid = r.clk.playing = true; const auto t0 = std::chrono::steady_clock::now(); r.go(s, 4, loop);
        cpu = std::max(cpu, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 4);
        float pk = 0; for (float x : r.L) pk = std::max(pk, std::fabs(x)); char nm[96]; std::snprintf(nm, sizeof nm, "%-20s level re dry, dB (peak %.2f)", kProgs[k].name, pk);
        in(nm, toDb(r.rms(r.L, 1, 4)) - toDb(dl[0]), k < kNumProgs - 5 ? -3.5 : -6, k < kNumProgs - 5 ? 2.5 : 4); in("   peak", pk, 0.05, 1.0);
    }
    in("CPU, worst program, % of one core here (test build)", cpu * 100, 0, kCpuLimit);
}
int main(int argc, char** argv)
{
    const std::string g = argc > 1 ? argv[1] : "";
    if (g == "trim")            // the OUTPUT change each program needs to sit at the dry loop's level (tools/level_trim.py)
    {
        double e = 0; for (int i = 48000; i < 192000; ++i) { float l, r; loop(i / 48000.0, l, r); e += l * l; } const float dry = toDb((float)std::sqrt(e / 144000));
        for (int k = 0; k < kNumProgs; ++k) { Settings s; std::copy(kProgs[k].v, kProgs[k].v + kNumUser, s.v); Run r; r.clk.valid = r.clk.playing = true; r.go(s, 4, loop); std::printf("%.2f %s\n", dry - toDb(r.rms(r.L, 1, 4)), kProgs[k].name); }
        return 0;
    }
    if (g.empty() || g == "curves") curves();
    if (g.empty() || g == "timing") timing();
    if (g.empty() || g == "gate") gates();
    if (g.empty() || g == "bent") bent();
    if (g.empty() || g == "robust") robust();
    if (g.empty() || g == "external") external();
    if (g.empty() || g == "programs") programs();
    std::printf("%s: %d checks, %d failed\n", g.empty() ? "all" : g.c_str(), count, bad);
    return bad ? 1 : 0;
}
