#include "Parameters.h"
#include <foldathroo/Params.h>

namespace FdParams
{
namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    using TextFn = std::function<juce::String (float, int)>;

    void addFloat (Layout& l, const char* id, const juce::String& name, float lo, float hi, float def, TextFn text)
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (text))));
    }
    void addChoice (Layout& l, const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    }
    void addBool (Layout& l, const char* id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
    juce::String dbText (float db, bool plus = true)
    {
        if (db <= -119.0f) return "-inf dB";
        const bool small = std::fabs (db) < 9.95f;
        return (plus && db > 0.05f ? "+" : "") + (small ? juce::String (db, 1) : juce::String (juce::roundToInt (db))) + " dB";
    }
}

juce::StringArray inSources()     { return { "Track", "Side chain", "Note sine", "Note triangle" }; }
juce::StringArray places()        { return { "Input", "Output" }; }
juce::StringArray shapes()        { return { "Triangle", "Round", "Body", "Soft" }; }
juce::StringArray foldMods()      { return { "Off", "LFO", "Follower", "Side chain" }; }
juce::StringArray biasSetsNames() { return { "Offset", "Outside" }; }
juce::StringArray outsides()      { return { "Off", "Side chain", "Note sub" }; }
juce::StringArray biasMods()      { return { "Off", "LFO", "Follower", "Strike" }; }
juce::StringArray strikeSources() { return { "Notes", "Track hits", "Side chain hits", "Notes or hits", "LFO" }; }
juce::StringArray bursts()        { return { "1", "2", "3", "4", "5", "6", "7", "8" }; }
juce::StringArray lfoShapes()     { return { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random steps", "Random smooth" }; }
juce::StringArray listens()       { return { "Track", "Side chain" }; }
juce::StringArray qualities()     { return { "2x", "4x", "8x" }; }

juce::String gainText (float v) { return dbText (fd::gainDb (v)); }
juce::String percentText (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
juce::String foldText (float v) { return v <= 0.0f ? juce::String ("off") : percentText (v); }
juce::String signedPercentText (float v) { const int p = juce::roundToInt (v * 100.0f); return (p > 0 ? "+" : "") + juce::String (p) + "%"; }
juce::String levelText (float v) { return dbText (fd::levelDb (v)); }
juce::String thresholdText (float db) { return dbText (db, false); }

juce::String msText (float ms)
{
    if (ms >= 999.5f) return juce::String (ms / 1000.0f, 2) + " s";
    return (ms < 9.95f ? juce::String (ms, 1) : juce::String (juce::roundToInt (ms))) + " ms";
}

juce::String spacingText (float v) { return fd::kSpacingNames[fd::spacingIndex (v)]; }

juce::String lfoRateText (float v, bool sync)
{
    if (sync) return fd::kDivisionNames[fd::divisionIndex (v)];
    const float hz = fd::lfoHz (v);
    return juce::String (hz, hz < 0.995f ? 2 : 1) + " Hz";
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    Layout l;
    const fd::Params d;
    auto textOf = [] (juce::String (*fn) (float)) { return [fn] (float v, int) { return fn (v); }; };

    // input and drive
    addChoice (l, inSource, "Source", inSources(), d.inSource);
    addFloat (l, gain, "Gain", 0.0f, 1.0f, d.gain, textOf (gainText));
    addBool (l, drive, "Drive", d.drive);
    addChoice (l, drivePlace, "Drive place", places(), d.drivePlace);
    // wavefold
    addFloat (l, fold, "Fold", 0.0f, 1.0f, d.fold, textOf (foldText));
    addChoice (l, shape, "Shape", shapes(), d.shape);
    addChoice (l, foldMod, "Fold mod source", foldMods(), d.foldMod);
    addFloat (l, foldModAmount, "Fold mod amount", -1.0f, 1.0f, d.foldModAmount, textOf (signedPercentText));
    // bias
    addChoice (l, biasSets, "Bias knob sets", biasSetsNames(), d.biasSets);
    addFloat (l, bias, "Bias", -1.0f, 1.0f, d.bias, textOf (signedPercentText));
    addChoice (l, outside, "Outside sound", outsides(), d.outside);
    addChoice (l, biasMod, "Bias mod source", biasMods(), d.biasMod);
    addFloat (l, biasModAmount, "Bias mod amount", -1.0f, 1.0f, d.biasModAmount, textOf (signedPercentText));
    // strike
    addChoice (l, strikeBy, "Strike by", strikeSources(), d.strikeBy);
    addChoice (l, burst, "Burst", bursts(), d.burst);
    addFloat (l, spacing, "Burst spacing", 0.0f, 1.0f, d.spacing, textOf (spacingText));
    addFloat (l, strikeDecay, "Strike decay", 0.0f, 1.0f, d.strikeDecay, [] (float v, int) { return msText (fd::strikeDecayMs (v)); });
    addFloat (l, strikeOpens, "Strike opens", 0.0f, 1.0f, d.strikeOpens, textOf (percentText));
    addFloat (l, threshold, "Threshold", -60.0f, 0.0f, d.threshold, textOf (thresholdText));
    addBool (l, velocity, "Velocity", d.velocity);
    addBool (l, strike, "Strike", d.strike);
    // modulation
    addFloat (l, lfoRate, "LFO rate", 0.0f, 1.0f, d.lfoRate, [] (float v, int) { return lfoRateText (v, false); });
    addChoice (l, lfoShape, "LFO shape", lfoShapes(), d.lfoShape);
    addBool (l, lfoSync, "LFO sync", d.lfoSync);
    addChoice (l, followListen, "Follower listens to", listens(), d.followListen);
    addFloat (l, followSense, "Follower sense", 0.0f, 1.0f, d.followSense, [] (float v, int) { return dbText (fd::senseDb (v)); });
    addFloat (l, followAttack, "Follower attack", 0.0f, 1.0f, d.followAttack, [] (float v, int) { return msText (fd::followAttackMs (v)); });
    addFloat (l, followRelease, "Follower release", 0.0f, 1.0f, d.followRelease, [] (float v, int) { return msText (fd::followReleaseMs (v)); });
    // output
    addFloat (l, level, "Level", 0.0f, 1.0f, d.level, textOf (levelText));
    addFloat (l, mix, "Mix", 0.0f, 1.0f, d.mix, textOf (percentText));
    addBool (l, limit, "Output limit", d.limit);
    addChoice (l, quality, "Quality", qualities(), d.quality);
    return l;
}
}
