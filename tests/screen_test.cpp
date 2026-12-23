// screen_test.cpp - Pumpz: the lamps, end to end. Plays a loop through the real plugin object at real speed for two seconds
// with a fake host that counts announcements, then silence. SPDX-License-Identifier: MIT
#include "../src/Pumpz.cpp"

static std::atomic<int> told{ 0 };
static VstIntPtr hostCall(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float)
{ if (op == audioMasterAutomate) told.fetch_add(1); return op == audioMasterVersion ? 2400 : 0; }

int main()
{
    int bad = 0;
    auto check = [&](bool ok, const char* what, double got) { if (!ok) ++bad; std::printf("%s  %-58s %8.2f\n", ok ? "ok  " : "FAIL", what, got); };
    AEffect* e = VSTPluginMain(hostCall);
    auto call = [&](VstInt32 op, VstInt32 i = 0, VstIntPtr v = 0, void* p = nullptr, float o = 0) { return e->dispatcher(e, op, i, v, p, o); };
    call(effOpen); call(effSetSampleRate, 0, 0, nullptr, 48000.0f); call(effSetBlockSize, 0, 128); call(effMainsChanged, 0, 1);
    for (int k = 0; k < kNumProgs; ++k) if (std::string(kProgs[k].name) == "Room Smash") call(effSetProgram, 0, k);                                                     // Room Smash
    std::vector<float> l(128), r(128); float* io[2] = { l.data(), r.data() };
    int n = 0; float grMax = 0, ioMax = 0, scope = 0, cut = 0;
    auto run = [&](double sec, float amp)
    {
        const auto t0 = std::chrono::steady_clock::now(); const int from = n;
        while (n - from < (int)(sec * 48000))
        {
            for (int i = 0; i < 128; ++i, ++n) l[(size_t)i] = r[(size_t)i] = amp * std::exp(-(float)(n % 24000) / 6000.0f) * std::sin((float)n * 0.02f);
            e->processReplacing(e, io, io, 128);
            grMax = std::max(grMax, e->getParameter(e, kGrA)); ioMax = std::max(ioMax, e->getParameter(e, kIoB));
            scope = std::max(scope, e->getParameter(e, kScopeLevel0 + 19)); cut = std::max(cut, e->getParameter(e, kScopeCut0 + 5));
            std::this_thread::sleep_until(t0 + std::chrono::duration<double>((n - from) / 48000.0));
        }
    };
    run(1.0, 0.8f);
    told = 0; run(2.0, 0.8f); const int loud = told;
    check(grMax > 0.5f, "gain-reduction lamps reach", grMax * 12); check(ioMax > 0.4f, "level lamps reach", ioMax * 12);
    check(scope > 0.7f, "scope: newest column, level rows", scope * kLevelRows); check(cut > 0.3f, "scope: an older column, cut rows", cut * kCutRows);
    check(loud > 40 && loud < 2 * 712, "announcements a second, playing", loud / 2.0);
    run(2.0, 0.0f); told = 0; run(1.0, 0.0f);
    check(told <= 14, "announcements a second, silence", told);
    std::string t; char text[64] = {}; call(effGetParamDisplay, kA + oRatio, 0, text); check(text[0] != 0, text, 0);
    call(effMainsChanged, 0, 0); call(effClose);
    std::printf("screen: %d failed\n", bad);
    return bad ? 1 : 0;
}
