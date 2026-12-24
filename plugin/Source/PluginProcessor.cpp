#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // The order of the fast-access table (the same as the control list).
    enum Slot
    {
        sInSource, sGain,
        sDrive, sDrivePlace,
        sFold, sShape, sFoldMod, sFoldModAmount,
        sBiasSets, sBias, sOutside, sBiasMod, sBiasModAmount,
        sStrikeBy, sBurst, sSpacing, sStrikeDecay, sStrikeOpens, sThreshold, sVelocity, sStrike,
        sLfoRate, sLfoShape, sLfoSync, sFollowListen, sFollowSense, sFollowAttack, sFollowRelease,
        sLevel, sMix, sLimit, sQuality,
        kSlots
    };
    static_assert (kSlots == FdParams::kNumControls, "every control has a slot");
}

FoldathrooAudioProcessor::FoldathrooAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", FdParams::createLayout())
{
    int i = 0;
    for (auto* base : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (base))
            if (i < FdParams::kNumControls) { prm[i] = rp; p[i++] = apvts.getRawParameterValue (rp->paramID); }
    jassert (i == FdParams::kNumControls);
    // So the panel shows the right values even before Logic starts the audio (Logic prepares it again anyway).
    engine.setParams (readParams());
    engine.prepare (48000.0, 512);
}

fd::Params FoldathrooAudioProcessor::readParams() const
{
    auto v = [this] (int s) { return p[s]->load (std::memory_order_relaxed); };
    auto n = [this] (int s) { return juce::roundToInt (p[s]->load (std::memory_order_relaxed)); };
    auto b = [this] (int s) { return p[s]->load (std::memory_order_relaxed) > 0.5f; };
    fd::Params P;
    P.inSource = n (sInSource); P.gain = v (sGain);
    P.drive = b (sDrive); P.drivePlace = n (sDrivePlace);
    P.fold = v (sFold); P.shape = n (sShape); P.foldMod = n (sFoldMod); P.foldModAmount = v (sFoldModAmount);
    P.biasSets = n (sBiasSets); P.bias = v (sBias); P.outside = n (sOutside); P.biasMod = n (sBiasMod); P.biasModAmount = v (sBiasModAmount);
    P.strikeBy = n (sStrikeBy); P.burst = n (sBurst); P.spacing = v (sSpacing); P.strikeDecay = v (sStrikeDecay); P.strikeOpens = v (sStrikeOpens); P.threshold = v (sThreshold); P.velocity = b (sVelocity); P.strike = b (sStrike);
    P.lfoRate = v (sLfoRate); P.lfoShape = n (sLfoShape); P.lfoSync = b (sLfoSync); P.followListen = n (sFollowListen); P.followSense = v (sFollowSense); P.followAttack = v (sFollowAttack); P.followRelease = v (sFollowRelease);
    P.level = v (sLevel); P.mix = v (sMix); P.limit = b (sLimit); P.quality = n (sQuality);
    return P;
}

void FoldathrooAudioProcessor::writeParams (const fd::Params& P)
{
    auto set = [this] (int s, float real)
    {
        auto* r = prm[s];
        const float v = r->convertTo0to1 (real);
        if (std::fabs (r->getValue() - v) > 1.0e-7f) r->setValueNotifyingHost (v);
    };
    auto f = [] (bool b) { return b ? 1.0f : 0.0f; };
    set (sInSource, (float) P.inSource); set (sGain, P.gain);
    set (sDrive, f (P.drive)); set (sDrivePlace, (float) P.drivePlace);
    set (sFold, P.fold); set (sShape, (float) P.shape); set (sFoldMod, (float) P.foldMod); set (sFoldModAmount, P.foldModAmount);
    set (sBiasSets, (float) P.biasSets); set (sBias, P.bias); set (sOutside, (float) P.outside); set (sBiasMod, (float) P.biasMod); set (sBiasModAmount, P.biasModAmount);
    set (sStrikeBy, (float) P.strikeBy); set (sBurst, (float) P.burst); set (sSpacing, P.spacing); set (sStrikeDecay, P.strikeDecay); set (sStrikeOpens, P.strikeOpens); set (sThreshold, P.threshold); set (sVelocity, f (P.velocity)); set (sStrike, 0.0f);
    set (sLfoRate, P.lfoRate); set (sLfoShape, (float) P.lfoShape); set (sLfoSync, f (P.lfoSync)); set (sFollowListen, (float) P.followListen); set (sFollowSense, P.followSense); set (sFollowAttack, P.followAttack); set (sFollowRelease, P.followRelease);
    set (sLevel, P.level); set (sMix, P.mix); set (sLimit, f (P.limit));
    // (Quality: never set by a preset)
}

void FoldathrooAudioProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, fd::presets::kNumPresets - 1, index);
    writeParams (fd::presets::presetParams (index, readParams()));
    currentPreset = index;
}

void FoldathrooAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.latencySamples());
    const size_t n = (size_t) juce::jmax (samplesPerBlock, 16384);
    for (auto* v : { &inL, &inR, &scL, &scR, &outL, &outR }) v->assign (n, 0.0f);
}

bool FoldathrooAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    auto okInput = [] (const juce::AudioChannelSet& s, bool mayBeOff)
    {
        return (mayBeOff && s.isDisabled()) || s == juce::AudioChannelSet::mono() || s == juce::AudioChannelSet::stereo();
    };
    return layouts.inputBuses.size() == 2
        && okInput (layouts.getChannelSet (true, 0), false)
        && okInput (layouts.getChannelSet (true, 1), true);
}

void FoldathrooAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                                engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())                          engine.noteOff (m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
}

void FoldathrooAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    engine.setParams (readParams());
    {
        // Logic's tempo and bar, for the synced LFO and Burst
        double bpm = 120.0, ppq = -1.0;
        bool playing = false;
        if (auto* ph = getPlayHead())
            if (const auto pos = ph->getPosition())
            {
                bpm = pos->getBpm().orFallback (120.0);
                playing = pos->getIsPlaying();
                if (const auto q = pos->getPpqPosition()) ppq = *q;
            }
        engine.setTransport (bpm, playing, ppq);
    }

    const int n = buffer.getNumSamples();
    auto out = getBusBuffer (buffer, false, 0);
    const int numOut = out.getNumChannels();
    if (numOut == 0 || n > (int) outL.size()) { midi.clear(); return; }

    // The inputs and the output share memory, so the inputs are copied out first.
    auto copyIn = [n] (const juce::AudioBuffer<float>& in, std::vector<float>& l, std::vector<float>& r, bool& stereo) -> bool
    {
        if (in.getNumChannels() == 0) return false;
        juce::FloatVectorOperations::copy (l.data(), in.getReadPointer (0), n);
        stereo = in.getNumChannels() > 1;
        if (stereo) juce::FloatVectorOperations::copy (r.data(), in.getReadPointer (1), n);
        return true;
    };
    bool inStereo = false, scStereo = false;
    const bool haveIn = copyIn (getBusBuffer (buffer, true, 0), inL, inR, inStereo);
    bool haveSc = false;
    if (auto* sc = getBus (true, 1); sc != nullptr && sc->isEnabled())
        haveSc = copyIn (getBusBuffer (buffer, true, 1), scL, scR, scStereo);

    // Render up to each MIDI event, then apply it, so strikes and pitches land exactly where they are in the bar.
    int pos = 0;
    auto renderTo = [&] (int end)
    {
        if (end <= pos) return;
        engine.process (haveIn ? inL.data() + pos : nullptr, haveIn && inStereo ? inR.data() + pos : nullptr,
                        haveSc ? scL.data() + pos : nullptr, haveSc && scStereo ? scR.data() + pos : nullptr,
                        outL.data() + pos, outR.data() + pos, end - pos);
        pos = end;
    };
    for (const auto meta : midi)
    {
        renderTo (juce::jlimit (0, n, meta.samplePosition));
        handleMidi (meta.getMessage());
    }
    renderTo (n);

    if (numOut == 1)
        for (int i = 0; i < n; ++i) out.getWritePointer (0)[i] = 0.5f * (outL[(size_t) i] + outR[(size_t) i]);
    else
    {
        juce::FloatVectorOperations::copy (out.getWritePointer (0), outL.data(), n);
        juce::FloatVectorOperations::copy (out.getWritePointer (1), outR.data(), n);
        for (int c = 2; c < numOut; ++c) out.clear (c, 0, n);
    }
    midi.clear();
}

juce::AudioProcessorEditor* FoldathrooAudioProcessor::createEditor()
{
    return new FoldathrooAudioProcessorEditor (*this);
}

void FoldathrooAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("preset", currentPreset.load(), nullptr);   // the Preset menu's entry (0 = Init)
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void FoldathrooAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            currentPreset = tree.hasProperty ("preset") ? juce::jlimit (0, fd::presets::kNumPresets - 1, (int) tree["preset"]) : 0;
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FoldathrooAudioProcessor();
}
