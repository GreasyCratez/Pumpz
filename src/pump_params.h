// pump_params.h - Pumpz: the parameter list and the programs, shared by the plugin and the tests.
//
// SPDX-License-Identifier: MIT
//
// The order is permanent once the plugin is released: append, never insert.
//   0        Level        our own output trim (the MPC nudges parameter 0 on every load: harmless)
//   1..11    channel A    the front panel, left to right
//   12..22   channel B    the same
//   23       Stereo Link  in: channel A's controls set both channels
//   24..25   Input, Mix   ours
//   26..36   REAR         the side chain jack, the ghost kick, the level switch, the circuit
//   37..44   BENT         eight circuit bends
//   45..     read-only display values (LED rows and the scope); nothing in the sound reads them
#ifndef PUMP_PARAMS_H
#define PUMP_PARAMS_H

namespace pmp {

enum : int
{
    kLevel = 0,
    kA = 1,                 // first parameter of channel A
    kB = 12,                // first parameter of channel B
    kLink = 23, kInput, kMix,
    kKeySource, kKeyCut, kKeyListen, kClockRate, kKickLevel, kKickLength, kKickShift, kOpLevel, kVca, kHiss, kThump,
    kSag, kFlip, kCross, kMotor, kChatter, kFinger, kCap, kBend,
    kNumUser,               // 45
    kGrA = kNumUser, kGrB, kIoA, kIoB, kGateA, kGateB,
    kScopeLevel0,           // 20 columns: how loud it came in
    kScopeCut0 = kScopeLevel0 + 20,   // 20 columns: how much was taken away
    kNumParams = kScopeCut0 + 20
};
// offsets inside a channel
enum : int { oThreshold = 0, oRatio, oAttack, oRelease, oOutput, oGate, oGateRate, oDetector, oKnee, oMeter, oBypass, kPerChannel };

constexpr int kColumns = 20;          // the scope's columns
constexpr int kLeds = 12;             // LEDs in each row
constexpr float kGateOff = -49.9f;    // Gate at its lowest: the gate never closes

struct Prog { const char* name; float v[kNumUser]; };

// Ratio is the knob's rotation, 0..1 (0.333 = the panel's 2:1, 0.5 = 4:1, 0.667 = 6:1, 1 = infinity).
// D 0 RMS, 1 PEAK.  K 0 SOFT, 1 HARD.
#define PMP_CH(thr, ratio, att, rel, out, gate, rate, D, K) thr, ratio, att, rel, out, gate, rate, D, K, 0, 0
#define PMP_OFF_BENDS 0, 0, 0, 0, 0, 0, 0, 0

constexpr Prog kProgs[] = {
    //                    Level   channel A: thr ratio  att  rel  out gate rate D K                 channel B (used when Link is off)
    { "Rack Glue",        { 0, PMP_CH(4, 0.50f, 10, 180, 4.1f, -50, 300, 1, 0), PMP_CH(4, 0.50f, 10, 180, 4.1f, -50, 300, 1, 0),
    //                      Link In Mix  Key Cut Lst Rate Kick Len Shift  Op Vca Hiss Thump
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Bedroom Bus RMS",  { 0, PMP_CH(2, 0.50f, 50, 500, 4.6f, -50, 300, 0, 0), PMP_CH(2, 0.50f, 50, 500, 4.6f, -50, 300, 0, 0),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Paris Pump",       { 0, PMP_CH(-2, 0.85f, 0.1f, 260, 10.6f, -50, 300, 1, 1), PMP_CH(-2, 0.85f, 0.1f, 260, 10.6f, -50, 300, 1, 1),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 20,  PMP_OFF_BENDS } },
    { "Ghost Kick 1/4",   { 0, PMP_CH(-10, 0.75f, 1, 300, 3.5f, -50, 300, 1, 1), PMP_CH(-10, 0.75f, 1, 300, 3.5f, -50, 300, 1, 1),
                            1, 0, 100,   1, 20, 0, 1, 10, 160, 0,         0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Ghost Kick Deep",  { 0, PMP_CH(-20, 0.80f, 1, 420, 8.4f, -50, 300, 1, 0), PMP_CH(-20, 0.80f, 1, 420, 8.4f, -50, 300, 1, 0),
                            1, 0, 100,   1, 20, 0, 1, 10, 220, 0,         0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Offbeat Breather", { 0, PMP_CH(-12, 0.70f, 8, 240, 1.6f, -50, 300, 1, 0), PMP_CH(-12, 0.70f, 8, 240, 1.6f, -50, 300, 1, 0),
                            1, 0, 100,   1, 20, 0, 1, 8, 140, 50,         0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Eighths Chop",     { 0, PMP_CH(-14, 0.90f, 0.1f, 90, 3.6f, -50, 300, 1, 1), PMP_CH(-14, 0.90f, 0.1f, 90, 3.6f, -50, 300, 1, 1),
                            1, 0, 100,   1, 20, 0, 2, 10, 70, 0,          0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Kick Track (SC 1)", { 0, PMP_CH(-10, 0.75f, 1, 240, 0.0f, -50, 300, 1, 1), PMP_CH(-10, 0.75f, 1, 240, 0.0f, -50, 300, 1, 1),
                            1, 0, 100,   3, 20, 0, 1, 10, 160, 0,         0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Snare Crack",      { 0, PMP_CH(-2, 0.60f, 28, 120, 4.1f, -50, 300, 1, 1), PMP_CH(-2, 0.60f, 28, 120, 4.1f, -50, 300, 1, 1),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Kick Thock",       { 0, PMP_CH(6, 0.55f, 45, 200, 1.2f, -50, 300, 1, 1), PMP_CH(6, 0.55f, 45, 200, 1.2f, -50, 300, 1, 1),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 30,  PMP_OFF_BENDS } },
    { "Room Smash",       { 0, PMP_CH(-10, 1.00f, 0.1f, 180, 18.4f, -50, 300, 1, 1), PMP_CH(-10, 1.00f, 0.1f, 180, 18.4f, -50, 300, 1, 1),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 20,  PMP_OFF_BENDS } },
    { "Parallel Crush",   { 0, PMP_CH(-12, 1.00f, 0.1f, 260, 18.5f, -50, 300, 1, 1), PMP_CH(-12, 1.00f, 0.1f, 260, 18.5f, -50, 300, 1, 1),
                            1, 0, 45,    0, 90, 0, 1, 10, 160, 0,         0, 0, 1, 20,  PMP_OFF_BENDS } },
    { "Bass Leveller",    { 0, PMP_CH(7, 0.60f, 12, 600, 3.5f, -50, 300, 0, 0), PMP_CH(7, 0.60f, 12, 600, 3.5f, -50, 300, 0, 0),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Vocal Leash",      { 0, PMP_CH(6, 0.50f, 6, 350, 2.3f, -42, 500, 0, 0), PMP_CH(6, 0.50f, 6, 350, 2.3f, -42, 500, 0, 0),
                            1, 0, 100,   0, 110, 0, 1, 10, 160, 0,        0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Low End Safe",     { 0, PMP_CH(-2, 0.55f, 15, 160, 3.4f, -50, 300, 1, 0), PMP_CH(-2, 0.55f, 15, 160, 3.4f, -50, 300, 1, 0),
                            1, 0, 100,   0, 160, 0, 1, 10, 160, 0,        0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Break Tightener",  { 0, PMP_CH(2, 0.55f, 20, 120, 2.7f, -16, 60, 1, 1), PMP_CH(2, 0.55f, 20, 120, 2.7f, -16, 60, 1, 1),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Hot At Minus Ten", { 0, PMP_CH(8, 0.60f, 3, 200, 7.1f, -50, 300, 1, 1), PMP_CH(8, 0.60f, 3, 200, 7.1f, -50, 300, 1, 1),
                            1, 3, 100,   0, 20, 0, 1, 10, 160, 0,         1, 0, 2, 30,  PMP_OFF_BENDS } },
    { "Modded & Polite",  { 0, PMP_CH(4, 0.40f, 20, 250, 2.7f, -50, 300, 1, 0), PMP_CH(4, 0.40f, 20, 250, 2.7f, -50, 300, 1, 0),
                            1, 0, 100,   0, 60, 0, 1, 10, 160, 0,         0, 1, 0, 0,   PMP_OFF_BENDS } },
    { "Two Mono Units",   { 0, PMP_CH(-4, 0.70f, 1, 150, 9.9f, -50, 300, 1, 1), PMP_CH(-4, 0.50f, 40, 700, 7.9f, -50, 300, 0, 0),
                            0, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 10,  PMP_OFF_BENDS } },
    { "Bent: Misprint",   { 0, PMP_CH(-4, 0.75f, 10, 200, 7.7f, -50, 300, 0, 1), PMP_CH(-4, 0.75f, 10, 200, 7.7f, -50, 300, 0, 1),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 10,  0, 0, 0, 0, 0, 0, 1, 1 } },
    { "Bent: Upside Out", { 0, PMP_CH(-4, 0.60f, 5, 220, -4.2f, -50, 300, 1, 0), PMP_CH(-4, 0.60f, 5, 220, -4.2f, -50, 300, 1, 0),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 10,  20, 85, 0, 0, 0, 0, 0, 1 } },
    { "Bent: Crossed",    { 0, PMP_CH(-6, 0.85f, 0.1f, 200, 14.9f, -50, 300, 1, 1), PMP_CH(-6, 0.85f, 0.1f, 200, 14.9f, -50, 300, 1, 1),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 30,  0, 0, 100, 25, 0, 0, 0, 1 } },
    { "Bent: Dead Adapter", { 0, PMP_CH(-2, 0.65f, 1, 160, 10.0f, -50, 300, 1, 1), PMP_CH(-2, 0.65f, 1, 160, 10.0f, -50, 300, 1, 1),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 2, 20,  80, 0, 0, 35, 0, 30, 0, 1 } },
    { "Bent: Gate Teeth", { 0, PMP_CH(-2, 0.50f, 5, 160, 5.8f, -24, 30, 1, 1), PMP_CH(-2, 0.50f, 5, 160, 5.8f, -24, 30, 1, 1),
                            1, 0, 100,   0, 20, 0, 1, 10, 160, 0,         0, 0, 1, 10,  0, 0, 0, 0, 80, 0, 0, 1 } },
};
#undef PMP_CH
#undef PMP_OFF_BENDS
constexpr int kNumProgs = (int)(sizeof kProgs / sizeof kProgs[0]);

}  // namespace pmp
#endif
