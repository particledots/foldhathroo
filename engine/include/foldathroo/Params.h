// foldathroo engine: every setting the engine reads, and the curves that turn knob positions into sound settings.
// Plain C++17, no plugin code.
//
// The list matches the plugin's full control list, fixed in the first build (0.1.0) so that saved projects never change.

#pragma once

#include <algorithm>
#include <cmath>

namespace fd
{
    // The input. Track: the track (or Logic's side chain, while the track has been silent for 2 s and the side chain plays:
    // how Logic feeds a MIDI-controlled effect; not while the side chain is the outside sound). Note sine / Note triangle:
    // the built-in oscillator at the last MIDI note's pitch (it plays on between notes, like an oscillator patched in).
    enum InSource { InTrack = 0, InSide, InNoteSine, InNoteTri, kNumInSources };
    enum DrivePlace { DriveInput = 0, DriveOutput = 1 };
    enum Shape { ShTriangle = 0, ShRound, ShBody, ShSoft };
    // What moves the Fold fader (the module's Wavefold CV jack) and the Bias knob.
    enum FoldMod { FoldModOff = 0, FoldModLfo, FoldModFollower, FoldModSide, kNumFoldMods };
    enum BiasMod { BiasModOff = 0, BiasModLfo, BiasModFollower, BiasModStrike, kNumBiasMods };
    // The module's bias switch. Offset (up): the knob is a DC offset; an outside sound still joins, at full level.
    // Outside (down): the knob scales (and can invert) the outside sound; there is no offset.
    enum BiasSets { BiasOffset = 0, BiasOutside = 1 };
    // The outside sound (the module's bias jack). Note sub: a sine one octave under the last MIDI note.
    enum Outside { OutsideOff = 0, OutsideSide, OutsideSub, kNumOutsides };
    enum StrikeBy { StrikeNotes = 0, StrikeTrackHits, StrikeSideHits, StrikeNotesOrHits, StrikeLfo, kNumStrikeBy };
    enum Listen { ListenTrack = 0, ListenSide = 1 };
    enum LfoShape { LfoSine = 0, LfoTriangle, LfoSawUp, LfoSawDown, LfoSquare, LfoRandomSteps, LfoRandomSmooth, kNumLfoShapes };

    // The level that just reaches the first fold with the fader's gain at 0 dB: -9 dBFS peak. The folder's full output is
    // the same level. Our choice (the module's voltages are not published).
    inline constexpr double kRef = 0.35481339;

    // ------------------------------------------------------------------------------------------------ curves

    // Gain: -24 .. +24 dB, 0 dB at the centre.
    inline float gainDb (float v) { return 48.0f * (std::clamp (v, 0.0f, 1.0f) - 0.5f); }

    // The Fold fader (0 .. 1), an exponential level control in front of the folder: -40 dB .. +20 dB in a straight line of
    // dB, its last 6% fading to silence at the bottom. At the top a -9 dBFS sound is ten times over the first fold.
    inline constexpr double kFoldMinDb = -40.0, kFoldRangeDb = 60.0, kFoldFade = 0.06;
    inline double foldGain (double v)
    {
        v = std::clamp (v, 0.0, 1.0);
        const double g = std::exp (0.11512925464970229 * (kFoldMinDb + kFoldRangeDb * v));
        return v < kFoldFade ? g * v / kFoldFade : g;
    }

    // Drive: a tanh pushed by 12 dB, held at 1.3 x the first fold (so it also folds a little further). On the output it is
    // pushed by 8 dB into the folder's full level.
    inline constexpr double kDriveIn = 4.0, kDriveCeil = 1.3, kDriveOut = 2.5;

    // Strike decay: 20 ms .. 3 s, the time the envelope takes to fall to a tenth (245 ms at the centre, the module's
    // factory position). Its attack is always 1 ms.
    inline float strikeDecayMs (float v) { return 20.0f * std::pow (150.0f, std::clamp (v, 0.0f, 1.0f)); }
    // A note's velocity (0 .. 1) opens the folder by 30% .. 100% of what a full strike does.
    inline float velocityStrike (float vel) { return 0.3f + 0.7f * std::clamp (vel, 0.0f, 1.0f); }

    // Burst: 1 .. 8 strikes per trigger, Spacing apart (in Logic's note values).
    inline constexpr int kMaxBurst = 8;
    inline constexpr int kNumSpacings = 10;
    inline constexpr double kSpacingBeats[kNumSpacings] = { 1.0, 0.75, 2.0 / 3.0, 0.5, 0.375, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 0.0625 };
    inline constexpr const char* kSpacingNames[kNumSpacings] = { "1/4", "1/8 dot", "1/4 trip", "1/8", "1/16 dot", "1/8 trip",
                                                                 "1/16", "1/16 trip", "1/32", "1/64" };
    inline int spacingIndex (float v) { return std::clamp ((int) (std::clamp (v, 0.0f, 1.0f) * (float) kNumSpacings), 0, kNumSpacings - 1); }

    // A level (0..1): silent at 0, 0 dB at 0.75, +12 dB at full (from Resona 0-47).
    inline constexpr float kLevelUnity = 0.75f;
    inline float levelGain (float v)
    {
        v = std::clamp (v, 0.0f, 1.0f);
        if (v <= kLevelUnity) { const float r = v / kLevelUnity; return r * r * r; }
        return std::pow (10.0f, 12.0f * (v - kLevelUnity) / (1.0f - kLevelUnity) / 20.0f);
    }
    inline float levelDb (float v) { const float g = levelGain (v); return g <= 1.0e-6f ? -120.0f : 20.0f * std::log10 (g); }

    // LFO rate 0.01 .. 20 Hz, -1 .. +1, band-limited; or with Sync one of 16 lengths of a cycle (from Resona 0-47).
    inline float lfoHz (float v) { return 0.01f * std::pow (2000.0f, std::clamp (v, 0.0f, 1.0f)); }
    inline constexpr int kNumDivisions = 16;
    inline constexpr double kDivisionBeats[kNumDivisions] = { 32.0, 16.0, 8.0, 4.0, 2.0, 1.5, 4.0 / 3.0, 1.0, 0.75, 2.0 / 3.0,
                                                              0.5, 0.375, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    inline constexpr const char* kDivisionNames[kNumDivisions] = { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4 dot",
                                                                   "1/2 trip", "1/4", "1/8 dot", "1/4 trip", "1/8", "1/16 dot",
                                                                   "1/8 trip", "1/16", "1/16 trip", "1/32" };
    inline int divisionIndex (float v) { return std::clamp ((int) (std::clamp (v, 0.0f, 1.0f) * (float) kNumDivisions), 0, kNumDivisions - 1); }

    // The Follower (0 .. 1): Sense -24 .. +24 dB (at 0 dB a -9 dBFS sound just reaches 1), Attack 0.5 .. 500 ms, Release
    // 5 ms .. 2 s.
    inline float senseDb (float v) { return 48.0f * (std::clamp (v, 0.0f, 1.0f) - 0.5f); }
    inline float followAttackMs (float v) { return 0.5f * std::pow (1000.0f, std::clamp (v, 0.0f, 1.0f)); }
    inline float followReleaseMs (float v) { return 5.0f * std::pow (400.0f, std::clamp (v, 0.0f, 1.0f)); }

    // Fold mod / Bias mod amounts -1 .. +1: at full, a full-size source moves the control's whole travel (Bias: half of it
    // each way). The side chain as Fold mod works at audio rate; at -9 dBFS it is half of full size.

    // ------------------------------------------------------------------------------------------------ settings

    struct Params
    {
        int inSource = InTrack;
        float gain = 0.5f;                    // 0 dB
        bool drive = false;
        int drivePlace = DriveInput;
        float fold = 0.84f;
        int shape = ShBody;
        int foldMod = FoldModOff;
        float foldModAmount = 0.3f;
        int biasSets = BiasOffset;
        float bias = 0.0f;                    // -1 .. +1: an offset of one whole fold at the ends
        int outside = OutsideOff;
        int biasMod = BiasModOff;
        float biasModAmount = 0.3f;
        int strikeBy = StrikeNotes;
        int burst = 0;                        // strikes per trigger - 1
        float spacing = 0.65f;                // 1/16
        float strikeDecay = 0.5f;             // 245 ms
        float strikeOpens = 1.0f;
        float threshold = -24.0f;             // dB
        bool velocity = true;
        bool strike = false;                  // the Strike button (a rising edge strikes)
        float lfoRate = 0.46f;                // 0.33 Hz (with Sync: 1/4)
        int lfoShape = LfoSine;
        bool lfoSync = false;
        int followListen = ListenTrack;
        float followSense = 0.5f;             // 0 dB
        float followAttack = 0.3333f;         // 5 ms
        float followRelease = 0.5304f;        // 120 ms
        float level = kLevelUnity;            // 0 dB
        float mix = 1.0f;
        bool limit = true;
        int quality = 1;                      // 0 = 2x, 1 = 4x, 2 = 8x oversampling (halved at 88.2 kHz and up)
    };
} // namespace fd
