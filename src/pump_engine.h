// pump_engine.h - Pumpz: a 1991-style budget rack compressor / limiter / gate, modelled from its circuit.
//
// SPDX-License-Identifier: MIT
//
// Written for this plugin from the unit's published part values (service-manual schematic) and the chips' data sheets.
// docs/DESIGN.md lists every value, where it comes from and which ones are estimates.
//
// Signal flow, per channel, at twice the host's rate (six-coefficient half-band pair each way, no latency):
//
//   in > [Input] > input buffer (clips at the op-amp's swing) ----------------> VCA > output buffer (clips) > [Mix] > out
//                        |                                                       ^
//                        +-> SIDE CHAIN (low cut, ghost kick) > log RMS detector |  control voltage, 6.1 mV per dB
//                        |       > THRESHOLD > knee diode + RATIO > ATTACK/RELEASE > program smoothing --+
//                        +-> 34 Hz high-pass > rectifier > comparator > hold > RATE ---------------------+
//                                                                              OUTPUT knob --------------+
//
// Things the unit does that a textbook compressor does not, all from the circuit:
//   * the "hard" knee is a silicon diode's, a few dB wide; SOFT puts 1 k across the diode, so it starts earlier;
//   * RATIO fully up is a little past infinity: louder in, slightly quieter out;
//   * two thirds of any extra gain reduction lands at once, the last third and all of the release go through 22 ms;
//   * in RMS mode ATTACK and RELEASE are out of the circuit: the detector's own 35 ms does it all;
//   * linked, the two detectors share one timing node: the mean of both powers, with half the time constant;
//   * compressor, OUTPUT and gate are summed as currents into one unbuffered 33 ohm node, so they load each other.
//
// Realtime: no allocation, locks or calls out. Settings are read once a block; the knee table is rebuilt only when
// RATIO or the knee switch changed.
#ifndef PUMP_ENGINE_H
#define PUMP_ENGINE_H

#include "pump_params.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace pmp {

// ---- cheap maths (relative error under 1e-4: 0.001 dB) --------------------------------------------------------
inline float fastLog2(float x)
{
    uint32_t i;
    std::memcpy(&i, &x, 4);
    const int e = (int)(i >> 23) - 127;
    i = (i & 0x007fffffu) | 0x3f800000u;
    float m;
    std::memcpy(&m, &i, 4);
    const float t = (m - 1.0f) / (m + 1.0f), t2 = t * t;                         // atanh series
    return (float)e + 2.885390082f * t * (1.0f + t2 * (0.333333333f + t2 * (0.2f + t2 * 0.142857143f)));
}
inline float fastExp2(float x)
{
    x = std::min(std::max(x, -120.0f), 120.0f);
    const float fl = std::floor(x);
    const float f = x - fl;
    const uint32_t i = (uint32_t)((int)fl + 127) << 23;
    float p;
    std::memcpy(&p, &i, 4);
    return p * (1.0f + f * (0.693147181f + f * (0.240226507f + f * (0.0555041087f + f * (0.00961812911f + f * 0.00133335581f)))));
}

// ---- half-band pair (Valenzuela & Constantinides, 80 dB) ------------------------------------------------------
struct HalfBand
{
    float x[6] = {}, y[6] = {};
    static constexpr float c[6] = { 0.060297391f, 0.215971445f, 0.41259072f, 0.604358626f, 0.772715654f, 0.923886139f };
    void reset() { std::fill(x, x + 6, 0.0f); std::fill(y, y + 6, 0.0f); }
    inline float branch(int first, float in)
    {
        for (int k = first; k < 6; k += 2)
        {
            const float o = x[k] + c[k] * (in - y[k]);
            x[k] = in; y[k] = o; in = o;
        }
        return in;
    }
    inline void up(float in, float& a, float& b) { a = branch(0, in); b = branch(1, in); }
    inline float down(float a, float b) { const float u = branch(0, b), v = branch(1, a); return 0.5f * (u + v); }
};

// ---- the circuit ----------------------------------------------------------------------------------------------
namespace ckt {
constexpr float kFullScale = 13.8f;            // volts at the jack for a full-scale sample: 0 dBFS sine = +22 dBu
constexpr float kSwing = 13.5f;                // the op-amps' output swing
constexpr float kPerDb = 0.0061f;              // detector and VCA: 6.1 mV per dB
constexpr float kDetZero = 0.067f;             // volts RMS at which the detector reads 0 V (6.7 uA through 10 k)
constexpr float kTauRms = 0.0347f;             // 0.026 V x 22 uF / 16.5 uA
constexpr float kTauPeak = 0.000158f;          // 0.026 V x 0.1 uF / 16.5 uA
constexpr float kChargeLimit = 60.0f;          // how much faster than its leak the timing cap can be charged (estimate)
constexpr float kDetGain = 20.0f / 3.0f;       // R16 / R17
constexpr float kThrGain = 0.2f;               // R16 / R18
constexpr float kDiodeIs = 2.52e-9f, kDiodeNVt = 0.0453f;   // 1N4148
constexpr float kSoftR = 1000.0f;              // R83
constexpr float kRatioPot = 1000.0f, kRatioShunt = 470.0f, kRatioAmp = 3.2f;   // R120, R213, 1 + R20 / R21
constexpr float kG33 = 1.0f / 33.0f, kG620 = 1.0f / 620.0f, kG560 = 1.0f / 560.0f, kGOut = 1.0f / 5800.0f;
constexpr float kGall = kG33 + kG620 + kG560 + kGOut;       // everything on the control node
constexpr float kBias = 0.22f;                 // R215 / R214
constexpr float kGateAmp = 21.3f;              // R37 / R39
constexpr float kGateHyst = 0.457f;            // -6.8 dB: the comparator's two levels at the top of the gate pot
}  // namespace ckt

// Steady gain-reduction slope with the diode fully on: dB of reduction per dB of input, from the RATIO rotation.
inline float ratioSlope(float rot)
{
    const float low = std::max(rot * ckt::kRatioPot, 0.0f), top = (1.0f - rot) * ckt::kRatioPot;
    const float up = top * ckt::kRatioShunt / (top + ckt::kRatioShunt);
    return low / (low + up) * ckt::kDetGain * ckt::kRatioAmp * ckt::kG620 / (ckt::kG33 + ckt::kG620 + ckt::kGOut);
}

// The knee: node A sits a diode above the inverted, scaled detector and works into the RATIO pot. Solved once per
// setting into a table over the op-amp's output voltage (its threshold term is a plain offset, so it needs no rebuild).
struct Knee
{
    static constexpr int kN = 512;
    static constexpr float kLo = -5.0f, kHi = 1.0f;
    float t[kN + 1] = {};
    float rot = -1.0f;
    int hard = -1;
    void build(float r, int h)
    {
        if (r == rot && h == hard) return;
        rot = r; hard = h;
        const float low = r * ckt::kRatioPot, top = (1.0f - r) * ckt::kRatioPot;
        const float up = top * ckt::kRatioShunt / (top + ckt::kRatioShunt);
        const float load = low + up, tap = low / load * ckt::kRatioAmp;
        const float gs = h ? 0.0f : 1.0f / ckt::kSoftR;
        float vd = 0.0f;
        for (int i = kN; i >= 0; --i)                       // from "off" downwards: the last answer starts the next
        {
            const float v7 = kLo + (kHi - kLo) * (float)i / (float)kN;
            for (int k = 0; k < 24; ++k)                    // Newton on the diode's own voltage
            {
                const float e = std::exp(std::min(vd / ckt::kDiodeNVt, 40.0f));
                const float cur = ckt::kDiodeIs * (e - 1.0f) + vd * gs;
                const float f = vd + cur * load + v7;
                const float df = 1.0f + load * (ckt::kDiodeIs * e / ckt::kDiodeNVt + gs);
                const float step = std::min(std::max(f / df, -0.1f), 0.1f);
                vd -= step;
                if (std::fabs(step) < 1e-6f) break;
            }
            t[i] = std::max((vd + v7) * tap, -ckt::kSwing);
        }
    }
    inline float operator()(float v7) const
    {
        const float x = std::min(std::max((v7 - kLo) * ((float)kN / (kHi - kLo)), 0.0f), (float)kN - 0.001f);
        const int i = (int)x;
        return t[i] + (t[i + 1] - t[i]) * (x - (float)i);
    }
};

struct Rng
{
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed) {}
    inline float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(int32_t)s * 4.6566129e-10f; }
};

struct Settings { float v[kNumUser]; };
struct Clock { bool valid = false; bool playing = false; double bpm = 120.0, ppq = 0.0; };

// What the screen shows: written by the audio thread, read by the screen thread (relaxed atomics, whole values only).
struct Screen
{
    std::atomic<float> gr[2]{ { 0.0f }, { 0.0f } }, io[2]{ { -60.0f }, { -60.0f } };
    std::atomic<int> open[2]{ { 1 }, { 1 } };
    static constexpr int kRing = 64;
    std::atomic<float> level[kRing], cut[kRing];
    std::atomic<uint32_t> count{ 0 };
    Screen() { for (int i = 0; i < kRing; ++i) { level[i].store(0.0f); cut[i].store(0.0f); } }
};

class Engine
{
public:
    void prepare(float hostRate)
    {
        fs_ = std::min(std::max(hostRate, 8000.0f), 192000.0f);
        dt_ = 0.5f / fs_;
        reset();
    }
    void reset()
    {
        for (Chan& c : ch_) c.reset();
        master_ = Smooth(); blend_ = Smooth(); in_ = Smooth();
        first_ = true;
        kickEnv_ = kickPhase_ = 0.0f; lastStep_ = -1000000000; freePpq_ = 0.0;
        load_ = 0.0f; motor_ = 0.0f; hum_ = 0.0f; wander_ = 0.0f; hop_ = 0; hopPeak_ = hopCut_ = 0.0f;
        noise_ = Rng(0x51f15e5u); bent_ = Rng(0x0badcafu);
    }
    Screen& screen() { return screen_; }

    void process(const Settings& s, const Clock& clk, const float* inL, const float* inR, float* outL, float* outR, int n, const float* ext = nullptr)
    {
        // ext: another track's audio (DualBank SC Send), heard by the detector while SIDE CHAIN is on SC 1..4; may be null
        setup(s, clk);
        for (int i = 0; i < n; ++i)
        {
            const float rawL = finite(inL[i]), rawR = finite(inR[i]);
            tickKick();
            float a[2], b[2];
            ch_[0].up.up(rawL, a[0], b[0]);
            ch_[1].up.up(rawR, a[1], b[1]);
            ext_ = ext != nullptr ? finite(ext[i]) * ckt::kFullScale : 0.0f;
            float oa[2], ob[2];
            step(a, oa);
            step(b, ob);
            master_.tick(); blend_.tick(); in_.tick();
            outL[i] = ceiling(ch_[0].down.down(oa[0], ob[0]), rawL) * master_.y;
            outR[i] = ceiling(ch_[1].down.down(oa[1], ob[1]), rawR) * master_.y;
            if (++hop_ >= hopLen_) hop();
        }
        for (int c = 0; c < 2; ++c)
        {
            screen_.gr[c].store(ch_[c].grHold, std::memory_order_relaxed);
            screen_.io[c].store(8.6859f * std::log(std::max(ch_[c].meter, 1e-6f) / 1.2303f / 1.4142f), std::memory_order_relaxed);
            screen_.open[c].store(ch_[linked_ ? 0 : c].open ? 1 : 0, std::memory_order_relaxed);
        }
    }

private:
    static inline float finite(float x) { return x > -64.0f && x < 64.0f ? x : 0.0f; }   // NaN fails both
    // The unit cannot put out more than full scale, but the half-band filters ring a little on a hard edge: that is
    // taken off here. A signal that already came in hotter than full scale keeps its own height (the dry side of MIX).
    static inline float ceiling(float x, float raw)
    {
        const float top = std::max(1.0f, std::fabs(raw));
        return std::min(std::max(x, -top), top);
    }
    static inline float clip(float v, float rail)       // the last volt rounds off, then it is flat
    {
        const float knee = rail - 1.0f, a = std::fabs(v);
        if (a <= knee) return v;
        const float o = a - knee, y = o >= 2.0f ? rail : knee + o - 0.25f * o * o;
        return v < 0.0f ? -y : y;
    }

    struct Smooth
    {
        float y = 0.0f, target = 0.0f, k = 0.0f;
        inline void tick() { y += (target - y) * k; }
    };

    struct Chan
    {
        HalfBand up, down;
        float power = 1e-8f;                      // the detector's log-domain filter, as mean square volts
        float cut = 0.0f;                         // side chain low cut, two one-poles
        float cut2 = 0.0f;
        float c39 = 0.0f, c40 = 0.0f, p = 0.0f, node = 0.0f, e = 0.0f;   // the envelope's capacitors (volts, negative = reducing)
        float outV = 0.0f;                        // OUTPUT's share of the control node, smoothed
        float hp = 0.0f, rect = 0.0f, avg = 0.0f, hold = 0.0f, c20 = 0.0f, c19 = 0.0f;   // the gate
        bool open = true;
        float block = 0.0f;                       // output coupling
        float meter = 0.0f, grHold = 0.0f;
        void reset() { *this = Chan(); }
    };
    // what one channel's controls come to, worked out once a block
    struct Panel
    {
        float thr = 0.0f, attack = 0.0f, release = 0.0f, outV = 0.0f;
        float gateOpen = 0.0f, gateShut = 0.0f, gateRate = 0.0f;
        bool gateOff = true, peak = false, meterIn = false, bypass = false;
    };

    inline float pole(float tau) const { return 1.0f - std::exp(-dt_ / std::max(tau, 1e-7f)); }

    void setup(const Settings& s, const Clock& clk)
    {
        const float* v = s.v;
        linked_ = v[kLink] >= 0.5f;
        bend_ = v[kBend] >= 0.5f;
        const float sag = bend_ ? v[kSag] * 0.01f : 0.0f;
        cross_ = bend_ ? v[kCross] * 0.01f : 0.0f;
        flip_ = bend_ ? v[kFlip] * 0.01f : 0.0f;
        motorAmt_ = bend_ ? v[kMotor] * 0.01f : 0.0f;
        chatter_ = bend_ ? v[kChatter] * 0.01f : 0.0f;
        finger_ = bend_ ? v[kFinger] * 0.01f : 0.0f;
        const int cap = bend_ ? (int)(v[kCap] + 0.5f) : 0;
        sag_ = sag;

        for (int c = 0; c < 2; ++c)
        {
            const float* k = v + (c == 0 || linked_ ? kA : kB);          // linked: channel A is the master
            Panel& p = panel_[c];
            // THRESHOLD: the pot's voltage. The onset (1 dB of reduction, hard knee) lands on the printed value.
            p.thr = (k[oThreshold] - kThrTrim) * ckt::kPerDb * ckt::kDetGain;
            p.attack = pole(std::max(k[oAttack] * 0.000235f, 0.000022f));  // R19 + R121 into C39: 22 us .. 47 ms
            p.release = pole(k[oRelease] * 0.000317f);                     // R78 + R122 into C40: 14 ms .. 0.95 s
            p.outV = k[oOutput] * ckt::kPerDb;
            p.gateOff = k[oGate] <= kGateOff;
            p.gateOpen = ckt::kGateAmp * 1.0954f * std::pow(10.0f, k[oGate] * 0.05f);   // a sine of that many dBu, peak
            p.gateShut = p.gateOpen * (ckt::kGateHyst + (1.0f - ckt::kGateHyst) * chatter_);
            p.gateRate = pole(k[oGateRate] * 0.0005f * (1.0f - 0.9f * chatter_));      // R125 into C20: 10 ms .. 1 s
            p.peak = k[oDetector] >= 0.5f;
            p.bypass = k[oBypass] >= 0.5f;
            p.meterIn = v[(c == 0 ? kA : kB) + oMeter] >= 0.5f;           // the meter switches stay separate when linked
            knee_[c].build(k[oRatio], k[oKnee] >= 0.5f ? 1 : 0);
            static constexpr float kCapTau[3] = { 1.0f, 0.01f, 10.0f };   // 22 uF, the misprint, a big one
            const float tau = (p.peak ? ckt::kTauPeak * (cap == 1 ? 0.1f : cap == 2 ? 100.0f : 1.0f) : ckt::kTauRms * kCapTau[cap]);
            det_[c] = pole(linked_ ? tau * 0.5f : tau);
        }
        shared_ = linked_ && cross_ <= 0.0f;
        kP_ = pole(4500.0f * 0.047e-6f);                 // R75 + R76 lift C71
        kN_ = pole(0.022f);                              // R77 into C37
        kE_ = pole(620.0f * 0.047e-6f);                  // R80 lifts C38
        kOut_ = pole(0.004f);
        kHp34_ = pole(1.0f / (6.2832f * 34.0f));
        kRect_ = 1.0f - pole(0.002f * (1.0f - 0.7f * chatter_));
        kAvg_ = pole(0.12f);
        kOpen_ = pole(0.00027f);
        kMeter_ = 1.0f - pole(0.094f);
        kGrHold_ = pole(0.03f);
        kCut_ = v[kKeyCut] > 20.5f ? pole(1.0f / (6.2832f * v[kKeyCut])) : 0.0f;
        kBlock_ = pole(0.032f);                          // 5 Hz
        kLoad_ = pole(0.18f);
        holdLen_ = 0.051f * (1.0f - chatter_);               // C45 against R89

        source_ = (int)(v[kKeySource] + 0.5f);
        listen_ = v[kKeyListen] >= 0.5f;
        level10_ = v[kOpLevel] >= 0.5f ? 3.818f : 1.0f;   // 1 + 6.2 k / 2.2 k: +11.6 dB in, the same off again at the end
        const bool modded = v[kVca] >= 0.5f;
        even_ = modded ? 0.00001f : 0.00035f;             // estimates, see docs/DESIGN.md
        odd_ = modded ? 0.000001f : 0.00003f;
        static constexpr float kHissV[4] = { 0.0f, 1.0f, 8.0f, 60.0f };
        hissV_ = kHissV[std::min(std::max((int)(v[kHiss] + 0.5f), 0), 3)] * 1.6e-5f * (modded ? 0.35f : 1.0f) * 2.45f;
        thump_ = v[kThump] * 0.01f * 0.02f * (modded ? 0.1f : 1.0f);   // volts of control feed-through per dB

        const float ks = 1.0f - std::exp(-1.0f / (0.008f * fs_));
        master_.k = blend_.k = in_.k = ks;
        master_.target = std::pow(10.0f, v[kLevel] * 0.05f);
        blend_.target = v[kMix] * 0.01f;
        in_.target = std::pow(10.0f, v[kInput] * 0.05f) * ckt::kFullScale * level10_;
        if (first_)
        {
            first_ = false;
            master_.y = master_.target; blend_.y = blend_.target; in_.y = in_.target;
            ch_[0].outV = panel_[0].bypass ? 0.0f : panel_[0].outV;
            ch_[1].outV = panel_[1].bypass ? 0.0f : panel_[1].outV;
        }

        // the ghost kick: a decaying burst patched into the side chain jack on every clock step
        static constexpr double kStep[5] = { 2.0, 1.0, 0.5, 1.0 / 3.0, 0.25 };   // quarter notes: 1/2 1/4 1/8 1/8T 1/16
        step_ = kStep[std::min(std::max((int)(v[kClockRate] + 0.5f), 0), 4)];
        shift_ = v[kKickShift] * 0.01;
        const double bpm = clk.bpm > 20.0 && clk.bpm < 400.0 ? clk.bpm : 120.0;
        ppqInc_ = bpm / 60.0 / (double)fs_;
        if (clk.valid && clk.playing) freePpq_ = clk.ppq;
        kickPeak_ = 1.0954f * std::pow(10.0f, v[kKickLevel] * 0.05f);
        kickFall_ = std::exp(-1.0f / (std::max(v[kKickLength], 5.0f) * 0.001f * 0.45f * fs_));
        kickRise_ = 1.0f - std::exp(-1.0f / (0.0008f * fs_));
        hopLen_ = (int)(0.07f * fs_);
    }

    inline bool clocked() const { return source_ == 1 || source_ == 2; }
    inline void tickKick()
    {
        if (!clocked()) return;
        const int64_t k = (int64_t)std::floor(freePpq_ / step_ - shift_);
        freePpq_ += ppqInc_;
        if (k != lastStep_) { if (lastStep_ > -1000000000) kickPhase_ = 0.0f; kickTarget_ = 1.0f; lastStep_ = k; }
        kickEnv_ += (kickTarget_ - kickEnv_) * kickRise_;
        kickTarget_ *= kickFall_;
        kickPhase_ += (45.0f + 130.0f * kickEnv_ * kickEnv_ * kickEnv_) / fs_;
        if (kickPhase_ >= 1.0f) kickPhase_ -= 1.0f;
    }

    // One sample at twice the host's rate, both channels.
    inline void step(const float* dry, float* out)
    {
        const float rail = sag_ > 0.0f ? ckt::kSwing * (1.0f - sag_ * (0.45f + 0.47f * std::min(load_, 1.0f))) : ckt::kSwing;
        float v[2], key[2], sq[2];
        const float kick = clocked() ? kickEnv_ * kickPeak_ : 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            v[c] = clip(dry[c] * in_.y, rail);
            float k = source_ == 1 ? 0.0f : source_ >= 3 ? ext_ : v[c];
            if (kCut_ > 0.0f && source_ != 1)
            {
                Chan& h = ch_[c];
                h.cut += (k - h.cut) * kCut_; k -= h.cut;
                h.cut2 += (k - h.cut2) * kCut_; k -= h.cut2;
            }
            key[c] = k;
            sq[c] = k * k + 0.5f * kick * kick;
        }
        if (sag_ > 0.0f) load_ += (std::min(std::max(std::fabs(v[0]), std::fabs(v[1])) * 0.25f, 1.0f) - load_) * kLoad_;

        if (linked_)
        {
            const float mean = 0.5f * (sq[0] + sq[1]);
            const float l = sq[0], r = sq[1];
            sq[0] = mean + (r - mean) * cross_;            // CROSS: each side listens to the other
            sq[1] = mean + (l - mean) * cross_;
        }
        else if (cross_ > 0.0f)
        {
            const float l = sq[0], r = sq[1];
            sq[0] = l + (r - l) * cross_;
            sq[1] = r + (l - r) * cross_;
        }

        float motor = 0.0f;
        if (motorAmt_ > 0.0f)                              // MOTOR: a comparator follower oscillates and drags the envelope
        {
            motor_ += (1.5f + 9.0f * motorAmt_) * dt_;
            if (motor_ >= 1.0f) motor_ -= 1.0f;
            const float t = motor_ < 0.12f ? motor_ / 0.12f : 1.0f - (motor_ - 0.12f) / 0.88f;
            motor = -motorAmt_ * 2.6f * t * t;
        }
        float hum = 0.0f;
        if (finger_ > 0.0f)                                // FINGER: mains hum from a hand on the control node
        {
            hum_ += 60.0f * dt_;
            if (hum_ >= 1.0f) hum_ -= 1.0f;
            wander_ += (bent_.next() * 0.5f + 0.5f - wander_) * dt_ * 3.0f;
            const float tri = hum_ < 0.5f ? 4.0f * hum_ - 1.0f : 3.0f - 4.0f * hum_;
            hum = finger_ * 10.0f * ckt::kPerDb * tri * (1.5f - 0.5f * tri * tri) * (0.4f + 1.2f * wander_);
        }

        for (int c = 0; c < 2; ++c)
        {
            if (c == 0 || !shared_) envelope(ch_[c], panel_[c], knee_[c], det_[c], sq[c], motor);
            else ch_[1].e = ch_[0].e;
            if (c == 0 || !linked_) gate(ch_[c], panel_[c], linked_ ? 2 : 1, v + c);
        }

        for (int c = 0; c < 2; ++c)
        {
            Chan& h = ch_[c];
            const Panel& p = panel_[c];
            Chan& g = linked_ ? ch_[0] : h;
            h.outV += ((p.bypass ? 0.0f : p.outV) - h.outV) * kOut_;

            // the control node: currents through 620, 560 and the OUTPUT feed into 33 ohm
            float ec = 0.0f, grDb = 0.0f;
            if (!p.bypass)
            {
                float comp = h.e * kNodeComp;
                if (flip_ > 0.0f) comp *= 1.0f - 1.7f * flip_;                 // FLIP: the control lead moves to the other port
                ec = h.outV + comp + g.c19 * kNodeGate + hum;
                ec = std::min(ec, 0.24f);
                grDb = -comp * (1.0f / ckt::kPerDb);
            }
            const float db = ec * (1.0f / ckt::kPerDb);
            const float gain = fastExp2(db * 0.166096405f);

            // the VCA: small even-order error from its port resistors, odd-order error that grows with reduction
            const float s = v[c];
            const float drive = 1.0f + 0.12f * std::fabs(db);
            float y = s * (1.0f + s * even_ + s * s * odd_ * drive);
            y = y * gain + db * thump_;
            if (hissV_ > 0.0f) y += noise_.next() * hissV_ * std::sqrt(0.5f + 0.5f * gain * gain);
            h.block += (y - h.block) * kBlock_;                                // output coupling: no DC, thumps decay
            y = clip(y - h.block, rail);

            const float lev = std::fabs((p.meterIn ? s : y));
            h.meter = std::max(lev, h.meter * kMeter_);
            const float shown = std::max(grDb, 0.0f);
            h.grHold = shown > h.grHold ? shown : h.grHold + (shown - h.grHold) * kGrHold_;
            hopPeak_ = std::max(hopPeak_, std::fabs(s));
            hopCut_ = std::max(hopCut_, shown);

            if (listen_)
            {
                const float t = kickPhase_ < 0.5f ? 4.0f * kickPhase_ - 1.0f : 3.0f - 4.0f * kickPhase_;
                y = clip(key[c] + kick * t * (1.5f - 0.5f * t * t), rail);
            }
            const float wet = y / (ckt::kFullScale * level10_);
            out[c] = dry[c] + (wet - dry[c]) * (listen_ ? 1.0f : blend_.y);
        }
    }

    inline void envelope(Chan& h, const Panel& p, const Knee& knee, float det, float sq, float motor)
    {
        // log-domain RMS: a one-pole on the power whose rise is limited by the timing cap's charge current
        h.power += std::min(sq - h.power, h.power * ckt::kChargeLimit) * det;
        h.power = std::max(h.power, 1e-9f);
        const float vdet = 3.01029996f * fastLog2(h.power * (1.0f / (ckt::kDetZero * ckt::kDetZero))) * ckt::kPerDb;   // volts above Iin0
        const float v7 = std::max(p.thr - (vdet - kZeroDb * ckt::kPerDb) * ckt::kDetGain, -ckt::kSwing);
        const float u = knee(v7) + motor;

        float src = u;
        if (p.peak)
        {
            h.c39 += (u - h.c39) * p.attack;
            h.c40 -= h.c40 * p.release;                                        // to ground through RELEASE
            if (h.c39 < h.c40) h.c40 = std::max(h.c39, h.c40 - 34000.0f * dt_);   // 16 mA into 0.47 uF
            src = h.c40;
        }
        else { h.c39 = u; h.c40 = u; }
        h.p = std::min(src, h.p + (ckt::kBias - h.p) * kP_);
        h.node += (h.p - h.node) * kN_;                                        // the slow third, and the release
        h.node = std::min(h.node, h.p * (2.0f / 3.0f) + ckt::kBias / 3.0f);   // two thirds at once
        h.e = std::min(std::min(h.node, h.e - h.e * kE_), 0.0f);
    }

    inline void gate(Chan& h, const Panel& p, int inputs, const float* v)
    {
        float in = v[0];
        if (inputs == 2 && std::fabs(v[1]) > std::fabs(in)) in = v[1];          // linked: the louder side opens it
        h.hp += (in - h.hp) * kHp34_;
        const float raw = std::fabs(in - h.hp) * ckt::kGateAmp;
        const float a = chatter_ > 0.0f ? raw : std::min(raw, ckt::kSwing);     // the bend also lifts the op-amp's ceiling
        h.rect = std::max(a, h.rect * kRect_);
        float openAt = p.gateOpen, shutAt = p.gateShut;
        bool off = p.gateOff;
        if (chatter_ > 0.0f)                                                   // CHATTER: the threshold rides the signal
        {
            h.avg += (h.rect - h.avg) * kAvg_;
            const float ride = h.avg * (0.6f + 0.55f * chatter_);
            openAt = off ? ride : std::max(openAt, ride);
            shutAt = openAt * 0.98f;
            off = false;
        }
        if (off || h.rect > openAt) { h.open = true; h.hold = holdLen_; }
        else if (h.rect < shutAt)
        {
            if (h.hold > 0.0f) h.hold -= dt_; else h.open = false;
        }
        else if (h.open) h.hold = holdLen_;
        if (h.open) h.c20 -= h.c20 * kOpen_; else h.c20 += (-11.25f - h.c20) * p.gateRate;
        // D5 and 1 k charge C19, 560 ohm empties it into the control node
        const float vb = h.c20 + 0.6f;
        const float i = (vb < h.c19 ? (vb - h.c19) * 1.0e-3f : 0.0f) - h.c19 * ckt::kG560;
        h.c19 = std::min(h.c19 + i * 1.0e6f * dt_, 0.0f);
    }

    void hop()
    {
        hop_ = 0;
        const uint32_t n = screen_.count.load(std::memory_order_relaxed);
        const float db = 8.6859f * std::log(std::max(hopPeak_, 1e-5f) / (ckt::kFullScale));
        screen_.level[n % Screen::kRing].store(std::min(std::max((db + 48.0f) / 48.0f, 0.0f), 1.0f), std::memory_order_relaxed);
        screen_.cut[n % Screen::kRing].store(std::min(hopCut_ / 24.0f, 1.0f), std::memory_order_relaxed);
        screen_.count.store(n + 1, std::memory_order_release);
        hopPeak_ = hopCut_ = 0.0f;
    }

    static constexpr float kZeroDb = 21.26f;     // 0 dBu above the detector's own zero (0.067 V)
    static constexpr float kThrTrim = 11.6f;     // the knee needs about half a volt: calibrated in tests/dsp_test.cpp
    static constexpr float kNodeComp = ckt::kG620 / (ckt::kG33 + ckt::kG620 + ckt::kGOut);
    static constexpr float kNodeGate = ckt::kG560 / ckt::kGall;

    float fs_ = 48000.0f, dt_ = 0.5f / 48000.0f;
    Chan ch_[2];
    Panel panel_[2];
    Knee knee_[2];
    float det_[2] = { 0.0f, 0.0f };
    Smooth master_, blend_, in_;
    bool first_ = true, linked_ = true, shared_ = true, bend_ = false, listen_ = false;
    float sag_ = 0, cross_ = 0, flip_ = 0, motorAmt_ = 0, chatter_ = 0, finger_ = 0;
    float load_ = 0, motor_ = 0, hum_ = 0, wander_ = 0;
    float kP_ = 0, kN_ = 0, kE_ = 0, kOut_ = 0, kHp34_ = 0, kRect_ = 0, kAvg_ = 0, kOpen_ = 0, kMeter_ = 0, kGrHold_ = 0, kCut_ = 0, kBlock_ = 0, kLoad_ = 0;
    float holdLen_ = 0.051f, level10_ = 1.0f, even_ = 0, odd_ = 0, hissV_ = 0, thump_ = 0;
    int source_ = 0;                             // INPUT, CLOCK, BOTH, then SC 1..4: another track
    float ext_ = 0.0f;
    double step_ = 1.0, shift_ = 0.0, ppqInc_ = 0.0, freePpq_ = 0.0;
    int64_t lastStep_ = -1000000000;
    float kickEnv_ = 0, kickTarget_ = 0, kickPeak_ = 1, kickFall_ = 0.99f, kickRise_ = 0.1f, kickPhase_ = 0;
    int hop_ = 0, hopLen_ = 3000;
    float hopPeak_ = 0, hopCut_ = 0;
    Rng noise_{ 0x51f15e5u }, bent_{ 0x0badcafu };
    Screen screen_;
};

}  // namespace pmp
#endif
