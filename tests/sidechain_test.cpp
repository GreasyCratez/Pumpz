// sidechain_test.cpp - the built DualBank SC Send feeds the built Pumpz, as two separate libraries in one process.
//   sidechain_test <dualbank-sc-send library> <pumpz library>          SPDX-License-Identifier: MIT
#include "mpc_vst2_abi.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static void* load(const char* p) { HMODULE m = LoadLibraryA(p); return m ? (void*)GetProcAddress(m, "VSTPluginMain") : nullptr; }
#else
#include <dlfcn.h>
static void* load(const char* p) { void* m = dlopen(p, RTLD_NOW | RTLD_LOCAL); return m ? dlsym(m, "VSTPluginMain") : nullptr; }
#endif
static VstIntPtr hostCall(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) { return op == audioMasterVersion ? 2400 : 0; }

int main(int argc, char** argv)
{
    if (argc < 3) return 2;
    using Main = AEffect* (*)(audioMasterCallback);
    Main a = (Main)load(argv[1]), b = (Main)load(argv[2]);
    if (!a || !b) { std::printf("FAIL  cannot load the libraries\n"); return 1; }
    int bad = 0;
    for (int block : { 32, 128, 512 })
        for (int order = 0; order < 2; ++order)                                   // the MPC may run the tracks either way round
        {
            AEffect* tx = a(hostCall); AEffect* rx = b(hostCall);
            for (AEffect* e : { tx, rx }) { e->dispatcher(e, effOpen, 0, 0, nullptr, 0); e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, 48000.0f);
                e->dispatcher(e, effSetBlockSize, 0, block, nullptr, 0); e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0); }
            int prog = -1; char name[64] = {};
            for (int i = 0; i < rx->numPrograms; ++i) { rx->dispatcher(rx, effGetProgramNameIndexed, i, 0, name, 0); if (std::string(name) == "Kick Track (SC 1)") prog = i; }
            rx->dispatcher(rx, effSetProgram, 0, prog, nullptr, 0);
            std::vector<float> k((size_t)block), p((size_t)block);
            float* kio[2] = { k.data(), k.data() }; float* pio[2] = { p.data(), p.data() };
            double quiet = 0, duck = 0; int nq = 0, nd = 0; const int hit = 96000;
            for (int n = 0; n < 144000; n += block)                               // a steady tone; one kick at 2.0 s
            {
                for (int i = 0; i < block; ++i)
                {
                    const int t = n + i - hit;
                    k[(size_t)i] = t >= 0 ? 0.8f * std::exp(-(float)t / 6000.0f) * std::sin(0.0072f * (float)t + 1.0f) : 0.0f;
                    p[(size_t)i] = 0.1f * std::sin(0.05f * (float)(n + i));
                }
                if (order == 0) tx->processReplacing(tx, kio, kio, block);
                rx->processReplacing(rx, pio, pio, block);
                if (order == 1) tx->processReplacing(tx, kio, kio, block);
                for (int i = 0; i < block; ++i)
                {
                    const double q = (double)p[(size_t)i] * p[(size_t)i]; const int t = n + i - hit;
                    if (t < 0 && t > -24000) { quiet += q; ++nq; }
                    if (t > 1500 && t < 5000) { duck += q; ++nd; }
                }
            }
            const double before = 10 * std::log10(quiet / nq / 0.005), during = 10 * std::log10(duck / nd / 0.005);
            const bool ok = prog >= 0 && std::fabs(before) < 0.5 && during < -8.0;
            if (!ok) ++bad;
            std::printf("%s  block %3d, %s first: %+.1f dB before the kick, %+.1f dB during it\n", ok ? "ok  " : "FAIL", block, order ? "Pumpz" : "sender", before, during);
            for (AEffect* e : { tx, rx }) { e->dispatcher(e, effMainsChanged, 0, 0, nullptr, 0); e->dispatcher(e, effClose, 0, 0, nullptr, 0); }
        }
    std::printf("side chain: %d failed\n", bad);
    return bad ? 1 : 0;
}
