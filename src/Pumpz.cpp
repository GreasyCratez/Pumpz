// Pumpz.cpp - Pumpz: a 1991-style budget rack compressor / limiter / gate with a ghost kick in its side chain.
// Insert effect for standalone MPCs.
//
// SPDX-License-Identifier: MIT
//
// The sound is in src/pump_engine.h (signal flow in its header); the parameter list and the programs are in
// src/pump_params.h; ranges and value texts are in src/pump_controls.h. This file feeds the engine and moves the lamps.
//
// The lamps: 12-LED rows for gain reduction and level per channel, the gate pair, and a scope of 20 dot-matrix columns.
// They are read-only parameters appended after the controls; nothing in the sound reads them.
//
// Threads: a screen thread writes and announces those parameters, the way Clampz, TouchEQ 8 and Wavez do (tested on a
// Key 61): one picture per 70 ms of sound, only what changed, so at most 46 x 14 = 660 announcements a second and none
// in silence. process() never calls the host (the exception: the short report after a preset pick, gc_preset_report.h)
// and shares only relaxed atomics with the screen thread.
//
// prepare() / reset() may arrive on another thread while process() runs, so they only raise a flag.
// The MPC gives effects no MIDI and no side chain input. Two ways round it: the ghost kick follows its clock, and SC 1..4
// hear another track through the companion plugin DualBank SC Send (src/scbus.h: a small shared-memory file, mapped once
// in the constructor; the audio thread only does relaxed atomic loads). That signal arrives one or two blocks late.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "pump_controls.h"
#include "scbus.h"               // DualBank SC Send's channels, the same file as in DualBank 2

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace pmp;

class Pumpz : public mpc::Plugin
{
public:
    Pumpz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        knob(cLevel);                                              // 0: our output trim
        channel("a_", "");                                         // 1..11: the front panel, channel A
        channel("b_", "B ");                                       // 12..22: channel B
        addParam(boolParam("link", "Stereo Link", true));          // in: channel A's controls set both channels
        knob(cInput);
        knob(cMix);
        list("keysource", "Side Chain", { "Input", "Clock", "Both", "SC 1", "SC 2", "SC 3", "SC 4" }, 0);   // what the detector hears
        knob(cKeyCut);                                             // side chain low cut
        addParam(boolParam("keylisten", "Listen", false));         // hear the side chain
        list("clockrate", "Kick Rate", { "1/2", "1/4", "1/8", "1/8T", "1/16" }, 1);
        knob(cKickLevel);
        knob(cKickLen);
        knob(cKickShift);
        list("oplevel", "Op Level", { "+4 dBu", "-10 dBV" }, 0);   // the rear switch
        list("vca", "VCA", { "Stock", "Modded" }, 0);
        list("hiss", "Hiss", { "Off", "Unit", "Worn", "Dying" }, 1);
        knob(cThump);                                              // control voltage leaking into the sound
        for (int c = cSag; c <= cFinger; ++c) knob(c);             // BENT
        list("cap", "C43 Cap", { "22u", ".22u", "220u" }, 0);
        addParam(boolParam("bend", "Bend", false));
        char id[16], name[16];
        auto lamp = [this](const char* i, const char* n) { Param p = floatParam(i, n, 0.0f, 1.0f, 0.0f, "", 4); p.automatable = false; addParam(p); };
        lamp("d_gra", "GR Lamps A"); lamp("d_grb", "GR Lamps B"); lamp("d_ioa", "IO Lamps A"); lamp("d_iob", "IO Lamps B");
        lamp("d_gta", "Gate Lamp A"); lamp("d_gtb", "Gate Lamp B");
        for (int i = 0; i < kColumns; ++i) { std::snprintf(id, sizeof id, "d_lev%02d", i); std::snprintf(name, sizeof name, "Scope In %d", i + 1); lamp(id, name); }
        for (int i = 0; i < kColumns; ++i) { std::snprintf(id, sizeof id, "d_cut%02d", i); std::snprintf(name, sizeof name, "Scope Cut %d", i + 1); lamp(id, name); }
        if (numParams() != kNumParams) mpc::log("Pumpz: parameter count mismatch");
        for (const Prog& p : kProgs)
        {
            std::vector<float> v((size_t)kNumParams, 0.0f);
            std::copy(p.v, p.v + kNumUser, v.begin());
            addProgram(p.name, v);
        }
        for (int i = 0; i < kNumUser; ++i)                         // the grids, so process() needs no pow()
        {
            const int c = controlOf(i);
            if (c < 0) continue;
            grid_[i].resize((size_t)kCtl[c].steps);
            for (int k = 0; k < kCtl[c].steps; ++k) grid_[i][(size_t)k] = valueAt(kCtl[c], k);
        }
        std::fill(std::begin(shown_), std::end(shown_), -1.0f);
    }

    ~Pumpz() override { stopScreen(); }

    // Called by the entry point below: the thread never sees a half-built or half-deleted plugin.
    void startScreen()
    {
#if !defined(__wasm__)
        if (!screen_.joinable()) screen_ = std::thread([this] { screenLoop(); });
#endif
    }
    void stopScreen()
    {
        { std::lock_guard<std::mutex> lk(mutex_); stop_.store(true); }
        wake_.notify_all();
        if (screen_.joinable()) screen_.join();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 44100.0, std::memory_order_release);
    }
    void reset() override
    {
        resetPending_.store(true, std::memory_order_release);
        resync_.store(true, std::memory_order_release);            // a load: show every lamp again
    }

    void process(mpc::ProcessContext& ctx) override
    {
        mpc::ScopedDenormalsOff noDenormals;
        const double fs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (fs > 0.0) { engine_.prepare((float)fs); resetPending_.store(false, std::memory_order_relaxed); }
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_.reset();
        if (ctx.numInputs < 1 || ctx.numOutputs < 1) return;
        Settings s;
        for (int i = 0; i < kNumUser; ++i)
            s.v[i] = grid_[i].empty() ? get(i) : grid_[i][(size_t)gridStep(i)];
        Clock clk;
        clk.valid = ctx.transport.ppqValid;
        clk.playing = ctx.transport.playing;
        clk.bpm = ctx.transport.tempoValid ? ctx.transport.bpm : 120.0;
        clk.ppq = ctx.transport.ppqPos;
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : inL;
        const int sc = std::min(std::max((int)(s.v[kKeySource] + 0.5f), 0), 6) - 3;      // 0..3 = SC 1..4
        if (sc != scChannel_) { reader_ = dualbank::ScReader(); scChannel_ = sc; }        // never replay an old ring
        for (int pos = 0; pos < ctx.numFrames; pos += kScratch)
        {
            const int n = std::min(kScratch, ctx.numFrames - pos);
            if (sc >= 0) reader_.read(bus_.bus(), sc, key_, n);
            engine_.process(s, clk, inL + pos, inR + pos, ctx.outputs[0] + pos, ctx.numOutputs > 1 ? ctx.outputs[1] + pos : scratch_, n,
                            sc >= 0 ? key_ : nullptr);
            clk.ppq += clk.bpm / 60.0 * n / ctx.sampleRate;
        }
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        if (index >= kNumUser) { out.clear(); return true; }       // lamps
        const int c = controlOf(index);
        if (c < 0) return false;
        out = textOf(kCtl[c], valueAt(kCtl[c], stepOf(kCtl[c], v)));
        return true;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Pumpz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('P', 'm', 'p', 'z');   // == "uid" in plugin.json
        i.version = 1000;                                 // 0.1.0 = X*10000 + Y*1000 + Z*10
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    void knob(int c, const char* idPre = "", const char* namePre = "")
    {
        const Control& k = kCtl[c];
        addParam(mpc::floatParam((std::string(idPre) + k.id).c_str(), (std::string(namePre) + k.name).c_str(), k.lo, k.hi, k.def, "", 2, k.skew));
    }
    void list(const char* id, const char* name, std::vector<std::string> items, int def) { addParam(mpc::choiceParam(id, name, std::move(items), def)); }
    void channel(const std::string& id, const std::string& name)
    {
        for (int c = cThr; c <= cGateRate; ++c) knob(c, id.c_str(), name.c_str());
        list((id + "detector").c_str(), (name + "Detector").c_str(), { "RMS", "Peak" }, 1);
        list((id + "knee").c_str(), (name + "Knee").c_str(), { "Soft", "Hard" }, 0);
        list((id + "meter").c_str(), (name + "Meter").c_str(), { "Output", "Input" }, 0);
        addParam(mpc::boolParam((id + "bypass").c_str(), (name + "Bypass").c_str(), false));
    }
    int gridStep(int i) const
    {
        const int last = (int)grid_[i].size() - 1;
        return std::min(std::max((int)(getNormalised(i) * (float)last + 0.5f), 0), last);
    }

    // ---- screen thread ----
    static constexpr int kLampCount = kNumParams - kNumUser;

    void screenLoop()
    {
        std::unique_lock<std::mutex> lk(mutex_);
        while (!stop_.load())
        {
            wake_.wait_for(lk, std::chrono::milliseconds(30), [this] { return stop_.load(); });
            if (!stop_.load()) screenTick();
        }
    }

    void show(int p, float norm)       // announced only when it changed (or something else wrote it)
    {
        const int i = p - kNumUser;
        if (getNormalised(p) == norm && shown_[i] == norm) return;
        setNormalised(p, norm);
        shown_[i] = norm;
        notifyHostParameterChanged(p);
    }

    void screenTick()
    {
        const bool again = resync_.exchange(false, std::memory_order_acq_rel);
        if (again) std::fill(std::begin(shown_), std::end(shown_), -1.0f);
        Screen& sc = engine_.screen();
        const uint32_t count = sc.count.load(std::memory_order_acquire);
        if (count == lastCount_ && !again) return;
        lastCount_ = count;
        for (int c = 0; c < 2; ++c)
        {
            show(kGrA + c, (float)lampsLit(kGrMarks, kLeds, sc.gr[c].load(std::memory_order_relaxed)) / (float)kLeds);
            show(kIoA + c, (float)lampsLit(kIoMarks, kLeds, sc.io[c].load(std::memory_order_relaxed)) / (float)kLeds);
            show(kGateA + c, sc.open[c].load(std::memory_order_relaxed) ? 0.0f : 1.0f);
        }
        for (int i = 0; i < kColumns; ++i)                         // the newest on the right
        {
            const uint32_t back = (uint32_t)(kColumns - i);
            const uint32_t at = (count - back) % (uint32_t)Screen::kRing;
            const bool have = count >= back;
            const float level = have ? sc.level[at].load(std::memory_order_relaxed) : 0.0f;
            const float cut = have ? sc.cut[at].load(std::memory_order_relaxed) * 24.0f : 0.0f;
            show(kScopeLevel0 + i, (float)(int)(level * (float)kLevelRows + 0.5f) / (float)kLevelRows);
            show(kScopeCut0 + i, (float)lampsLit(kCutMarks, kCutRows, cut) / (float)kCutRows);
        }
    }

    static constexpr int kScratch = 1024;
    Engine engine_;
    std::vector<float> grid_[kNumUser];
    std::atomic<double> pendingFs_{ 44100.0 };
    std::atomic<bool> resetPending_{ false };
    float scratch_[kScratch] = {}, key_[kScratch] = {};
    dualbank::ScBus bus_;
    dualbank::ScReader reader_;
    int scChannel_ = -9;

    // screen thread only, apart from the atomics
    float shown_[kLampCount];
    uint32_t lastCount_ = 0;
    std::thread screen_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::atomic<bool> stop_{ false }, resync_{ false };
};

// Entry: GC_PLUGIN_ENTRY's (gc_preset_report.h), plus the screen thread: started once the plugin object is completely
// built, stopped on effClose before it is deleted.
namespace {
VstIntPtr pumpzDispatcher(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt)
{
    if (opcode == effClose && e != nullptr && e->object != nullptr)
        static_cast<Pumpz*>(static_cast<mpc::Plugin*>(e->object))->stopScreen();
    return gc::PresetReporting<Pumpz>::dispatcher(e, opcode, index, value, ptr, opt);
}
}  // namespace

extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)
{
    AEffect* e = gc::PresetReporting<Pumpz>::create(host);
    if (e == nullptr) return nullptr;
    e->dispatcher = &pumpzDispatcher;
    if (e->object != nullptr) static_cast<Pumpz*>(static_cast<mpc::Plugin*>(e->object))->startScreen();
    return e;
}
#if defined(__APPLE__)
extern "C" MPC_EXPORT AEffect* main_macho(audioMasterCallback host) { return VSTPluginMain(host); }
#endif
