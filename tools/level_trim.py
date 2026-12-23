#!/usr/bin/env python3
"""Sets every program's OUTPUT in src/pump_params.h so the test loop leaves it as loud as it went in (house level rule).
Run it after a change to the engine or a program, then tools/run_tests.py."""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
SRC = os.path.join(PROJ, "src", "pump_params.h")
# Ducked by the ghost kick, the loop hides how loud the held notes between the kicks get; these sit lower on purpose
# (handbook wet_check: a sustained chord must not come out clearly louder than it went in).
LOWER = {"Ghost Kick 1/4": 2.4, "Ghost Kick Deep": 3.0, "Eighths Chop": 2.6, "Low End Safe": 1.0}
CH = re.compile(r"PMP_CH\(([^)]*)\)")

for turn in range(4):
    subprocess.run([sys.executable, os.path.join(HERE, "run_tests.py"), "gate"], stdout=subprocess.DEVNULL)   # builds the test
    exe = os.path.join(PROJ, "build", "dsp_test" + (".exe" if os.name == "nt" else ""))
    need = {}
    for line in subprocess.check_output([exe, "trim"], text=True).splitlines():
        d, name = line.split(" ", 1)
        need[name] = float(d) - LOWER.get(name, 0.0)
    worst, out = 0.0, []
    with open(SRC, encoding="utf-8") as f:
        text = f.read()
    for line in text.split("\n"):
        m = re.match(r'\s+\{ "([^"]+)"', line)
        if m and m.group(1) in need and "PMP_CH(" in line:
            d = need[m.group(1)]

            def fix(c, d=d):
                v = [x.strip() for x in c.group(1).split(",")]
                v[4] = "%.1ff" % max(-20.0, min(20.0, float(v[4].rstrip("f")) + d * 0.9))
                return "PMP_CH(" + ", ".join(v) + ")"
            line = CH.sub(fix, line)
            worst = max(worst, abs(d))
        out.append(line)
    print("round %d: largest miss %.1f dB" % (turn + 1, worst))
    if worst < 0.5:
        break
    with open(SRC, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out))
