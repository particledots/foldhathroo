// foldathroo engine: the factory presets (Logic's preset menu and the panel's). Plain C++17, no plugin code.
//
// A preset starts from the first-load settings and changes what it needs. It never changes Quality (nor Zoom): Quality is
// kept from the settings in use (presetParams' 'keep').
//
// Level matching (the method of Resona 0-47): each preset's Level is set so that it comes out as loud as the test material
// goes in, within 1 dB, averaged over pink noise, a drum loop and a bass line (K-weighted loudness). Presets that make
// their own sound from notes (byNotes) are played with the bass line's notes and matched to the bass line's loudness. The
// engine test measures this on every build ("--match" prints the Level that would match).
//
// Four are the patch examples of the athrú manual. Where the manual patches in an oscillator and a sequencer, the note
// oscillator and the MIDI notes do it; where it patches in an envelope or triggers, the Strike envelope and Burst do.

#pragma once
#include "Params.h"

namespace fd
{
namespace presets
{
    struct Info
    {
        const char* name;          // Logic's preset menu, and the panel's list
        const char* line1;         // the panel's three lines about it
        const char* line2;
        const char* line3;
        bool byNotes;              // makes its own sound when notes play (matched with notes)
    };

    inline constexpr int kNumPresets = 13;
    inline constexpr Info kInfo[kNumPresets] = {
        { "Init",               "The first-load settings.",     "Put it on a playing track:",   "clear folding, about as loud.", false },
        { "West Coast Voice",   "Manual patch. Play notes: a",  "triangle, opened by a long",   "strike on every note.",         true },
        { "West Coast Bongo",   "Manual patch. Play notes: a",  "sine, opened by a short",      "strike. Velocity folds more.",  true },
        { "Summed Wavefolder",  "Manual patch. Pick a second",  "sound in Side Chain: both",    "fold together, with Drive.",    false },
        { "Burst Generator",    "Manual patch. Every note",     "strikes five times, in time",  "with the song.",                true },
        { "Two Bar Swell",      "The LFO raises and lowers",    "the fold every two bars.",     "",                              false },
        { "Octave Glass",       "Full Bias: one whole fold of", "offset turns plain waves",     "up an octave.",                 false },
        { "Touch Fold",         "The Follower opens the fold:", "play harder, fold more.",      "",                              false },
        { "Quiet Parts Fold",   "The Follower closes the fold:", "hits stay plain, the quiet",  "parts between them fold.",      false },
        { "Sixteenth Strikes",  "The LFO strikes on every",     "sixteenth and opens the",      "folder: a rhythmic gate.",      false },
        { "Output Grit",        "Triangle fold with Drive over", "the folded sound, mixed",     "with the dry track.",           false },
        { "Soft Haze",          "The Soft shape pushed hard,",  "half mixed with the dry",      "track.",                        false },
        { "Shifting Symmetry",  "Random steps move the Bias",   "on every eighth note.",        "",                              false },
    };

    // Each preset's Level (dB), from level matching (Init keeps the first-load 0 dB).
    inline constexpr float kLevelDb[kNumPresets] = { 0.0f, 4.4f, 9.3f, -2.3f, 4.3f, -0.3f, 5.6f, -1.0f, -1.3f, 3.3f, 0.9f, 3.0f, -0.3f };

    // The Level knob for a level in dB (the inverse of levelGain).
    inline float levelKnobFor (float dB)
    {
        if (dB <= 0.0f) return kLevelUnity * std::pow (10.0f, dB / 60.0f);
        return kLevelUnity + (1.0f - kLevelUnity) * std::min (dB, 12.0f) / 12.0f;
    }
    // The knob position that picks a synced length, in the middle of its step.
    inline float divisionKnob (int index) { return ((float) index + 0.5f) / (float) kNumDivisions; }
    inline float spacingKnob (int index) { return ((float) index + 0.5f) / (float) kNumSpacings; }
    inline float decayKnob (float ms) { return std::clamp (std::log (ms / 20.0f) / std::log (150.0f), 0.0f, 1.0f); }
    inline float attackKnob (float ms) { return std::clamp (std::log (ms / 0.5f) / std::log (1000.0f), 0.0f, 1.0f); }
    inline float releaseKnob (float ms) { return std::clamp (std::log (ms / 5.0f) / std::log (400.0f), 0.0f, 1.0f); }

    // The settings without the matched Level (used by the level matching).
    inline Params presetBase (int index, const Params& keep)
    {
        Params p;                                         // the first-load settings
        p.quality = keep.quality;
        switch (std::clamp (index, 0, kNumPresets - 1))
        {
            case 1:   // West Coast Voice: fader down; every note opens the folder with a long strike
                p.inSource = InNoteTri; p.fold = 0.0f; p.shape = ShRound; p.bias = 0.15f;
                p.strikeDecay = decayKnob (900.0f); p.strikeOpens = 0.92f;
                break;
            case 2:   // West Coast Bongo: fader down; a short strike
                p.inSource = InNoteSine; p.fold = 0.0f; p.shape = ShRound;
                p.strikeDecay = decayKnob (260.0f); p.strikeOpens = 0.86f;
                break;
            case 3:   // Summed Wavefolder: the bias switch down, its knob fully up, Drive on
                p.fold = 0.72f; p.shape = ShRound; p.drive = true;
                p.outside = OutsideSide; p.biasSets = BiasOutside; p.bias = 1.0f;
                break;
            case 4:   // Burst Generator
                p.inSource = InNoteTri; p.fold = 0.0f; p.shape = ShBody;
                p.burst = 4; p.spacing = spacingKnob (7); p.strikeDecay = decayKnob (180.0f); p.strikeOpens = 0.9f;
                break;
            case 5:   // Two Bar Swell
                p.fold = 0.72f; p.foldMod = FoldModLfo; p.foldModAmount = 0.24f;
                p.lfoShape = LfoTriangle; p.lfoSync = true; p.lfoRate = divisionKnob (2);
                break;
            case 6:   // Octave Glass
                p.shape = ShRound; p.fold = 0.68f; p.bias = 1.0f;
                break;
            case 7:   // Touch Fold
                p.fold = 0.55f; p.foldMod = FoldModFollower; p.foldModAmount = 0.45f;
                p.followAttack = attackKnob (3.0f); p.followRelease = releaseKnob (180.0f);
                break;
            case 8:   // Quiet Parts Fold
                p.fold = 1.0f; p.foldMod = FoldModFollower; p.foldModAmount = -0.42f; p.shape = ShSoft;
                p.followAttack = attackKnob (1.0f); p.followRelease = releaseKnob (90.0f);
                break;
            case 9:   // Sixteenth Strikes
                p.fold = 0.25f; p.strikeBy = StrikeLfo; p.lfoSync = true; p.lfoRate = divisionKnob (13); p.lfoShape = LfoSquare;
                p.strikeDecay = decayKnob (150.0f); p.strikeOpens = 0.62f;
                break;
            case 10:  // Output Grit
                p.shape = ShTriangle; p.fold = 0.8f; p.drive = true; p.drivePlace = DriveOutput; p.mix = 0.6f;
                break;
            case 11:  // Soft Haze
                p.shape = ShSoft; p.fold = 1.0f; p.bias = 0.25f; p.mix = 0.5f;
                break;
            case 12:  // Shifting Symmetry
                p.shape = ShRound; p.fold = 0.76f; p.biasMod = BiasModLfo; p.biasModAmount = 0.8f;
                p.lfoShape = LfoRandomSteps; p.lfoSync = true; p.lfoRate = divisionKnob (10);
                break;
            default: break;
        }
        return p;
    }

    inline Params presetParams (int index, const Params& keep)
    {
        index = std::clamp (index, 0, kNumPresets - 1);
        Params p = presetBase (index, keep);
        if (index > 0) p.level = levelKnobFor (kLevelDb[index]);
        return p;
    }
} // namespace presets
} // namespace fd
