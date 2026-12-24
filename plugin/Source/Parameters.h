// Every control of foldathroo, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never change.
// Saved projects and automation refer to them. If something must be added one day, add it at the END with ParameterID
// version 2.
//
// Not controls: Zoom (saved with the project), the Preset menu (Logic's own preset list).

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace FdParams
{
    // input
    inline constexpr const char* inSource        = "inSource";
    inline constexpr const char* gain            = "gain";
    // drive
    inline constexpr const char* drive           = "drive";
    inline constexpr const char* drivePlace      = "drivePlace";   // Input / Output
    // wavefold
    inline constexpr const char* fold            = "fold";
    inline constexpr const char* shape           = "shape";
    inline constexpr const char* foldMod         = "foldMod";
    inline constexpr const char* foldModAmount   = "foldModAmount";
    // bias (the switch, the knob, the outside sound)
    inline constexpr const char* biasSets        = "biasSets";   // Offset / Outside: the module's bias switch
    inline constexpr const char* bias            = "bias";
    inline constexpr const char* outside         = "outside";
    inline constexpr const char* biasMod         = "biasMod";
    inline constexpr const char* biasModAmount   = "biasModAmount";
    // strike
    inline constexpr const char* strikeBy        = "strikeBy";
    inline constexpr const char* burst           = "burst";   // 1 .. 8 strikes
    inline constexpr const char* spacing         = "spacing";
    inline constexpr const char* strikeDecay     = "strikeDecay";
    inline constexpr const char* strikeOpens     = "strikeOpens";
    inline constexpr const char* threshold       = "threshold";
    inline constexpr const char* velocity        = "velocity";
    inline constexpr const char* strike          = "strike";   // the Strike button
    // modulation
    inline constexpr const char* lfoRate         = "lfoRate";
    inline constexpr const char* lfoShape        = "lfoShape";
    inline constexpr const char* lfoSync         = "lfoSync";
    inline constexpr const char* followListen    = "followListen";
    inline constexpr const char* followSense     = "followSense";
    inline constexpr const char* followAttack    = "followAttack";
    inline constexpr const char* followRelease   = "followRelease";
    // output
    inline constexpr const char* level           = "level";
    inline constexpr const char* mix             = "mix";
    inline constexpr const char* limit           = "limit";   // the output's soft limiter
    inline constexpr const char* quality         = "quality";   // 2x / 4x / 8x

    inline constexpr int kNumControls = 32;

    // Menu lists (also used by the panel).
    juce::StringArray inSources();
    juce::StringArray places();
    juce::StringArray shapes();
    juce::StringArray foldMods();
    juce::StringArray biasSetsNames();
    juce::StringArray outsides();
    juce::StringArray biasMods();
    juce::StringArray strikeSources();
    juce::StringArray bursts();
    juce::StringArray lfoShapes();
    juce::StringArray listens();
    juce::StringArray qualities();

    // The texts Logic shows (and the panel), for the knobs and the fader.
    juce::String gainText (float v);
    juce::String foldText (float v);
    juce::String percentText (float v);
    juce::String signedPercentText (float v);
    juce::String levelText (float v);
    juce::String thresholdText (float db);
    juce::String msText (float ms);
    juce::String spacingText (float v);
    juce::String lfoRateText (float v, bool sync);

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
}
