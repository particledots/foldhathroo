// foldathroo engine: a stereo wavefolder with a symmetry bias, an outside sound, an overdrive and a strike, inspired by
// the Instruō athrú (not a copy, not affiliated). Plain C++17, no plugin code.
//
// The plugin wrapper hands it the settings (Params), the MIDI notes and the audio; the engine hands stereo audio back.
// Everything that bends the sound runs at 2x, 4x (the default) or 8x the project's sample rate (the Quality menu; halved
// at 88.2 / 96 kHz and quartered at 176.4 / 192 kHz, never below 1x) and is brought back down with a steep filter.
//
// Signal flow (left and right are folded separately with the same settings):
//   in       the track, the side chain or the note oscillator x Gain
//   drive    (Drive on, Place Input) a tanh overdrive
//   fader    x the fold level: an exponential level control. Its position is the Fold fader + Fold mod + the Strike
//            envelope, added together first, as the module adds its CV to its fader.
//   bias     + the Bias offset (an offset of one whole fold at the knob's ends) + the outside sound
//   fold     one of four shapes (Nonlinear.h); the constant part the offset makes is taken away (silence in, silence out)
//   drive    (Drive on, Place Output) a tanh overdrive over the folded sound
//   out      the loudness make-up (Makeup.h) -> a DC blocker (5 Hz) -> Level -> Mix with the dry input -> Limit
//
// Modulation (project rate): one LFO (free or synced to Logic's tempo and bar), the Follower (an envelope follower), and the
// Strike envelope (1 ms up, then a decay), struck by notes, hits in the track or side chain, the LFO or the button, with
// Burst repeating each strike. The side chain can also move the fold level at audio rate.

#pragma once
#include "Makeup.h"
#include "Nonlinear.h"
#include "Params.h"
#include "Resampling.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace fd
{
    class Engine
    {
    public:
        static constexpr int kMaxFactor = 8;
        static constexpr int kNumQualities = 3;
        static int factorFor (int quality, double sampleRate)
        {
            const int base = quality <= 0 ? 2 : (quality >= 2 ? 8 : 4);
            const int div = sampleRate >= 176000.0 ? 4 : (sampleRate >= 88000.0 ? 2 : 1);
            return base / div < 1 ? 1 : base / div;
        }
        static constexpr double kQualityFade = 0.004;   // seconds: fade out, and back in, when Quality changes
        static constexpr double kSidechainHold = 2.0;   // seconds of track silence before the side chain takes over

        Engine();

        void prepare (double sampleRate, int maxBlockSize);
        void reset();

        // Audio thread only (the wrapper calls these from its processBlock, in time order).
        void setParams (const Params& p) { params = p; }
        void noteOn (int note, float velocity);
        void noteOff (int note);
        void allNotesOff();
        // Logic's tempo and song position, once per block before process(). ppq < 0: unknown.
        void setTransport (double bpm, bool playing, double ppq);

        // inL / inR: the track (inR may be nullptr: mono). sideL / sideR: Logic's side chain (either may be nullptr).
        // outL / outR: numSamples each. Never writes to the inputs.
        void process (const float* inL, const float* inR, const float* sideL, const float* sideR, float* outL, float* outR,
                      int numSamples);

        int latencySamples() const { return latencyAll; }
        int oversamplingFactor() const { return fac; }

        // For the panel (any thread).
        int strikeCount() const       { return strikes.load (std::memory_order_relaxed); }
        float strikeNow() const       { return shownStrike.load (std::memory_order_relaxed); }   // 0 .. 1
        float lfoNow() const          { return shownLfo.load (std::memory_order_relaxed); }      // -1 .. 1
        float followNow() const       { return shownFollow.load (std::memory_order_relaxed); }   // 0 .. 1
        float foldNow() const         { return shownFold.load (std::memory_order_relaxed); }     // the fader with everything added
        float inPeak() const          { return inMeter.load (std::memory_order_relaxed); }       // after Gain
        float outPeak (int sd) const  { return outMeter[std::clamp (sd, 0, 1)].load (std::memory_order_relaxed); }
        bool sidechainFeeding() const { return scFeeding.load (std::memory_order_relaxed); }

        // The live pictures: the last samples of the input (before Gain), of what goes into the folder (in folds: 1 = the
        // first turning point) and of the output's folded sound, of the louder side, lined up in time. Copies 'n' (up to
        // kScopeMax) samples, oldest first.
        static constexpr int kScopeLen = 8192, kScopeMax = 6000;
        void readScope (float* in, float* x, float* out, int n) const;
        double sampleRate() const { return shownRate.load (std::memory_order_relaxed); }

    private:
        struct Ramp      // linear move towards a target, used for every switch so none of them clicks
        {
            float v = 0.0f;
            void to (float target, float step) { v = v < target ? std::min (target, v + step) : std::max (target, v - step); }
        };
        // A menu's choice, cross-faded (20 ms) when it changes.
        struct Slot
        {
            int cur = 0, prev = 0;
            float w = 1.0f;                       // 0 .. 1: from prev to cur
            void want (int s, float step)
            {
                if (s != cur && w >= 1.0f) { prev = cur; w = 0.0f; cur = s; }      // one change at a time
                else if (w < 1.0f) w = std::min (1.0f, w + step);
            }
            float weight (int s) const { return (cur == s ? w : 0.0f) + (w < 1.0f && prev == s ? 1.0f - w : 0.0f); }
        };
        struct Lfo
        {
            double phase = 0.0;
            float r0 = 0.0f, r1 = 0.0f;           // the random shapes' last and next values
            unsigned seed = 1u;
            float s1 = 0.0f, s2 = 0.0f;           // the band-limiting smoother
            float raw (int shape) const;
            float random();
        };

        void setQuality (int q);
        void schedule (float strike, double delay = 0.0);
        void strikeAt (float strength);           // now: starts the envelope and the burst

        Params params;
        double sr = 48000.0, osRate = 192000.0;
        int fac = 4;

        // smoothed controls (project rate)
        float gain = 1.0f, fold = 0.84f, foldAmt = 0.0f, bias = 0.0f, biasAmt = 0.0f, opens = 1.0f, level = 1.0f, mix = 1.0f;
        float smoothKnob = 0.05f, rampStep = 0.01f;
        Ramp side, driveOn, drivePlace, biasSets, limitOn;
        Slot inSlot, shapeSlot, foldModSlot, biasModSlot, outsideSlot;

        nl::Adaa1<nl::Tanh> drvIn[2], drvOut[2];
        nl::Adaa1<nl::Fold> folder[2][nl::kNumShapes];
        nl::Adaa1<nl::Knee> lim[2];
        double dcState[2] = {}, dcCoef = 0.001;
        double prevGain = 1.0, prevLevelIn = 1.0, prevPos = 0.84, prevOffset = 0.0, prevRest = 0.0, prevOutG = 1.0, prevComp = 1.0;

        // strikes
        struct Event { long long due; float strike; };
        static constexpr int kMaxEvents = 1024;
        Event events[kMaxEvents] {};
        int evHead = 0, evCount = 0;
        long long clock = 0;
        int trigDelay = 0;
        bool lastStrikeParam = false;
        float env = 0.0f, envTarget = 0.0f, envStep = 0.02f, envMul = 0.999f;
        bool envRising = false;
        int burstLeft = 0;
        double burstWait = 0.0;
        float burstStrength = 0.0f;
        float hitFollow = 0.0f, hitAtt = 0.1f, hitRel = 0.01f;
        bool hitGate = false;
        int hitHold = 0, hitHoldSamples = 1200;

        // the Follower
        float follower = 0.0f;

        // Quality
        static constexpr int kNumSignals = 3;     // the main sound (before Gain: also the dry sound), the outside sound, the side chain as Fold mod
        Upsampler up[kNumQualities][kNumSignals][2];
        Decimator dec[kNumQualities][2];
        int qActive = 1, qPhase = 0, qWait = 0;
        float qGain = 1.0f, qStep = 0.01f;
        int latencyAll = 0;
        int extraDelay[kNumQualities] = {};
        static constexpr int kDelayLen = 64;
        float delL[kDelayLen] = {}, delR[kDelayLen] = {};
        int delPos = 0;
        int scHold = 0, trackHold = 0, holdSamples = 96000;

        // notes: the note oscillator and the sub sine (per oversampled sample)
        int noteStack[128] = {};
        int stackSize = 0;
        int noteNow = 60;
        double oscPhase = 0.0, subPhase = 0.0;

        // the LFO
        Lfo lfo;
        float lfoOut = 0.0f, lfoSmooth = 0.1f;
        double bpm = 120.0, ppqNow = -1.0;
        bool hostPlaying = false, transportNew = false;

        // for the panel
        std::atomic<float> shownStrike { 0.0f }, shownLfo { 0.0f }, shownFollow { 0.0f }, shownFold { 0.84f }, inMeter { 0.0f }, outMeter[2];
        std::atomic<bool> scFeeding { false };
        std::atomic<int> strikes { 0 };
        std::atomic<double> shownRate { 48000.0 };
        std::atomic<float> scopeIn[kScopeLen], scopeX[kScopeLen], scopeOut[kScopeLen];
        std::atomic<unsigned> scopePos { 0 };
        std::atomic<int> scopeInLate { 0 }, scopeXLate { 0 };
        int scopeSide = 0;
    };
} // namespace fd
