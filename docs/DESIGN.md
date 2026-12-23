# Pumpz: design notes

## Sources

| Source | Used for |
|---|---|
| The unit's reference manual and a retailer data sheet | ranges, specification, LED marks |
| A magazine review of 1991 | behaviour, period use |
| An open part-by-part circuit model made from the service manual (AGPL-3.0), checked by its author against a circuit simulator and a recorded kick | **facts only**: part values, published step timings, panel proportions. No code copied |
| A second open emulation (GPL-3.0) | read, not used: its constants are guesses |
| A published modification guide | what the VCA swap changes |
| 1N4148 and VCA / RMS detector chip data | diode law, 6.1 mV per dB |

**Impulse responses:** none exist, and one could not hold a compressor: an IR stores a fixed linear response and the
gain here depends on the signal. **Neural captures:** a public capture site has one of the unit at a single setting (checked
2026-12-22; its licence allows use, not redistribution). Not downloaded, not used. It could serve as a listening reference.

## Circuit values

In `src/pump_engine.h`, namespace `ckt`. RMS timing cap 22 uF at 16.5 uA = 35 ms; peak 0.1 uF; detector amp 20/3, threshold
0.2; knee 1N4148, SOFT adds 1 k across it; ratio pot 1 k with 470 ohm, times 3.2; attack R19 + R121 into C39 (22 us to
47 ms); release into C40 (14 ms to 0.95 s); 22 ms program smoothing (C37); control node 33 ohm, fed by 620 ohm (compressor)
and 560 ohm (gate).

**Estimates, not from a source:** the timing cap charges at most 60 times faster than it leaks; VCA distortion terms
(set so the total meets the printed < 0.05 %); the hiss scale; thump; the bends' ranges; the ghost kick's shape.

## Measured (tests/dsp_test.cpp, 129 checks)

| | Pumpz | reference |
|---|---|---|
| peak attack, fastest / slowest, to 63 % and 95 % | slowest 72 / 171 ms | slowest 72 / 170 ms |
| THD at +4 dBu | 0.030 % stock, 0.001 % modded | < 0.05 % |
| 1:1 gain | within 0.05 dB | |
| onset (1 dB of reduction), hard knee | on the dial | |

Decisions of ours: 2x oversampling with no latency; the unit's +0.83 dB is trimmed to unity; OUTPUT reads true gain; a
ceiling at full scale removes the half-band filters' ringing (a hotter input keeps its height). Every knob moves on a
grid, and that grid value is both what is shown and what is heard.

## Side chain from another track

`src/scbus.h` is the same file as in DualBank 2, QuadBank, Scrubz and Yakz (keep them identical). SC 1..4 replace the input
at the detector, the same mono key for both channels; the gate still hears the input. `tests/sidechain_test.cpp` loads the
built DualBank SC Send and the built Pumpz in one process: 22 dB of ducking at 32, 128 and 512 frames, whichever runs first.

## Screen

`tools/make_skin.py`; the rack helpers in `tools/rack_art.py` come from Formantz (ours). LED red / green / yellow at a softer
step on the display than on the lamps. 41 MB unpacked on the MPC. A screen thread announces 46 display parameters once per
70 ms of sound (measured 456 a second while playing, 0 in silence; Clampz's 712 ran on a Key 61).
BENT: mulberry mask, floor pump, `REV GC-102`. The three C43 keys are 40 px high, the shared board's size.
