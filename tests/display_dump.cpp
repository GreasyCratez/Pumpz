// display_dump.cpp - prints the text of every position of every knob as JSON (build/display.json), so tools/make_skin.py
// can draw the value read-outs in the display's own dot-matrix font. SPDX-License-Identifier: MIT
#include "../src/pump_controls.h"

int main()
{
    std::printf("{");
    bool first = true;
    for (int p = 0; p < pmp::kNumUser; ++p)
    {
        const int c = pmp::controlOf(p);
        if (c < 0) continue;
        std::printf("%s\n\"%d\": [", first ? "" : ",", p);
        for (int k = 0; k < pmp::kCtl[c].steps; ++k)
            std::printf("%s\"%s\"", k ? "," : "", pmp::textOf(pmp::kCtl[c], pmp::valueAt(pmp::kCtl[c], k)).c_str());
        std::printf("]");
        first = false;
    }
    std::printf("\n}\n");
    return 0;
}
