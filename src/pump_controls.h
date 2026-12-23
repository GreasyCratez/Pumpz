// pump_controls.h - Pumpz: every control's range, its grid and its text.
//
// SPDX-License-Identifier: MIT
//
// Each knob moves on a grid of `steps` positions. The skin's value read-outs are film strips with one frame per
// position, so the text on the screen, the text the MPC shows elsewhere and the number the engine gets are the same.
#ifndef PUMP_CONTROLS_H
#define PUMP_CONTROLS_H

#include "pump_engine.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace pmp {

enum class Fmt { Db, Dbu, Ratio, Ms, Pct, Hz, SignedPct, GateDb, Off };
struct Control { const char* id; const char* name; float lo, hi, def; float skew; int steps; Fmt fmt; };

// Skews put the value printed at noon on the panel at noon: 50 ms ATTACK, 500 ms RELEASE, 300 ms RATE.
constexpr Control kCtl[] = {
    /* 0 */ { "level", "Level", -24, 12, 0, 1, 181, Fmt::Db },
    { "thr", "Threshold", -40, 20, 4, 1, 121, Fmt::Dbu },
    { "ratio", "Ratio", 0, 1, 0.5f, 1, 101, Fmt::Ratio },
    { "attack", "Attack", 0.1f, 200, 10, 0.5f, 201, Fmt::Ms },
    { "release", "Release", 50, 3000, 180, 0.369f, 201, Fmt::Ms },
    { "output", "Output", -20, 20, 0, 1, 201, Fmt::Db },
    { "gate", "Gate", -50, -10, -50, 1, 81, Fmt::GateDb },
    { "gaterate", "Gate Rate", 20, 2000, 300, 0.355f, 201, Fmt::Ms },
    { "input", "Input", -12, 24, 0, 1, 181, Fmt::Db },
    { "mix", "Mix", 0, 100, 100, 1, 101, Fmt::Pct },
    { "keycut", "Low Cut", 20, 500, 20, 0.5f, 101, Fmt::Hz },
    { "kicklevel", "Kick Level", -20, 20, 10, 1, 81, Fmt::Dbu },
    { "kicklen", "Kick Length", 10, 400, 160, 1, 79, Fmt::Ms },
    { "kickshift", "Kick Shift", -50, 50, 0, 1, 101, Fmt::SignedPct },
    { "thump", "Thump", 0, 100, 10, 1, 101, Fmt::Off },
    { "sag", "Sag", 0, 100, 0, 1, 101, Fmt::Off },
    { "flip", "Flip", 0, 100, 0, 1, 101, Fmt::Off },
    { "cross", "Cross", 0, 100, 0, 1, 101, Fmt::Off },
    { "motor", "Motor", 0, 100, 0, 1, 101, Fmt::Off },
    { "chatter", "Chatter", 0, 100, 0, 1, 101, Fmt::Off },
    { "finger", "Finger", 0, 100, 0, 1, 101, Fmt::Off },
};
enum : int { cLevel, cThr, cRatio, cAttack, cRelease, cOutput, cGate, cGateRate, cInput, cMix, cKeyCut, cKickLevel, cKickLen, cKickShift,
             cThump, cSag, cFlip, cCross, cMotor, cChatter, cFinger };

// Which row of kCtl a parameter uses; -1 for a switch or a list.
inline int controlOf(int p)
{
    if (p == kLevel) return cLevel;
    if (p >= kA && p < kLink) { const int o = (p - kA) % kPerChannel; return o <= oGateRate ? cThr + o : -1; }
    switch (p)
    {
        case kInput: return cInput;
        case kMix: return cMix;
        case kKeyCut: return cKeyCut;
        case kKickLevel: return cKickLevel;
        case kKickLength: return cKickLen;
        case kKickShift: return cKickShift;
        case kThump: return cThump;
        case kSag: return cSag;
        case kFlip: return cFlip;
        case kCross: return cCross;
        case kMotor: return cMotor;
        case kChatter: return cChatter;
        case kFinger: return cFinger;
        default: return -1;
    }
}

inline float valueAt(const Control& c, int step)
{
    const float t = (float)step / (float)(c.steps - 1);
    return c.lo + (c.hi - c.lo) * (c.skew == 1.0f ? t : std::pow(t, 1.0f / c.skew));
}
inline int stepOf(const Control& c, float v)
{
    float t = (v - c.lo) / (c.hi - c.lo);
    t = t > 0.0f ? (t < 1.0f ? t : 1.0f) : 0.0f;
    if (c.skew != 1.0f) t = std::pow(t, c.skew);
    return (int)std::lround(t * (float)(c.steps - 1));
}

inline std::string textOf(const Control& c, float v)
{
    char b[32];
    switch (c.fmt)
    {
        case Fmt::Db: if (std::fabs(v) < 0.05f) return "0 dB"; std::snprintf(b, sizeof b, "%+.1f dB", (double)v); return b;
        case Fmt::GateDb: if (v <= kGateOff) return "Off"; std::snprintf(b, sizeof b, "%.1f dBu", (double)v); return b;
        case Fmt::Dbu: if (std::fabs(v) < 0.05f) return "0 dBu"; std::snprintf(b, sizeof b, "%+.1f dBu", (double)v); return b;
        case Fmt::Ratio:
        {
            const float left = 1.0f - ratioSlope(v);          // what the circuit really does past the knee
            if (left < 0.02f) return "INF:1";
            const float r = 1.0f / left;
            std::snprintf(b, sizeof b, r < 9.95f ? "%.1f:1" : "%.0f:1", (double)r); return b;
        }
        case Fmt::Ms:
            if (v < 9.95f) std::snprintf(b, sizeof b, "%.1f ms", (double)v);
            else if (v < 999.5f) std::snprintf(b, sizeof b, "%.0f ms", (double)v);
            else std::snprintf(b, sizeof b, "%.2f s", (double)v * 0.001);
            return b;
        case Fmt::Hz: if (v <= 20.5f) return "Off"; std::snprintf(b, sizeof b, "%.0f Hz", (double)v); return b;
        case Fmt::Off: if (v < 0.5f) return "Off"; std::snprintf(b, sizeof b, "%.0f %%", (double)v); return b;
        case Fmt::Pct: std::snprintf(b, sizeof b, "%.0f %%", (double)v); return b;
        case Fmt::SignedPct: if (std::fabs(v) < 0.5f) return "On the beat"; std::snprintf(b, sizeof b, "%+.0f %%", (double)v); return b;
    }
    return "";
}

// ---- what the lamps show ---------------------------------------------------------------------------------------
constexpr float kGrMarks[kLeds] = { 1, 2, 3, 4, 5, 6, 9, 12, 15, 20, 25, 30 };              // dB of reduction, right to left
constexpr float kIoMarks[kLeds] = { -30, -25, -20, -15, -10, -6, -4, -2, 0, 2, 4, 6 };       // dB re the unit's 0
constexpr int kCutRows = 7, kLevelRows = 9;                                                  // the scope's dot rows
constexpr float kCutMarks[kCutRows] = { 1, 3, 5, 8, 12, 16, 20 };
inline int lampsLit(const float* marks, int n, float v) { int k = 0; while (k < n && v >= marks[k]) ++k; return k; }

}  // namespace pmp
#endif
