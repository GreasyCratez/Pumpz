# Pumpz

![Pumpz](docs/screenshots/pumpz.png)

A **budget rack compressor of the early 1990s**, for Akai MPC standalones, by GreasyCratez: two channels of compressor,
limiter and gate, modelled part by part on the circuit of a box that sits behind a great many pumping house records. Plus
a **ghost kick** that makes anything pump in time with the MPC, and a BENT page.

Independent work: not made, endorsed or checked by any hardware maker. The code, the artwork and the programs are ours.

## The pages

Four Q-Link columns, read top to bottom. The rack on top shows every knob, switch and lamp, live. The dot display under
it is a scope: **green** stands up for what comes in, **red** hangs down for what is taken away.

| Page | Columns |
|---|---|
| **COMP** | Threshold, Ratio, Attack, Release · Output, Detector, Knee, Bypass · Gate, Gate Rate, Input Trim, Dry/Wet · Stereo Link, Side Chain, Level Lamps, Final Level |
| **CH B** | the same strip for channel B. Dimmed while Stereo Link is on, because then channel A sets both sides |
| **REAR** | side chain (source, low cut, listen, rear level) · ghost kick (rate, level, length, shift) · circuit (VCA, noise, thump) |
| **BENT** | eight circuit bends; BEND down = the stock unit, bit for bit |

## What to know

- **Detector on RMS takes Attack and Release out of the circuit**, as on the unit. The page says so. Use Peak to shape time.
- **Ratio shows what the circuit really does**: with the knob where the panel prints 4:1 it measures 3.6:1. Fully up it
  is a hair past infinity: louder in, very slightly quieter out.
- **Threshold is in dBu.** Full scale on the MPC is +22 dBu, so 0 dBu is about -22 dBFS.
- **Ghost kick:** the MPC gives an effect no side chain input. Set **Side Chain** to **Clock** and a kick you never hear
  drives the detector on every 1/2, 1/4, 1/8, 1/8T or 1/16. Shift moves it off the beat. **Both** adds your own sound.
- **Your real kick as the side chain:** put the companion effect **DualBank SC Send** (it comes with DualBank 2) on the kick's
  track, set **Side Chain** here to the same **SC 1-4**, or load *Kick Track (SC 1)*. Side Chain Cut and Listen work on it
  too. It arrives up to two audio blocks late (about 3 to 6 ms). With no sender running there is no ducking.
- **VCA: Modded** is the popular chip swap: cleaner, quieter, less thump. **Noise Floor** goes from off to dying.
- **Rear Level -10 dBV** runs the inside 11.6 dB hotter, so it clips early.

## Bends

Sag (dying power brick), Flip (the control lead on the wrong VCA port: loud gets louder), Cross (each side ducks the
other), Motor (the control voltage motorboats), Chatter (the gate without its hold), Finger (mains hum on the control
node), C43 Cap (22u stock, .22u as one print of the schematic has it, 220u), BEND.

## Programs

24: Rack Glue, Bedroom Bus RMS, Paris Pump, Ghost Kick 1/4, Ghost Kick Deep, Offbeat Breather, Eighths Chop, Kick Track (SC 1), Snare
Crack, Kick Thock, Room Smash, Parallel Crush, Bass Leveller, Vocal Leash, Low End Safe, Break Tightener, Hot At Minus
Ten, Modded & Polite, Two Mono Units, and five "Bent:" ones. Each is set to about the loudness of the sound going in.

## Install

Copy `GreasyCratez - VST - Pumpz` into a folder named `VST2 Plugins` on a drive of the MPC. It needs **MPC OS 3.10.1 or
later** and Preferences > Enhancements (Beta) > **Enable Enhancements** and **External Plugin Support**.

**MPC Sample** (firmware 1.4.0 or later, Custom Plug-In Support on): runs as a Knob FX. Knobs: Threshold, Ratio, Mix.
With SHIFT: Attack, Release, Output.

## State of this version (0.1.0)

- **0.1.0, the first public release. Tested on an MPC Key 61 (MPC OS 3.11).** Not tested on other MPC models or on an
  MPC Sample. No CPU figure measured on an MPC.
- Measured against the printed specification and published timings; not against a real unit. No recording of one was
  available. Some constants are estimates; `docs/DESIGN.md` names them.
- The link to DualBank SC Send is tested with both real plugins on a computer (Windows and Linux). It uses
  one small shared-memory file, `/dev/shm/dualbank2-scbus-v1` (or `/tmp`), the only file Pumpz touches outside its folder.
- The gate listens to the sound coming in, not to the side chain.

## Build

`python tools/build_all.py` inside Akai's MPC Plugin SDK (`plugins/Pumpz`).

## Changes

- **0.1.0** (2026-12-22): first public release.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez).

## Licence

MIT, Copyright (c) 2026 GreasyCratez. Fonts: SIL Open Font License (texts in `tools/fonts/`).
