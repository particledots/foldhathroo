// FoldathrooCheck: runs the plugin layer without a host.
//
//   1. The list of controls is exactly the one fixed in 0.1.0 (same ids, order, ranges, defaults, menu lists), so saved
//      projects and automation keep working. Anything added later must be at the end, version 2.
//   2. Saved projects: this version's state comes back exactly (with the zoom); a project saved by every earlier version
//      (from the golden lists) loads with every control as saved; missing controls get their defaults.
//   3. First load: the defaults make a clearly folded sound, about as loud as the plain one.
//   4. Hosting like Logic: mono, stereo and mono-to-stereo, every sample rate, odd block sizes, bypass, preparing again,
//      MIDI notes striking on their exact sample, the Strike button, the side chain as a MIDI-controlled effect and as the
//      outside sound, the latency Logic is told is the real one.
//   5. The panel: every zoom size; "foldathroo" fits between its ornaments (measured, and in the drawn pixels, at five
//      sizes); every text it draws fits and touches no other (also every knob value over its whole range, every menu
//      entry, every preset's panel and lines); no two controls overlap; the dimming rules; the live pictures show the
//      sound; the fixed artwork is a stored picture; the live update is much lighter than drawing the whole panel.
//   6. Heavy random automation of every control stays finite and bounded.
//   7. CPU of the whole plugin layer (information).
//   8. Presets: Logic's list and the panel's are the same (Init and 12 factory presets); every preset keeps Quality; Init
//      is the first load; the chosen preset is saved with the project.
//   9. Logic's tempo reaches the synced LFO and Burst (a play head like Logic's).
//
// The build workflow runs it on every push and fails if any check fails. "--snapshot <folder>" writes pictures of the
// panel; "--write-golden" writes the 0.1.0 control list (once, for the first build).

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <vector>

static int checks = 0, failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static constexpr double kPi = 3.14159265358979323846;
using Proc = FoldathrooAudioProcessor;

static std::vector<juce::RangedAudioParameter*> allParams (Proc& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
            v.push_back (p);
    return v;
}
static float realValue (juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }
static void setReal (juce::RangedAudioParameter* p, float v) { p->setValueNotifyingHost (p->convertTo0to1 (v)); }
static juce::RangedAudioParameter* param (Proc& proc, const char* id)
{
    return dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
}

// Runs the processor like Logic does: main input (mono or stereo), side chain (optional), stereo or mono output, MIDI.
// A play head like Logic's: a tempo, playing or not, and the place in beats (moved on by the runner).
struct FakePlayHead : public juce::AudioPlayHead
{
    juce::AudioPlayHead::PositionInfo info;
    juce::Optional<juce::AudioPlayHead::PositionInfo> getPosition() const override { return info; }
};

struct Runner
{
    Proc proc;
    double rate;
    int inCh, outCh;
    bool side;
    std::vector<float> outL, outR;

    Runner (double sr, int inChannels = 2, int outChannels = 2, bool sideChain = false, int block = 512)
        : rate (sr), inCh (inChannels), outCh (outChannels), side (sideChain)
    {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (inCh == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        layout.inputBuses.add (side ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled());
        layout.outputBuses.add (outCh == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        const bool ok = proc.setBusesLayout (layout);
        CHECK (ok, "the layout %d in (side chain %d) -> %d out is accepted", inCh, (int) side, outCh);
        proc.setRateAndBufferSizeDetails (sr, block);
        proc.prepareToPlay (sr, block);
    }

    // in (i, l, r, sl, sr): the input and side chain at absolute sample i. notes: MIDI to add to a block (offset, message).
    void run (double seconds, const std::function<void (long, float&, float&, float&, float&)>& in, int block = 512,
              const std::function<void (long, juce::MidiBuffer&, int)>& midiFor = {}, bool bypassed = false,
              const std::function<void (long)>& before = {})
    {
        const long total = (long) (seconds * rate);
        const int chans = std::max (inCh + (side ? 2 : 0), outCh);
        juce::AudioBuffer<float> buf (chans, block);
        long done = 0;
        while (done < total)
        {
            const int n = (int) std::min<long> (block, total - done);
            if (before) before (done);
            buf.setSize (chans, n, false, false, true);
            buf.clear();
            const long start = (long) outL.size();
            for (int i = 0; i < n; ++i)
            {
                float l = 0, r = 0, sl = 0, sr = 0;
                if (in) in (start + i, l, r, sl, sr);
                buf.setSample (0, i, inCh == 1 ? 0.5f * (l + r) : l);
                if (inCh == 2) buf.setSample (1, i, r);
                if (side) { buf.setSample (inCh, i, sl); buf.setSample (inCh + 1, i, sr); }
            }
            juce::MidiBuffer midi;
            if (midiFor) midiFor (start, midi, n);
            if (bypassed) proc.processBlockBypassed (buf, midi);
            else proc.processBlock (buf, midi);
            for (int i = 0; i < n; ++i)
            {
                outL.push_back (buf.getSample (0, i));
                outR.push_back (buf.getSample (outCh == 1 ? 0 : 1, i));
            }
            done += n;
        }
    }
    bool finite (double limit, double& mx) const
    {
        mx = 0.0;
        for (size_t i = 0; i < outL.size(); ++i)
        {
            if (! std::isfinite (outL[i]) || ! std::isfinite (outR[i])) return false;
            mx = std::max (mx, (double) std::max (std::fabs (outL[i]), std::fabs (outR[i])));
        }
        return mx < limit;
    }
};

using In = std::function<void (long, float&, float&, float&, float&)>;
static In tone (double sr, double hz, float amp)
{
    return [=] (long i, float& l, float& r, float&, float&) { l = r = amp * (float) std::sin (2.0 * kPi * hz * (double) i / sr); };
}
static In noiseIn (unsigned seed, float amp)
{
    auto g = std::make_shared<std::mt19937> (seed);
    return [=] (long, float& l, float& r, float&, float&) { std::uniform_real_distribution<float> u (-amp, amp); l = u (*g); r = u (*g); };
}
static double rmsOf (const std::vector<float>& v, size_t a, size_t b)
{
    b = std::min (b, v.size());
    double s = 0.0;
    for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
}
static double peakOf (const std::vector<float>& v, size_t a, size_t b)
{
    b = std::min (b, v.size());
    double m = 0.0;
    for (size_t i = a; i < b; ++i) m = std::max (m, (double) std::fabs (v[i]));
    return m;
}
static double amplitudeAt (const std::vector<float>& v, size_t a, size_t b, double hz, double sr)
{
    b = std::min (b, v.size());
    double re = 0.0, im = 0.0, ws = 0.0;
    for (size_t i = a; i < b; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) (i - a) / (double) (b - a - 1));
        re += w * v[i] * std::cos (2.0 * kPi * hz * (double) i / sr);
        im += w * v[i] * std::sin (2.0 * kPi * hz * (double) i / sr);
        ws += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / ws;
}

// ------------------------------------------------------------------------------------------------ 1. the control list

// A value written the same on every computer (4 decimals; the last float digit and "-0" differ between compilers).
static juce::String tidy (float v)
{
    double r = std::round ((double) v * 10000.0) / 10000.0;
    if (r == 0.0) r = 0.0;
    return juce::String (r, 4);
}

static juce::StringArray dumpLayout (Proc& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " | default " << tidy (p->convertFrom0to1 (p->getDefaultValue()));
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

static juce::Array<juce::File> goldenFiles (const juce::File& dir)
{
    auto files = dir.findChildFiles (juce::File::findFiles, false, "layout-*.txt");
    files.sort();
    return files;
}

static void testControlList (Proc& proc, const juce::File& goldenDir, bool writeGolden)
{
    const auto now = dumpLayout (proc);
    const juce::File first = goldenDir.getChildFile ("layout-0.1.0.txt");
    if (writeGolden)
    {
        first.replaceWithText (now.joinIntoString ("\n") + "\n");
        std::printf ("wrote %s (%d controls)\n", first.getFullPathName().toRawUTF8(), now.size());
        return;
    }
    CHECK (first.existsAsFile(), "the 0.1.0 control list is stored");
    CHECK (now.size() == FdParams::kNumControls, "%d controls", now.size());
    for (const auto& f : goldenFiles (goldenDir))
    {
        juce::StringArray old;
        old.addLines (f.loadFileAsString());
        old.removeEmptyStrings();
        CHECK (now.size() >= old.size(), "%s: control count %d is smaller than the shipped %d", f.getFileName().toRawUTF8(), now.size(), old.size());
        int same = 0;
        for (int i = 0; i < old.size() && i < now.size(); ++i)
        {
            if (old[i] == now[i]) ++same;
            else std::printf ("control %d differs from %s:\n   shipped: %s\n   now:     %s\n", i, f.getFileName().toRawUTF8(), old[i].toRawUTF8(), now[i].toRawUTF8());
        }
        CHECK (same == old.size(), "%s: %d of %d controls identical (ids, order, version, range, default, menus)", f.getFileName().toRawUTF8(), same, old.size());
        for (int i = old.size(); i < now.size(); ++i)
            CHECK (! now[i].contains (" v1 "), "control added after %s must be version 2 or later: %s", f.getFileName().toRawUTF8(), now[i].toRawUTF8());
        std::printf ("control list: %d controls, first %d identical to %s\n", now.size(), same, f.getFileName().toRawUTF8());
    }
    // the identifiers are plain (no hyphens, accents or spaces)
    for (auto* p : allParams (proc))
        CHECK (p->paramID.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"), "plain id: %s", p->paramID.toRawUTF8());
}

// ------------------------------------------------------------------------------------------------ 2. saved projects

static void compareAll (Proc& a, Proc& b, const char* what)
{
    auto pa = allParams (a), pb = allParams (b);
    CHECK (pa.size() == pb.size(), "%s: control count", what);
    int different = 0;
    for (size_t i = 0; i < pa.size() && i < pb.size(); ++i)
        if (std::fabs (realValue (pa[i]) - realValue (pb[i])) > 1.0e-5f)
        {
            ++different;
            std::printf ("  %s: %s is %g, expected %g\n", what, pb[i]->paramID.toRawUTF8(), realValue (pb[i]), realValue (pa[i]));
        }
    CHECK (different == 0, "%s: %d controls changed", what, different);
}

static void testSavedProjects (const juce::File& goldenDir)
{
    {
        Proc a;
        std::mt19937 g (31);
        for (auto* p : allParams (a)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        a.setZoom (4);
        juce::MemoryBlock block;
        a.getStateInformation (block);
        Proc b;
        b.setStateInformation (block.getData(), (int) block.getSize());
        compareAll (a, b, "project saved by this version");
        CHECK (b.getZoom() == 4, "zoom saved with the project (%d)", b.getZoom());
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize()))
            CHECK (xml->hasTagName ("Parameters") && xml->getNumChildElements() == FdParams::kNumControls, "state layout: %d entries", xml->getNumChildElements());
    }
    for (const auto& f : goldenFiles (goldenDir))
    {
        juce::StringArray old;
        old.addLines (f.loadFileAsString());
        old.removeEmptyStrings();
        const juce::String version = f.getFileNameWithoutExtension().fromFirstOccurrenceOf ("layout-", false, false);
        Proc source;
        std::mt19937 g ((unsigned) version.hashCode());
        juce::XmlElement xml ("Parameters");
        xml.setAttribute ("pluginVersion", version);
        auto ps = allParams (source);
        for (int i = 0; i < old.size() && i < (int) ps.size(); ++i)
        {
            setReal (ps[(size_t) i], ps[(size_t) i]->convertFrom0to1 (std::uniform_real_distribution<float> (0.0f, 1.0f) (g)));
            auto* e = xml.createNewChildElement ("PARAM");
            e->setAttribute ("id", ps[(size_t) i]->paramID);
            e->setAttribute ("value", (double) realValue (ps[(size_t) i]));
        }
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (xml, block);
        Proc loaded;
        loaded.setStateInformation (block.getData(), (int) block.getSize());
        const juce::String what = "project saved by " + version;
        compareAll (source, loaded, what.toRawUTF8());
        CHECK (loaded.getZoom() == Proc::kDefaultZoom, "%s: default zoom", what.toRawUTF8());
    }
    {
        juce::XmlElement xml ("Parameters");
        auto* e = xml.createNewChildElement ("PARAM"); e->setAttribute ("id", "level"); e->setAttribute ("value", 0.25);
        auto* u = xml.createNewChildElement ("PARAM"); u->setAttribute ("id", "somethingElse"); u->setAttribute ("value", 3.0);
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (xml, block);
        Proc loaded;
        loaded.setStateInformation (block.getData(), (int) block.getSize());
        CHECK (std::fabs (realValue (param (loaded, "level")) - 0.25f) < 1e-6f, "the saved control comes back");
        CHECK (std::fabs (realValue (param (loaded, "fold")) - fd::Params().fold) < 1e-6f && realValue (param (loaded, "limit")) > 0.5f,
               "missing controls get their defaults");
    }
}

// ------------------------------------------------------------------------------------------------ 3. first load

static void testDefaults()
{
    // a drum-like sound (decaying low tones) and a plain tone: clearly folded, about as loud
    Runner r (48000.0);
    auto src = [] (long i, float& l, float& rr, float&, float&)
    {
        const double u = (double) (i % 12000) / 48000.0;
        l = 0.6f * (float) (std::exp (-u * 9.0) * std::sin (2.0 * kPi * 110.0 * u));
        rr = 0.6f * (float) (std::exp (-u * 9.0) * std::sin (2.0 * kPi * 165.0 * u));
    };
    r.run (2.0, src);
    std::vector<float> in;
    for (long i = 0; i < (long) r.outL.size(); ++i) { float l, rr, a, b; src (i, l, rr, a, b); in.push_back (l); }
    const double lvl = 20.0 * std::log10 (rmsOf (r.outL, 12000, 96000) / rmsOf (in, 12000, 96000));
    Runner q (48000.0);
    q.run (1.0, tone (48000.0, 220.0, 0.355f));
    const double h1 = amplitudeAt (q.outL, 12000, 47000, 220.0, 48000.0);
    double rest = 0.0;
    for (int h = 3; h < 20; h += 2) rest += std::pow (amplitudeAt (q.outL, 12000, 47000, 220.0 * h, 48000.0), 2.0);
    const double share = std::sqrt (rest) / h1;
    double diff = 0.0;
    for (size_t i = 4800; i < r.outL.size(); ++i) diff += std::fabs (r.outL[i] - r.outR[i]);
    CHECK (std::fabs (lvl) < 6.0 && share > 0.4, "first load: clearly folded (new harmonics %.0f%% of the note), about as loud (%.1f dB)", share * 100.0, lvl);
    CHECK (diff / (double) r.outL.size() > 1e-3, "first load: left and right stay separate");
    CHECK (peakOf (r.outL, 0, r.outL.size()) < 0.9, "first load: no clipping (%.2f)", peakOf (r.outL, 0, r.outL.size()));
    std::printf ("first load: new harmonics %.0f%% of the note, drum-like sound %+.1f dB, peak %.2f\n", share * 100.0, lvl, peakOf (r.outL, 0, r.outL.size()));
}

// ------------------------------------------------------------------------------------------------ 4. hosting like Logic

static void testHosting()
{
    struct L { int in, out; };
    for (const L l : { L { 1, 1 }, L { 1, 2 }, L { 2, 2 } })
        for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        {
            Runner r (sr, l.in, l.out);
            std::mt19937 g ((unsigned) sr + (unsigned) (l.in * 3 + l.out));
            std::uniform_int_distribution<int> u (1, 4096);
            const long total = (long) (1.5 * sr);
            long done = 0;
            while (done < total)
            {
                const int n = (int) std::min<long> (u (g), total - done);
                r.run ((double) n / sr + 0.1 / sr, tone (sr, 330.0, 0.4f), n, [] (long start, juce::MidiBuffer& m, int len)
                {
                    if (start % 7 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48 + (int) (start % 24), (juce::uint8) 100), len / 2);
                });
                done += n;
            }
            double mx;
            CHECK (r.finite (4.0, mx), "%d in -> %d out at %.0f Hz, odd block sizes, notes: finite (max %.2f)", l.in, l.out, sr, mx);
        }

    // Logic's bypass and preparing again
    {
        Runner r (48000.0);
        r.run (0.5, tone (48000.0, 200.0, 0.5f));
        r.run (0.5, tone (48000.0, 200.0, 0.5f), 512, {}, true);
        r.proc.prepareToPlay (96000.0, 256);
        r.rate = 96000.0;
        r.run (0.5, tone (96000.0, 200.0, 0.5f), 256);
        double mx;
        CHECK (r.finite (4.0, mx), "bypass and a new sample rate: finite (max %.2f)", mx);
    }

    // The latency Logic is told is the real one, at every Quality
    for (int q = 0; q < 3; ++q)
    {
        Runner r (48000.0);
        setReal (param (r.proc, FdParams::mix), 0.0f);
        setReal (param (r.proc, FdParams::quality), (float) q);
        r.proc.prepareToPlay (48000.0, 512);
        r.run (0.1, [] (long i, float& l, float& rr, float&, float&) { l = rr = i == 1000 ? 1.0f : 0.0f; });
        size_t at = 0;
        for (size_t i = 0; i < r.outL.size(); ++i) if (std::fabs (r.outL[i]) > std::fabs (r.outL[at])) at = i;
        CHECK ((int) at - 1000 == r.proc.getLatencySamples() && r.proc.getLatencySamples() > 0,
               "Quality %d: Logic is told %d samples of latency, the sound is %d late", q, r.proc.getLatencySamples(), (int) at - 1000);
    }

    // MIDI: a note strikes on its exact sample (the note oscillator, the fader down)
    {
        Runner r (48000.0);
        using namespace FdParams;
        setReal (param (r.proc, inSource), (float) fd::InNoteTri);
        setReal (param (r.proc, fold), 0.0f);
        r.proc.prepareToPlay (48000.0, 512);
        r.run (0.05, {}, 512, [] (long start, juce::MidiBuffer& m, int) { if (start == 1024) m.addEvent (juce::MidiMessage::noteOn (1, 84, (juce::uint8) 127), 300); });
        size_t first = 0;
        for (size_t i = 0; i < r.outL.size(); ++i) if (std::fabs (r.outL[i]) > 1.0e-3f) { first = i; break; }
        const long expect = 1024 + 300 + r.proc.getLatencySamples();
        CHECK ((long) first >= expect - 24 && (long) first <= expect + 48, "a note strikes where it is in the block (sound starts at %zu, note at %ld)", first, expect);
        CHECK (peakOf (r.outL, 0, r.outL.size()) > 0.1, "a note's strike is heard with the fader down (%.3f)", peakOf (r.outL, 0, r.outL.size()));
    }

    // The Strike button strikes, through the plugin's own control
    {
        Runner r (48000.0);
        using namespace FdParams;
        setReal (param (r.proc, fold), 0.0f);
        r.proc.prepareToPlay (48000.0, 512);
        r.run (0.05, tone (48000.0, 440.0, 0.3f));
        const double before = peakOf (r.outL, 0, r.outL.size());
        setReal (param (r.proc, strike), 1.0f);
        r.run (0.02, tone (48000.0, 440.0, 0.3f));
        setReal (param (r.proc, strike), 0.0f);
        r.run (0.05, tone (48000.0, 440.0, 0.3f));
        CHECK (r.proc.getEngine().strikeCount() == 1 && before < 1e-5 && peakOf (r.outL, 2400, r.outL.size()) > 0.05,
               "the Strike button strikes once (%d), and is heard", r.proc.getEngine().strikeCount());
    }

    // The side chain as the outside sound: it comes through with the fader down
    {
        Runner r (48000.0, 2, 2, true);
        using namespace FdParams;
        setReal (param (r.proc, fold), 0.0f);
        setReal (param (r.proc, outside), (float) fd::OutsideSide);
        r.proc.prepareToPlay (48000.0, 512);
        r.run (1.0, [] (long i, float& l, float& rr, float& sl, float& sr)
        {
            l = rr = 0.3f * (float) std::sin (2.0 * kPi * 500.0 * (double) i / 48000.0);
            sl = sr = 0.2f * (float) std::sin (2.0 * kPi * 300.0 * (double) i / 48000.0);
        });
        CHECK (amplitudeAt (r.outL, 12000, 47000, 300.0, 48000.0) > 0.05 && amplitudeAt (r.outL, 12000, 47000, 500.0, 48000.0) < 1e-4,
               "fader down, side chain as the outside sound: only that comes through");
    }

    // A MIDI-controlled effect in Logic: no track audio, the side chain's audio is folded (after the 2 s hold)
    {
        Runner r (48000.0, 2, 2, true);
        r.run (3.0, [] (long i, float& l, float& rr, float& sl, float& sr)
        {
            l = rr = 0.0f;
            sl = sr = 0.3f * (float) std::sin (2.0 * kPi * 300.0 * (double) i / 48000.0);
        });
        CHECK (r.proc.getBus (true, 1)->isEnabled() && r.proc.getEngine().sidechainFeeding(), "the side chain bus is on and stands in for the track");
        CHECK (amplitudeAt (r.outL, 120000, 144000, 300.0, 48000.0) > 0.1, "side chain only: it is folded (%.3f)", amplitudeAt (r.outL, 120000, 144000, 300.0, 48000.0));
    }
}

// ------------------------------------------------------------------------------------------------ 5. the panel

static juce::Component* findById (juce::Component& c, const juce::String& id)
{
    if (c.getComponentID() == id) return &c;
    for (auto* child : c.getChildren())
        if (auto* f = findById (*child, id)) return f;
    return nullptr;
}

// Draws the whole panel once with the text recorder on; checks every text fits the panel and touches no other.
static int checkTexts (Proc& proc, const char* state)
{
    std::vector<FdStyle::DrawnText> rec;
    FdStyle::textRecorder() = &rec;
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* e = dynamic_cast<FoldathrooAudioProcessorEditor*> (ed.get());
        e->getPanel().refresh();
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::Graphics g (img);
        ed->paintEntireComponent (g, true);
    }
    FdStyle::textRecorder() = nullptr;
    int bad = 0;
    for (size_t i = 0; i < rec.size(); ++i)
    {
        const auto& a = rec[i];
        if (a.text.trim().isEmpty()) continue;
        if (a.box.getX() < 2.0f || a.box.getRight() > FdStyle::panelW - 2.0f || a.box.getY() < 2.0f || a.box.getBottom() > FdStyle::panelH - 2.0f)
        {
            if (++bad < 6) std::printf ("  %s: text \"%s\" leaves the panel\n", state, a.text.toRawUTF8());
        }
        for (size_t j = i + 1; j < rec.size(); ++j)
            if (rec[j].text.trim().isNotEmpty() && a.box.expanded (0.5f).intersects (rec[j].box) && ! (a.box == rec[j].box && a.text == rec[j].text))
                if (++bad < 12)
                    std::printf ("  %s: \"%s\" (%.1f,%.1f %.1fx%.1f) touches \"%s\" (%.1f,%.1f %.1fx%.1f)\n", state, a.text.toRawUTF8(),
                                 a.box.getX(), a.box.getY(), a.box.getWidth(), a.box.getHeight(), rec[j].text.toRawUTF8(),
                                 rec[j].box.getX(), rec[j].box.getY(), rec[j].box.getWidth(), rec[j].box.getHeight());
    }
    CHECK (bad == 0 && rec.size() > 60, "%s: all %zu texts drawn fit the panel and none touches another (%d problems)", state, rec.size(), bad);
    return (int) rec.size();
}

static void testPanel()
{
    using namespace FdStyle;
    const float tw = titleWidth();
    CHECK (tw > 60.0f && tw <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", tw, titleRight - titleLeft);
    std::printf ("title \"foldathroo\": %.1f of %.0f panel units\n", tw, titleRight - titleLeft);

    for (int z = 0; z < Proc::kNumZooms; ++z)
    {
        Proc proc;
        proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        const float s = Proc::kZooms[z];
        CHECK (ed != nullptr && ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (panelH * s),
               "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        CHECK (img.isValid() && img.getWidth() == ed->getWidth(), "zoom %.0f%%: the panel draws", s * 100.0f);
        int spill = 0, inside = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 1.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn between its ornaments (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
    }

    Proc proc;
    std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
    auto* ed = dynamic_cast<FoldathrooAudioProcessorEditor*> (edBase.get());
    CHECK (ed != nullptr, "the panel opens");
    if (ed == nullptr) return;
    auto& panel = ed->getPanel();

    // No two controls overlap; every control of the list is on the panel
    {
        std::vector<juce::Component*> cs;
        for (auto* c : panel.getChildren()) if (c != &panel.getBackdrop()) cs.push_back (c);
        int overlaps = 0;
        for (size_t i = 0; i < cs.size(); ++i)
            for (size_t j = i + 1; j < cs.size(); ++j)
                if (cs[i]->getBounds().intersects (cs[j]->getBounds()))
                    if (++overlaps < 5) std::printf ("  %s overlaps %s\n", cs[i]->getComponentID().toRawUTF8(), cs[j]->getComponentID().toRawUTF8());
        CHECK (overlaps == 0 && cs.size() == FdParams::kNumControls + 2, "no two of the %zu controls overlap (%d overlaps)", cs.size(), overlaps);
        int outside = 0;
        for (auto* c : cs) if (! juce::Rectangle<int> (0, 0, panelW, panelH).contains (c->getBounds())) ++outside;
        CHECK (outside == 0, "every control is inside the panel");
        int missing = 0;
        for (auto* p : allParams (proc)) if (findById (panel, p->paramID) == nullptr && ++missing < 5) std::printf ("  %s is not on the panel\n", p->paramID.toRawUTF8());
        CHECK (missing == 0, "every control of the list is on the panel (%d missing)", missing);
    }

    using namespace FdParams;
    auto live = [&] (const char* id) { auto* c = findById (panel, id); return c != nullptr && c->isEnabled(); };
    auto countLive = [&] (std::initializer_list<const char*> ids) { int n = 0; for (auto* id : ids) n += live (id) ? 1 : 0; return n; };
    auto set = [&] (const char* id, float v) { setReal (param (proc, id), v); };
    // First load: the controls that do something are live; those that do nothing now are dimmed
    {
        const int l = countLive ({ inSource, gain, drive, fold, shape, foldMod, biasSets, bias, outside, biasMod, strikeBy, burst,
                                   strikeDecay, strikeOpens, velocity, strike, level, mix, limit, quality, "zoom", "preset" });
        CHECK (l == 22, "first load: every control that does something is live (%d of 22)", l);
        const int d = countLive ({ drivePlace, foldModAmount, biasModAmount, spacing, threshold, lfoRate, lfoShape, lfoSync,
                                   followListen, followSense, followAttack, followRelease });
        CHECK (d == 0, "first load: Drive's Place, the mod Amounts, Spacing, Threshold, the LFO and the Follower are dimmed (%d live)", d);
        set (drive, 1.0f); set (foldMod, (float) fd::FoldModLfo); set (burst, 3.0f); set (strikeBy, (float) fd::StrikeTrackHits);
        panel.refresh();
        CHECK (live (drivePlace) && live (foldModAmount) && live (spacing) && live (threshold) && ! live (velocity)
               && countLive ({ lfoRate, lfoShape, lfoSync }) == 3 && countLive ({ followListen, followSense, followAttack, followRelease }) == 0,
               "Drive lights Place, Fold mod by the LFO lights Amount and the LFO, Burst lights Spacing, hits light Threshold and dim Velocity");
        set (foldMod, (float) fd::FoldModSide); set (biasMod, (float) fd::BiasModFollower);
        panel.refresh();
        CHECK (live (foldModAmount) && live (biasModAmount) && ! live (lfoRate) && countLive ({ followListen, followSense, followAttack, followRelease }) == 4,
               "Bias mod by the Follower lights its Amount and the Follower; the LFO dims again");
        set (biasSets, (float) fd::BiasOutside);
        panel.refresh();
        CHECK (countLive ({ bias, biasMod, biasModAmount, followSense }) == 0 && live (outside) && live (biasSets),
               "the knob set to Outside with no outside sound: the Bias knob and its mod do nothing, and are dimmed");
        set (outside, (float) fd::OutsideSub);
        panel.refresh();
        CHECK (countLive ({ bias, biasMod, biasModAmount, followSense }) == 4, "an outside sound lights them");
        set (foldMod, 0.0f); set (biasMod, 0.0f); set (strikeBy, (float) fd::StrikeLfo);
        panel.refresh();
        CHECK (live (lfoRate) && ! live (threshold) && ! live (velocity) && ! live (foldModAmount), "Strike by LFO lights the LFO");
        // the bias switch: a click on each of its two lamps chooses it
        if (auto* sw = dynamic_cast<FdSegments*> (findById (panel, biasSets)))
        {
            auto click = [&] (float y)
            {
                const juce::Point<float> at (10.0f, y);
                const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                          sw, sw, juce::Time(), at, juce::Time(), 1, false);
                sw->mouseDown (e);
            };
            click (6.0f);
            const float top = realValue (param (proc, biasSets));
            click ((float) sw->getHeight() - 6.0f);
            CHECK (top < 0.5f && realValue (param (proc, biasSets)) > 0.5f, "clicking the switch's upper lamp chooses Offset, the lower Outside");
        }
        // every menu entry works: none greyed
        int greyed = 0, entries = 0;
        for (auto* m : panel.getMenus())
            for (int i = 0; i < m->numEntries(); ++i)
            {
                ++entries;
                if (m->isLater (i) || ! m->isItemEnabled (i + 1)) ++greyed;
            }
        CHECK (greyed == 0 && entries > 50, "every menu entry works: none greyed (%d of %d entries)", greyed, entries);
        for (auto* p : allParams (proc)) p->setValueNotifyingHost (p->getDefaultValue());
        panel.refresh();
    }

    // The Fold fader's cap sits on its scale: the middle of the cap at the slot's ends and half way
    if (auto* f = dynamic_cast<FdFader*> (findById (panel, fold)))
    {
        double worst = 0.0;
        for (double v : { 0.0, 0.5, 1.0 }) worst = std::max (worst, std::fabs ((double) f->getY() + f->getPositionOfValue (v) - (414.0 - 102.0 * v)));
        CHECK (worst < 0.6, "the Fold fader's cap sits on its scale (%.2f units off)", worst);
    }
    else CHECK (false, "the Fold fader is on the panel");

    // The live pictures show the sound: how far a tone swings over the fold curve, the waves in and out, silence flat
    {
        Runner r (48000.0);
        std::unique_ptr<juce::AudioProcessorEditor> e2 (r.proc.createEditor());
        auto& p2 = dynamic_cast<FoldathrooAudioProcessorEditor*> (e2.get())->getPanel();
        p2.refresh();
        const auto quiet = p2.getLive();
        r.run (0.5, tone (48000.0, 200.0, 0.355f));
        p2.refresh();
        const auto on = p2.getLive();
        const double want = fd::foldGain (0.84) * 0.355 / fd::kRef;
        CHECK (quiet.inPeak < 1e-6f && quiet.outPeak < 1e-6f && quiet.xMax < 1e-6f, "the live pictures are flat in silence");
        CHECK (std::fabs (on.xMax / want - 1.0) < 0.03 && std::fabs (on.xMin / want + 1.0) < 0.03 && std::fabs (on.inPeak - 0.355f) < 0.01f && on.outPeak > 0.1f,
               "the fold curve's bright part is the swing the engine folds (%.2f .. %.2f folds, expected %.2f), the waves are the sound's (in %.3f, out %.3f)",
               on.xMin, on.xMax, want, on.inPeak, on.outPeak);
    }

    // The fixed artwork is stored as a picture
    CHECK (panel.getBackdrop().getCachedComponentImage() != nullptr, "the panel's fixed artwork is stored as a picture");

    // Every knob's value text fits its room over the whole range
    {
        int tooWide = 0;
        float widest = 0.0f;
        for (const auto& k : FoldathrooPanel::knobInfo())
        {
            if (k.room <= 0.0f) continue;
            auto* p = param (proc, k.id);
            juce::StringArray texts;
            for (int i = 0; i <= 200; ++i) texts.add (p->getText ((float) i / 200.0f, 100));
            const juce::String id (k.id);
            if (id == lfoRate) for (const char* d : fd::kDivisionNames) texts.add (d);
            for (const auto& t : texts)
            {
                const bool big = k.r > 20.0f && ! k.valueRight;
                const float tw2 = textWidth (t, big ? 10.0f : 9.5f, false, big ? 0.6f : 0.4f);
                widest = std::max (widest, tw2 / k.room);
                if (tw2 > k.room && ++tooWide < 5) std::printf ("  %s: \"%s\" is %.1f wide, room %.0f\n", k.id, t.toRawUTF8(), tw2, k.room);
            }
        }
        CHECK (tooWide == 0, "every knob's value fits its room over its whole range (%d too wide; fullest %.0f%%)", tooWide, widest * 100.0f);
        int uncovered = 0;
        for (const auto& k : FoldathrooPanel::knobInfo())
        {
            if (k.room <= 0.0f) continue;
            const bool big = k.r > 20.0f && ! k.valueRight;
            const auto f = font (big ? 10.0f : 9.5f, false, big ? 0.6f : 0.4f);
            juce::Rectangle<float> box;
            if (k.valueRight) box = { k.x + k.r + 8.0f, k.y + 4.0f - f.getAscent(), k.room, f.getHeight() };
            else
            {
                const float y = big ? k.y + k.r + 33.0f : k.y + k.r + 27.0f;
                box = { k.x - k.room * 0.5f, y - f.getAscent(), k.room, f.getHeight() };
            }
            if (! FoldathrooPanel::valueArea (k).toFloat().contains (box) && ++uncovered < 5) std::printf ("  %s: its value's area does not hold it\n", k.id);
        }
        CHECK (uncovered == 0, "every knob's value is redrawn (when it changes) over all of its room (%d not)", uncovered);
        float faderWidest = 0.0f;
        for (int i = 0; i <= 200; ++i) faderWidest = std::max (faderWidest, textWidth (foldText ((float) i / 200.0f), 10.0f, false, 0.6f));
        CHECK (faderWidest + 4.0f < (float) FoldathrooPanel::faderValueArea().getWidth(), "the Fold fader's value fits its area (%.1f)", faderWidest);
    }
    // Every menu entry fits its pill
    {
        int tooWide = 0, entries = 0;
        for (auto* m : panel.getMenus())
            for (int i = 0; i < m->numEntries(); ++i)
            {
                ++entries;
                const float tw2 = widthOf (m->shownTextFor (i), m->menuFont());
                if (tw2 > m->textRoom() && ++tooWide < 12)
                    std::printf ("  menu %s: \"%s\" is %.1f wide, room %.1f\n", m->getComponentID().toRawUTF8(), m->shownTextFor (i).toRawUTF8(),
                                 tw2, m->textRoom());
            }
        CHECK (tooWide == 0, "all %d menu entries fit their pills (%d too wide)", entries, tooWide);
    }

    // Every text drawn fits and touches no other: first load, and busy states
    {
        Proc fresh;
        const int n = checkTexts (fresh, "first load");
        std::printf ("panel texts: %d drawn at first load, none touching\n", n);
    }
    {
        Runner r (48000.0, 2, 2, true);
        auto put = [&] (const char* id, float v) { setReal (param (r.proc, id), v); };
        put (inSource, (float) fd::InNoteTri); put (gain, 1.0f); put (drive, 1.0f); put (drivePlace, 1.0f); put (fold, 1.0f); put (shape, 0.0f);
        put (foldMod, (float) fd::FoldModFollower); put (foldModAmount, -1.0f); put (bias, -1.0f); put (outside, (float) fd::OutsideSide);
        put (biasMod, (float) fd::BiasModLfo); put (biasModAmount, -1.0f); put (strikeBy, (float) fd::StrikeNotesOrHits); put (burst, 7.0f);
        put (spacing, 0.15f); put (strikeDecay, 1.0f); put (threshold, -60.0f); put (lfoSync, 1.0f); put (lfoRate, 0.43f); put (lfoShape, 6.0f);
        put (followSense, 0.0f); put (followAttack, 1.0f); put (followRelease, 1.0f); put (level, 0.0f);
        r.run (0.3, noiseIn (2, 0.5f), 512, [] (long s, juce::MidiBuffer& m, int) { if (s == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 0); });
        checkTexts (r.proc, "everything on, Drive after the fold, long values");
        put (drivePlace, 0.0f); put (biasSets, 1.0f); put (outside, 0.0f); put (foldMod, 0.0f); put (fold, 0.0f); put (level, 1.0f); put (spacing, 0.25f);
        r.run (0.2, noiseIn (2, 0.5f));
        checkTexts (r.proc, "the Bias knob idle, fader down, Drive before the fold");
    }

    // every preset's panel (its lines in the Presets section, its controls lit or dimmed), with notes playing
    {
        int ok = 0;
        for (int i = 0; i < fd::presets::kNumPresets; ++i)
        {
            Runner r (48000.0);
            r.proc.setCurrentProgram (i);
            r.run (0.3, noiseIn (4, 0.4f), 512, [] (long s, juce::MidiBuffer& m, int) { if (s == 0) m.addEvent (juce::MidiMessage::noteOn (1, 45, (juce::uint8) 110), 0); });
            const int before = failures;
            checkTexts (r.proc, (juce::String ("preset ") + fd::presets::kInfo[i].name).toRawUTF8());
            const auto f = FdStyle::font (10.0f, false, 0.4f);
            const auto& info = fd::presets::kInfo[i];
            for (const char* line : { info.line1, info.line2, info.line3 })
                CHECK (706.0f + FdStyle::widthOf (juce::String (juce::CharPointer_UTF8 (line)), f) < 938.0f, "preset %s: its line \"%s\" fits the Presets frame", info.name, line);
            if (failures == before) ++ok;
        }
        CHECK (ok == fd::presets::kNumPresets, "every preset's panel draws cleanly (%d of %d)", ok, fd::presets::kNumPresets);
    }

    // Zoom menu
    auto& zoom = panel.getZoomMenu();
    CHECK (zoom.getNumItems() == 5 && zoom.shownText() == "100%", "Zoom menu: %d entries, shows %s", zoom.getNumItems(), zoom.shownText().toRawUTF8());
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());
}

// ------------------------------------------------------------------------------------------------ presets

static void testPresets()
{
    using namespace FdParams;
    Proc proc;
    CHECK (proc.getNumPrograms() == 13 && proc.getNumPrograms() == fd::presets::kNumPresets && proc.getProgramName (0) == "Init",
           "Logic's preset list: %d presets, Init first", proc.getNumPrograms());
    {
        // Logic's list and the panel's are the same, in the same order
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* panelMenu = dynamic_cast<FdMenu*> (findById (*ed, "preset"));
        int same = 0;
        for (int i = 0; panelMenu != nullptr && i < proc.getNumPrograms(); ++i)
            if (panelMenu->getItemText (i) == proc.getProgramName (i)) ++same;
        CHECK (panelMenu != nullptr && same == proc.getNumPrograms() && panelMenu->getNumItems() == proc.getNumPrograms(),
               "the panel's preset menu lists Logic's presets (%d of %d the same)", same, proc.getNumPrograms());
        // every preset sets every control as written (from random settings), keeps Quality, and comes back after saving
        int kept = 0;
        for (int i = 0; i < proc.getNumPrograms(); ++i)
        {
            Proc x, y, z;
            std::mt19937 g (100u + (unsigned) i);
            for (auto* p : allParams (x)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
            setReal (param (x, quality), 2.0f);
            setReal (param (z, quality), 2.0f);
            x.setCurrentProgram (i);
            z.setCurrentProgram (i);                        // from the first load: must land on the same settings
            juce::MemoryBlock block;
            x.getStateInformation (block);
            y.setStateInformation (block.getData(), (int) block.getSize());
            const int before = failures;
            compareAll (z, x, fd::presets::kInfo[i].name);
            compareAll (x, y, fd::presets::kInfo[i].name);
            if (failures == before && x.readParams().quality == 2 && y.getCurrentProgram() == i) ++kept;
        }
        CHECK (kept == proc.getNumPrograms(), "every preset sets all its controls, keeps Quality, and is saved with the project (%d of %d)", kept, proc.getNumPrograms());
    }
    Proc a, d;
    setReal (param (a, fold), 0.2f);
    a.setCurrentProgram (0);
    compareAll (d, a, "Init against the first load");
}

// ------------------------------------------------------------------------------------------------ Logic's tempo

static void testTransport()
{
    // Sixteenth Strikes (the LFO strikes on every sixteenth) with a play head like Logic's: at 120 bpm every 0.125 s, at
    // 90 bpm every 0.1667 s; and Burst Generator: five strikes, a sixteenth triplet apart, whatever the tempo
    for (const double bpm : { 120.0, 90.0 })
    {
        for (int preset : { 9, 4 })
        {
            Runner r (48000.0);
            FakePlayHead head;
            head.info.setBpm (bpm);
            head.info.setIsPlaying (true);
            head.info.setPpqPosition (0.0);
            r.proc.setPlayHead (&head);
            r.proc.setCurrentProgram (preset);
            std::vector<int> counts;
            r.run (1.9, tone (48000.0, 200.0, 0.3f), 480, [&] (long s, juce::MidiBuffer& m, int) { if (preset == 4 && s == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); },
                   false, [&] (long done) { counts.push_back (r.proc.getEngine().strikeCount()); head.info.setPpqPosition ((double) done / 48000.0 * bpm / 60.0); });
            const int got = r.proc.getEngine().strikeCount();
            if (preset == 9)
            {
                const int want = (int) std::floor (1.9 / (15.0 / bpm) - 0.01);
                CHECK (got == want, "Logic's tempo reaches the synced LFO: Sixteenth Strikes at %.0f bpm strikes %d times in 1.9 s (%d)", bpm, got, want);
                std::printf ("transport: Sixteenth Strikes strikes %d times at %.0f bpm in 1.9 s\n", got, bpm);
            }
            else
            {
                size_t fifth = 0;
                while (fifth < counts.size() && counts[fifth] < 5) ++fifth;
                const double at = (double) fifth * 0.01, want = 4.0 * (60.0 / bpm) / 6.0;
                CHECK (got == 5 && std::fabs (at - want) < 0.021, "Burst Generator at %.0f bpm: %d strikes, the fifth after %.2f s (%.2f)", bpm, got, at, want);
            }
            r.proc.setPlayHead (nullptr);
        }
    }
}

// ------------------------------------------------------------------------------------------------ drawing cost

static void testDrawingCost()
{
    Runner r (48000.0);
    setReal (param (r.proc, FdParams::drive), 1.0f);
    setReal (param (r.proc, FdParams::foldMod), (float) fd::FoldModFollower);
    r.run (2.0, noiseIn (4, 0.4f));
    for (int z : { 1, 4 })
    {
        r.proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> edBase (r.proc.createEditor());
        auto* ed = dynamic_cast<FoldathrooAudioProcessorEditor*> (edBase.get());
        if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
        const float s = Proc::kZooms[z];
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> liveR;
        for (const auto& a : FoldathrooPanel::liveAreas())
            liveR.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (liveR);
                ed->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = ed->getPanel().getBackdrop();
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        std::printf ("drawing at zoom %.0f%%: live update %.2f ms, whole panel every time %.2f ms\n", s * 100.0f, tick, whole);
        CHECK (tick < 0.6 * whole, "zoom %.0f%%: the live update (%.2f ms) is much lighter than drawing the whole panel (%.2f ms)", s * 100.0f, tick, whole);
        CHECK (tick < 8.0, "zoom %.0f%%: the live update takes %.2f ms (limit 8 ms; 30 updates a second)", s * 100.0f, tick);
    }
}

// ------------------------------------------------------------------------------------------------ 6. automation, 7. CPU

static void testAutomation()
{
    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        Runner r (sr, 2, 2, true);
        std::mt19937 g (77u + (unsigned) sr);
        auto ps = allParams (r.proc);
        r.run (20.0, [sr] (long i, float& l, float& rr, float& sl, float& s2)
        {
            l = 0.5f * (float) std::sin (2.0 * kPi * 110.0 * i / sr); rr = 0.5f * (float) std::sin (2.0 * kPi * 147.0 * i / sr);
            sl = s2 = 0.4f * (float) std::sin (2.0 * kPi * 60.0 * i / sr);
        }, 512, [&] (long start, juce::MidiBuffer& m, int len)
        {
            if (start % 3 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 30 + (int) (start % 60), (juce::uint8) 90), len / 3);
            if (start % 5 == 0) m.addEvent (juce::MidiMessage::noteOff (1, 30 + (int) (start % 60)), len / 2);
        }, false, [&] (long)
        {
            for (auto* p : ps)
                if (std::uniform_int_distribution<int> (0, 7) (g) == 0)
                    p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        });
        // Bounded: 32 (+30 dBFS): the dry side with +12 dB of Level and Limit off; the check is that nothing grows without end.
        double mx;
        CHECK (r.finite (32.0, mx), "heavy automation of every control and notes for 20 s at %.0f Hz: finite and bounded (max %.2f)", sr, mx);
        std::printf ("heavy automation, every control, %.0f Hz: max output %.2f\n", sr, mx);
    }
}

static void testCpu()
{
    Runner r (48000.0);
    setReal (param (r.proc, FdParams::drive), 1.0f);
    const auto t0 = std::chrono::steady_clock::now();
    r.run (10.0, noiseIn (1, 0.5f));
    const double pct = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 10.0 * 100.0;
    std::printf ("plugin cpu, 4x, Drive on, 48 kHz stereo, 512 block: %.2f%% of one core (includes this test's own bookkeeping)\n", pct);
    CHECK (pct < 20.0, "plugin CPU %.2f%%", pct);
}

// ------------------------------------------------------------------------------------------------ pictures of the panel

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (Proc& proc, const char* name)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        if (auto* e = dynamic_cast<FoldathrooAudioProcessorEditor*> (editor.get())) e->getPanel().refresh();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile (name));
        out.setPosition (0);
        out.truncate();
        png.writeImageToStream (image, out);
    };
    using namespace FdParams;
    {
        Proc p;
        shoot (p, "panel-first-load-100.png");
    }
    const auto playing = tone (48000.0, 98.0, 0.355f);
    auto noteAt = [] (long when, int key) { return [=] (long s, juce::MidiBuffer& m, int len) { if (when >= s && when < s + len) m.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) 120), (int) (when - s)); }; };
    {
        Runner r (48000.0);
        r.run (1.0, playing);
        shoot (r.proc, "panel-playing-100.png");
        r.proc.setZoom (0); shoot (r.proc, "panel-zoom-75.png");
        r.proc.setZoom (4); shoot (r.proc, "panel-zoom-200.png");
        r.proc.setZoom (1);
    }
    {
        Runner r (48000.0);
        setReal (param (r.proc, drive), 1.0f);
        setReal (param (r.proc, drivePlace), 1.0f);
        setReal (param (r.proc, shape), (float) fd::ShSoft);
        setReal (param (r.proc, bias), 0.4f);
        r.run (1.0, playing);
        shoot (r.proc, "panel-drive-on-output-bias-100.png");
    }
    {
        Runner r (48000.0, 2, 2, true);
        FakePlayHead head;
        head.info.setBpm (120.0);
        head.info.setIsPlaying (true);
        r.proc.setPlayHead (&head);
        r.proc.setCurrentProgram (3);                    // Summed Wavefolder, with everything else lit
        setReal (param (r.proc, foldMod), (float) fd::FoldModLfo);
        setReal (param (r.proc, biasMod), (float) fd::BiasModFollower);
        setReal (param (r.proc, lfoSync), 1.0f);
        setReal (param (r.proc, strikeBy), (float) fd::StrikeNotesOrHits);
        setReal (param (r.proc, burst), 3.0f);
        r.run (1.3, [] (long i, float& l, float& rr, float& sl, float& s2)
        {
            l = rr = 0.3f * (float) std::sin (2.0 * kPi * 98.0 * i / 48000.0);
            sl = s2 = 0.3f * (float) std::sin (2.0 * kPi * 147.0 * i / 48000.0);
        }, 512, noteAt (62200, 60), false, [&] (long done) { head.info.setPpqPosition ((double) done / 48000.0 * 2.0); });
        shoot (r.proc, "panel-everything-lit-100.png");
        r.proc.setPlayHead (nullptr);
    }
    for (int i : { 2, 9 })                               // West Coast Bongo just struck; Sixteenth Strikes
    {
        Runner r (48000.0);
        r.proc.setCurrentProgram (i);
        r.run (1.0, playing, 512, noteAt (46800, 57));
        shoot (r.proc, i == 2 ? "panel-preset-west-coast-bongo-struck-100.png" : "panel-preset-sixteenth-strikes-100.png");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    bool writeGolden = false;
    juce::File goldenDir (FOLDATHROO_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--write-golden") writeGolden = true;
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File (argv[i + 1])); return 0; }
    }

    {
        Proc proc;
        testControlList (proc, goldenDir, writeGolden);
    }
    if (writeGolden) return 0;

    testSavedProjects (goldenDir);
    testDefaults();
    testHosting();
    testPanel();
    testDrawingCost();
    testAutomation();
    testPresets();
    testTransport();
    testCpu();

    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
