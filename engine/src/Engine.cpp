#include "foldathroo/Engine.h"

#include <cstring>

namespace fd
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;
    inline float onePoleCoef (double seconds, double rate) { return (float) (1.0 - std::exp (-1.0 / (seconds * rate))); }
    inline double dbToGain (double db) { return std::exp (0.11512925464970229 * db); }
}

Engine::Engine()
{
    for (auto& m : outMeter) m.store (0.0f);
    for (int i = 0; i < kScopeLen; ++i) { scopeIn[i].store (0.0f); scopeX[i].store (0.0f); scopeOut[i].store (0.0f); }
    for (auto& ch : folder) for (int s = 0; s < nl::kNumShapes; ++s) ch[s].fn.shape = s;
}

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    shownRate.store (sr);
    // Every Quality's filters are made now (never on the audio thread), and the latency is made the same for all three.
    latencyAll = 0;
    int own[kNumQualities] = {};
    for (int q = 0; q < kNumQualities; ++q)
    {
        const int f = factorFor (q, sr);
        for (auto& sig : up[q]) for (auto& u : sig) u.prepare (sr, f);
        for (auto& d : dec[q]) d.prepare (sr, f);
        own[q] = (int) std::lround (up[q][0][0].latency() + dec[q][0].latency() - (double) (f - 1) / f);
        latencyAll = std::max (latencyAll, own[q]);
    }
    for (int q = 0; q < kNumQualities; ++q) extraDelay[q] = std::min (kDelayLen - 1, latencyAll - own[q]);
    qStep = (float) (1.0 / (kQualityFade * sr));

    smoothKnob  = onePoleCoef (0.010, sr);
    rampStep    = (float) (1.0 / (0.020 * sr));     // switches and menus cross-fade over 20 ms
    hitAtt      = onePoleCoef (0.001, sr);          // hits: 1 ms attack, 60 ms release
    hitRel      = onePoleCoef (0.060, sr);
    hitHoldSamples = (int) (0.025 * sr);            // at most one hit every 25 ms
    holdSamples = (int) (kSidechainHold * sr);
    lfoSmooth   = onePoleCoef (0.001, sr);          // two of these: the LFO's band limit (about 160 Hz)
    envStep     = (float) (1.0 / (0.001 * sr));     // the Strike envelope rises in 1 ms
    reset();
}

void Engine::reset()
{
    for (auto& set : up) for (auto& sig : set) for (auto& u : sig) u.reset();
    for (auto& set : dec) for (auto& d : set) d.reset();
    setQuality (std::clamp (params.quality, 0, kNumQualities - 1));
    qPhase = 0; qGain = 1.0f; qWait = 0;
    std::fill (std::begin (delL), std::end (delL), 0.0f);
    std::fill (std::begin (delR), std::end (delR), 0.0f);
    delPos = 0;

    const Params& P = params;
    gain = (float) dbToGain (gainDb (P.gain));
    fold = std::clamp (P.fold, 0.0f, 1.0f);
    foldAmt = std::clamp (P.foldModAmount, -1.0f, 1.0f);
    bias = std::clamp (P.bias, -1.0f, 1.0f);
    biasAmt = std::clamp (P.biasModAmount, -1.0f, 1.0f);
    opens = std::clamp (P.strikeOpens, 0.0f, 1.0f);
    level = levelGain (P.level);
    mix = std::clamp (P.mix, 0.0f, 1.0f);
    side.v = 0.0f;
    driveOn.v = P.drive ? 1.0f : 0.0f;
    drivePlace.v = P.drivePlace == DriveOutput ? 1.0f : 0.0f;
    biasSets.v = P.biasSets == BiasOutside ? 1.0f : 0.0f;
    limitOn.v = P.limit ? 1.0f : 0.0f;
    auto start = [] (Slot& s, int v) { s = Slot(); s.cur = s.prev = v; };
    start (inSlot, std::clamp (P.inSource, 0, kNumInSources - 1));
    start (shapeSlot, std::clamp (P.shape, 0, nl::kNumShapes - 1));
    start (foldModSlot, std::clamp (P.foldMod, 0, kNumFoldMods - 1));
    start (biasModSlot, std::clamp (P.biasMod, 0, kNumBiasMods - 1));
    start (outsideSlot, std::clamp (P.outside, 0, kNumOutsides - 1));
    for (int c = 0; c < 2; ++c)
    {
        drvIn[c].unprime(); drvOut[c].unprime(); lim[c].unprime();
        for (auto& f : folder[c]) f.unprime();
        dcState[c] = 0.0;
    }
    prevGain = gain;
    prevPos = fold;
    prevLevelIn = foldGain (fold);
    nl::Fold fn; fn.shape = shapeSlot.cur;
    prevOffset = (1.0 - biasSets.v) * bias;
    prevRest = fn.f (prevOffset);
    prevOutG = P.biasSets == BiasOutside ? bias : 1.0;
    prevComp = dbToGain (-makeupDb (shapeSlot.cur, P.drive ? (P.drivePlace == DriveOutput ? 2 : 1) : 0, fold));

    evHead = evCount = 0;
    clock = 0;
    lastStrikeParam = P.strike;
    env = envTarget = 0.0f;
    envRising = false;
    burstLeft = 0;
    hitFollow = 0.0f;
    hitGate = false;
    hitHold = 0;
    follower = 0.0f;
    scHold = trackHold = 0;
    oscPhase = subPhase = 0.0;
    lfo.phase = 0.0;
    lfo.seed = 0x9E3779B9u;
    lfo.r0 = lfo.random();
    lfo.r1 = lfo.random();
    lfo.s1 = lfo.s2 = lfoOut = lfo.raw (std::clamp (P.lfoShape, 0, kNumLfoShapes - 1));
    scFeeding.store (false);
    shownFold.store (fold);
    shownStrike.store (0.0f);
    shownLfo.store (lfoOut);
    shownFollow.store (0.0f);
}

float Engine::Lfo::random()
{
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return (float) ((double) seed / 4294967295.0 * 2.0 - 1.0);
}

// The shapes before band-limiting (from Resona 0-47). Each cycle starts where the square rises.
float Engine::Lfo::raw (int shape) const
{
    const float p = (float) phase;
    switch (shape)
    {
        case LfoTriangle:     return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
        case LfoSawUp:        return 2.0f * p - 1.0f;
        case LfoSawDown:      return 1.0f - 2.0f * p;
        case LfoSquare:       return p < 0.5f ? 1.0f : -1.0f;
        case LfoRandomSteps:  return r1;
        case LfoRandomSmooth: return r0 + (r1 - r0) * (0.5f - 0.5f * (float) std::cos (kPi * (double) p));
        default:              return (float) std::sin (2.0 * kPi * phase);
    }
}

void Engine::setQuality (int q)
{
    qActive = q;
    fac = factorFor (q, sr);
    osRate = sr * fac;
    dcCoef = 1.0 - std::exp (-2.0 * kPi * 5.0 / osRate);
    trigDelay = std::clamp ((int) std::lround (up[q][0][0].latency()), 0, 250);
    for (auto& d : dec[q]) d.reset();
    scopeXLate.store (latencyAll - trigDelay);
    scopeInLate.store (latencyAll);
}

// ------------------------------------------------------------------------------------------------ notes and strikes

void Engine::noteOn (int note, float velocity)
{
    note = std::clamp (note, 0, 127);
    for (int i = 0; i < stackSize; ++i)
        if (noteStack[i] == note)
        {
            std::memmove (noteStack + i, noteStack + i + 1, sizeof (int) * (size_t) (stackSize - i - 1));
            --stackSize;
            break;
        }
    if (stackSize < 128) noteStack[stackSize++] = note;
    noteNow = note;                                               // last note wins
    if (params.strikeBy == StrikeNotes || params.strikeBy == StrikeNotesOrHits)
        schedule (params.velocity ? velocityStrike (velocity) : 1.0f);
}

void Engine::noteOff (int note)
{
    for (int i = 0; i < stackSize; ++i)
        if (noteStack[i] == note)
        {
            std::memmove (noteStack + i, noteStack + i + 1, sizeof (int) * (size_t) (stackSize - i - 1));
            --stackSize;
            break;
        }
    // Releasing the sounding note goes back to a note still held; with none held, the pitch stays where it was.
    if (note == noteNow && stackSize > 0) noteNow = noteStack[stackSize - 1];
}

void Engine::allNotesOff() { stackSize = 0; }

// A strike waits until its sound has come through the up-sampling filter, so both land together.
void Engine::schedule (float strike, double delay)
{
    if (evCount == kMaxEvents) { evHead = (evHead + 1) % kMaxEvents; --evCount; }     // (never in practice)
    events[(evHead + evCount) % kMaxEvents] = { clock + trigDelay + (long long) std::lround (delay), strike };
    ++evCount;
}

void Engine::strikeAt (float strength)
{
    envTarget = std::clamp (strength, 0.0f, 1.0f);
    envRising = envTarget > env;                  // it goes up from where it is; a softer strike does not pull it down
    strikes.fetch_add (1, std::memory_order_relaxed);
}

void Engine::setTransport (double tempo, bool playing, double ppq)
{
    bpm = (tempo > 1.0 && tempo < 2000.0) ? tempo : 120.0;
    hostPlaying = playing;
    ppqNow = ppq;
    transportNew = true;
}

// ------------------------------------------------------------------------------------------------ audio

void Engine::process (const float* inL, const float* inR, const float* sideL, const float* sideR, float* outL, float* outR,
                      int numSamples)
{
    const Params& P = params;
    const int wantQ = std::clamp (P.quality, 0, kNumQualities - 1);

    // per block: targets
    const float tGain = (float) dbToGain (gainDb (P.gain));
    const float tFold = std::clamp (P.fold, 0.0f, 1.0f), tFoldAmt = std::clamp (P.foldModAmount, -1.0f, 1.0f);
    const float tBias = std::clamp (P.bias, -1.0f, 1.0f), tBiasAmt = std::clamp (P.biasModAmount, -1.0f, 1.0f);
    const float tOpens = std::clamp (P.strikeOpens, 0.0f, 1.0f);
    const float tLevel = levelGain (P.level), tMix = std::clamp (P.mix, 0.0f, 1.0f);
    const float thrLin = std::pow (10.0f, std::clamp (P.threshold, -60.0f, 0.0f) / 20.0f);
    const bool byTrackHits = P.strikeBy == StrikeTrackHits || P.strikeBy == StrikeNotesOrHits;
    const bool bySideHits = P.strikeBy == StrikeSideHits, byLfo = P.strikeBy == StrikeLfo;
    const int burst = std::clamp (P.burst, 0, kMaxBurst - 1) + 1;
    const double spacing = std::max (16.0, kSpacingBeats[spacingIndex (P.spacing)] * 60.0 / bpm * sr);
    envMul = (float) std::exp (-2.302585092994046 / std::max (1.0, strikeDecayMs (P.strikeDecay) * 0.001 * sr));
    const float follAtt = onePoleCoef (followAttackMs (P.followAttack) * 0.001 / 2.302585, sr);
    const float follRel = onePoleCoef (followReleaseMs (P.followRelease) * 0.001 / 2.302585, sr);
    const float sense = (float) (dbToGain (senseDb (P.followSense)) / kRef);
    const bool listenSide = P.followListen == ListenSide;
    const int lfoShape = std::clamp (P.lfoShape, 0, kNumLfoShapes - 1);
    const double lfoBeats = kDivisionBeats[divisionIndex (P.lfoRate)];
    const double lfoInc = (P.lfoSync ? bpm / 60.0 / lfoBeats : (double) lfoHz (P.lfoRate)) / sr;
    const double noteHz = 440.0 * std::exp2 (((double) noteNow - 69.0) / 12.0);

    bool wrapDue = false;                        // a synced LFO moved on to a new cycle at the block's start
    if (transportNew)
    {
        transportNew = false;
        if (hostPlaying && ppqNow >= 0.0 && P.lfoSync)
        {
            const double ph = ppqNow / lfoBeats - std::floor (ppqNow / lfoBeats);
            if (ph < lfo.phase - 0.5) { lfo.phase = ph; wrapDue = true; }                 // the bar says a new cycle began
            else if (ph > lfo.phase + 0.5) { if (! (lfo.phase < 0.05 && ph > 0.95)) lfo.phase = ph; }   // moved back
            else lfo.phase = ph;                                                          // a small correction
        }
    }

    // the Strike button: a rising edge strikes (at once)
    bool button = P.strike && ! lastStrikeParam;
    lastStrikeParam = P.strike;

    float peakIn = 0.0f, peakOut[2] = {}, sidePeak[2] = {};
    float sig[kNumSignals][2][kMaxFactor];
    float y[2][kMaxFactor];
    unsigned sp = scopePos.load (std::memory_order_relaxed);

    for (int i = 0; i < numSamples; ++i)
    {
        // ---- inputs (project rate)
        const float tl = inL != nullptr ? inL[i] : 0.0f;
        const float tr = inR != nullptr ? inR[i] : tl;
        const float sl = sideL != nullptr ? sideL[i] : 0.0f;
        const float sr_ = sideR != nullptr ? sideR[i] : sl;
        if (std::fabs (sl) + std::fabs (sr_) > 1.0e-6f) scHold = holdSamples; else if (scHold > 0) --scHold;
        if (std::fabs (tl) + std::fabs (tr) > 1.0e-6f) trackHold = holdSamples; else if (trackHold > 0) --trackHold;
        side.to ((scHold > 0 && trackHold == 0 && P.outside != OutsideSide) ? 1.0f : 0.0f, rampStep);
        const float track[2] = { tl + side.v * (sl - tl), tr + side.v * (sr_ - tr) };
        const float scIn[2] = { sl, sr_ };

        inSlot.want (std::clamp (P.inSource, 0, kNumInSources - 1), rampStep);
        shapeSlot.want (std::clamp (P.shape, 0, nl::kNumShapes - 1), rampStep);
        foldModSlot.want (std::clamp (P.foldMod, 0, kNumFoldMods - 1), rampStep);
        biasModSlot.want (std::clamp (P.biasMod, 0, kNumBiasMods - 1), rampStep);
        outsideSlot.want (std::clamp (P.outside, 0, kNumOutsides - 1), rampStep);

        const float wTrack = inSlot.weight (InTrack), wSide = inSlot.weight (InSide);
        const double wSine = inSlot.weight (InNoteSine), wTri = inSlot.weight (InNoteTri);
        const float wOutSide = outsideSlot.weight (OutsideSide);
        const double wSub = outsideSlot.weight (OutsideSub);
        const float wCv = foldModSlot.weight (FoldModSide);
        float src[kNumSignals][2];
        for (int c = 0; c < 2; ++c)
        {
            src[0][c] = wTrack * track[c] + wSide * scIn[c];
            src[1][c] = wOutSide * scIn[c];
        }
        src[2][0] = wCv * 0.5f * (sl + sr_);
        src[2][1] = 0.0f;

        // ---- smoothed controls
        gain += smoothKnob * (tGain - gain);
        fold += smoothKnob * (tFold - fold);
        foldAmt += smoothKnob * (tFoldAmt - foldAmt);
        bias += smoothKnob * (tBias - bias);
        biasAmt += smoothKnob * (tBiasAmt - biasAmt);
        opens += smoothKnob * (tOpens - opens);
        level += smoothKnob * (tLevel - level);
        mix += smoothKnob * (tMix - mix);
        driveOn.to (P.drive ? 1.0f : 0.0f, rampStep);
        drivePlace.to (P.drivePlace == DriveOutput ? 1.0f : 0.0f, rampStep);
        biasSets.to (P.biasSets == BiasOutside ? 1.0f : 0.0f, rampStep);
        limitOn.to (P.limit ? 1.0f : 0.0f, rampStep);

        // ---- the LFO
        {
            bool wrapped = wrapDue;
            double late = 0.0;
            wrapDue = false;
            const double before = lfo.phase;
            lfo.phase += lfoInc;
            if (lfo.phase >= 1.0)
            {
                lfo.phase -= std::floor (lfo.phase);
                wrapped = true;
                late = lfoInc > 0.0 ? std::clamp ((1.0 - before) / lfoInc, 0.0, 1.0) : 0.0;
            }
            if (wrapped) { lfo.r0 = lfo.r1; lfo.r1 = lfo.random(); }
            const float r = lfo.raw (lfoShape);
            lfo.s1 += lfoSmooth * (r - lfo.s1);                   // two one-poles at about 160 Hz: no shape has a hard edge
            lfo.s2 += lfoSmooth * (lfo.s1 - lfo.s2);
            lfoOut = lfo.s2;
            if (byLfo && wrapped) schedule (1.0f, late);          // once per cycle, where its square rises
        }

        // ---- the Follower (of the louder side)
        {
            const float a = listenSide ? std::max (std::fabs (sl), std::fabs (sr_)) : std::max (std::fabs (track[0]), std::fabs (track[1]));
            const float t = std::min (1.0f, a * sense);
            follower += (t > follower ? follAtt : follRel) * (t - follower);
            if (follower < 1.0e-9f) follower = 0.0f;
        }

        // ---- strikes: hits, the ones due now (they waited for their sound to reach the folder), the burst, the button
        if (byTrackHits || bySideHits)
        {
            const float a = bySideHits ? std::max (std::fabs (sl), std::fabs (sr_)) : std::max (std::fabs (track[0]), std::fabs (track[1]));
            hitFollow += (a > hitFollow ? hitAtt : hitRel) * (a - hitFollow);
            if (hitHold > 0) --hitHold;
            if (! hitGate && hitFollow > thrLin * 1.0593f)                       // +0.5 dB on, -3.5 dB off
            {
                hitGate = true;
                if (hitHold == 0) { schedule (1.0f); hitHold = hitHoldSamples; }
            }
            else if (hitGate && hitFollow < thrLin * 0.6683f) hitGate = false;
        }
        else { hitFollow = 0.0f; hitGate = false; hitHold = 0; }
        if (burstLeft > 0 && (burstWait -= 1.0) <= 0.0)
        {
            strikeAt (burstStrength);
            --burstLeft;
            burstWait += spacing;
        }
        auto trigger = [&] (float strength)
        {
            strikeAt (strength);
            burstLeft = burst - 1;                                // a new trigger starts the burst again
            burstWait = spacing;
            burstStrength = strength;
        };
        if (button) { button = false; trigger (1.0f); }
        while (evCount > 0 && events[evHead].due <= clock)
        {
            trigger (events[evHead].strike);
            evHead = (evHead + 1) % kMaxEvents;
            --evCount;
        }
        ++clock;
        if (envRising)
        {
            env += envStep;
            if (env >= envTarget) { env = envTarget; envRising = false; }
        }
        else
        {
            env *= envMul;
            if (env < 1.0e-6f) env = 0.0f;
        }

        // ---- the fold level's place and the bias, with their modulation
        const float foldMod = foldModSlot.weight (FoldModLfo) * lfoOut + foldModSlot.weight (FoldModFollower) * follower;
        const float biasMod = biasModSlot.weight (BiasModLfo) * lfoOut + biasModSlot.weight (BiasModFollower) * follower
                            + biasModSlot.weight (BiasModStrike) * env;
        const double pos = (double) (fold + foldAmt * foldMod + opens * env);
        const double biasNow = (double) std::clamp (bias + biasAmt * biasMod, -1.0f, 1.0f);
        const double sets = biasSets.v;
        const double offset = (1.0 - sets) * biasNow;
        const double outG = (1.0 - sets) + sets * biasNow;

        double wShape[nl::kNumShapes];
        double rest = 0.0, compDb = 0.0;                          // the folder's output with no sound; the make-up
        const double wDrv = driveOn.v, wPlace = drivePlace.v;
        const double wIn = wDrv * (1.0 - wPlace), wOut = wDrv * wPlace;
        const float posC = (float) std::clamp (pos, 0.0, 1.0);
        for (int s = 0; s < nl::kNumShapes; ++s)
        {
            wShape[s] = shapeSlot.weight (s);
            if (wShape[s] <= 0.0) continue;
            rest += wShape[s] * folder[0][s].fn.f (offset);
            double db = 0.0;
            if (wDrv < 1.0) db += (1.0 - wDrv) * makeupDb (s, 0, posC);
            if (wIn > 0.0)  db += wIn * makeupDb (s, 1, posC);
            if (wOut > 0.0) db += wOut * makeupDb (s, 2, posC);
            compDb += wShape[s] * db;
        }
        const double comp = dbToGain (-compDb) * kRef;
        const double cvAmt = (double) foldAmt * 0.5 / kRef;
        const bool cv = wCv > 0.0f;
        const double lev = foldGain (pos);

        // ---- up to the oversampled rate
        for (int q = 0; q < kNumQualities; ++q)
            for (int s = 0; s < kNumSignals; ++s)
                for (int c = 0; c < (s == 2 ? 1 : 2); ++c)
                {
                    if (q == qActive) up[q][s][c].process (src[s][c], sig[s][c]);
                    else up[q][s][c].push (src[s][c]);
                }

        // ---- the oversampled part
        const double oscInc = std::min (0.45, noteHz / osRate), subInc = 0.5 * oscInc;
        const double g0 = prevGain, l0 = prevLevelIn, p0 = prevPos, o0 = prevOffset, r0 = prevRest, og0 = prevOutG, c0 = prevComp;
        const double wLim = limitOn.v, mx = mix, lvl = level;
        const double half = 0.5 / (double) fac;
        double scopeXNow = 0.0;
        for (int s = 0; s < fac; ++s)
        {
            const double w = (double) (s + 1) / (double) fac;
            const double g = (g0 + ((double) gain - g0) * w) / kRef;
            const double lv = cv ? foldGain (p0 + (pos - p0) * w + cvAmt * (double) sig[2][0][s]) : l0 + (lev - l0) * w;
            const double off = o0 + (offset - o0) * w, rs = r0 + (rest - r0) * (w - half);   // (the fold's averaging is half a step late)
            const double og = (og0 + (outG - og0) * w) / kRef, cm = c0 + (comp - c0) * w;

            // the note oscillator: a sine, or a triangle (the triangle fold of a straight ramp, band-limited the same way)
            double osc = 0.0;
            if (wSine > 0.0) osc += wSine * std::sin (2.0 * kPi * oscPhase);
            if (wTri > 0.0)
            {
                const double a = 4.0 * oscPhase, d = 4.0 * oscInc;
                osc += wTri * (nl::TriFold::F (a + d) - nl::TriFold::F (a)) / d;
            }
            osc *= kRef;
            if ((oscPhase += oscInc) >= 1.0) oscPhase -= 1.0;
            const double sub = wSub > 0.0 ? wSub * kRef * std::sin (2.0 * kPi * subPhase) : 0.0;
            if ((subPhase += subInc) >= 1.0) subPhase -= 1.0;

            for (int c = 0; c < 2; ++c)
            {
                const double dry = (double) sig[0][c][s] + osc;
                double x = dry * g;
                peakIn = std::max (peakIn, (float) std::fabs (x));
                if (wIn > 0.0) x += wIn * (kDriveCeil * drvIn[c].next (x * (kDriveIn / kDriveCeil)) - x);
                else drvIn[c].unprime();
                x = x * lv + off + og * ((double) sig[1][c][s] + sub);
                if (c == scopeSide) scopeXNow = x;

                double f = 0.0;
                for (int k = 0; k < nl::kNumShapes; ++k)
                {
                    if (wShape[k] > 0.0) f += wShape[k] * folder[c][k].next (x);
                    else folder[c][k].unprime();
                }
                f -= rs;
                if (wOut > 0.0) f += wOut * (drvOut[c].next (f * kDriveOut) - f);
                else drvOut[c].unprime();
                f *= cm;

                dcState[c] += dcCoef * (f - dcState[c]);
                const double wet = (f - dcState[c]) * lvl;
                double o = dry + mx * (wet - dry);
                if (wLim > 0.0) o += wLim * (lim[c].next (o) - o);
                else lim[c].unprime();
                y[c][s] = (float) o;
            }
        }
        prevGain = gain; prevLevelIn = lev; prevPos = pos; prevOffset = offset; prevRest = rest; prevOutG = outG; prevComp = comp;

        float ol = dec[qActive][0].process (y[0]);
        float orr = dec[qActive][1].process (y[1]);

        // Quality change: fade out, switch, let the new down-sampling filter fill, fade in (as in Resona 0-47).
        if (qPhase != 0 || wantQ != qActive)
        {
            const float sm = qGain * qGain * (3.0f - 2.0f * qGain);
            ol *= sm; orr *= sm;
            if (qPhase == 0) qPhase = 1;
            if (qPhase == 1)
            {
                qGain -= qStep;
                if (qGain <= 0.0f)
                {
                    qGain = 0.0f;
                    setQuality (wantQ);
                    qWait = (int) std::ceil (2.0 * dec[qActive][0].latency()) + 2;
                    qPhase = 2;
                }
            }
            else if (qPhase == 2) { if (--qWait <= 0) qPhase = 3; }
            else if (qPhase == 3)
            {
                if (wantQ != qActive) qPhase = 1;
                else if ((qGain += qStep) >= 1.0f) { qGain = 1.0f; qPhase = 0; }
            }
        }

        // the extra delay that makes the latency the same at every Quality
        delL[delPos] = ol;
        delR[delPos] = orr;
        const int rd = (delPos - extraDelay[qActive] + kDelayLen) % kDelayLen;
        outL[i] = delL[rd];
        outR[i] = delR[rd];
        delPos = (delPos + 1) % kDelayLen;
        peakOut[0] = std::max (peakOut[0], std::fabs (outL[i]));
        peakOut[1] = std::max (peakOut[1], std::fabs (outR[i]));

        // for the live pictures (the side that is louder)
        sidePeak[0] = std::max (sidePeak[0], std::fabs (src[0][0]) + std::fabs (src[1][0]));
        sidePeak[1] = std::max (sidePeak[1], std::fabs (src[0][1]) + std::fabs (src[1][1]));
        const unsigned at = sp % (unsigned) kScopeLen;
        const float oscNow = (float) (kRef * (wSine * std::sin (2.0 * kPi * oscPhase) + wTri * nl::TriFold::f (4.0 * oscPhase)));
        scopeIn[at].store (src[0][scopeSide] + oscNow, std::memory_order_relaxed);
        scopeX[at].store ((float) scopeXNow, std::memory_order_relaxed);
        scopeOut[at].store (scopeSide == 0 ? outL[i] : outR[i], std::memory_order_relaxed);
        ++sp;
    }
    scopePos.store (sp, std::memory_order_release);
    if (sidePeak[1] > 1.5f * sidePeak[0]) scopeSide = 1;
    else if (sidePeak[0] > 1.5f * sidePeak[1]) scopeSide = 0;

    // Safety: never keep a broken or vanishing state (denormals).
    for (double& d : dcState) if (! std::isfinite (d) || std::fabs (d) < 1.0e-30) d = 0.0;

    // For the panel
    shownStrike.store (env, std::memory_order_relaxed);
    shownLfo.store (lfoOut, std::memory_order_relaxed);
    shownFollow.store (follower, std::memory_order_relaxed);
    shownFold.store ((float) std::clamp (prevPos, 0.0, 1.0), std::memory_order_relaxed);
    inMeter.store (peakIn * (float) kRef, std::memory_order_relaxed);
    for (int sd = 0; sd < 2; ++sd) outMeter[sd].store (peakOut[sd], std::memory_order_relaxed);
    scFeeding.store (side.v > 0.5f, std::memory_order_relaxed);
}

void Engine::readScope (float* in, float* x, float* out, int n) const
{
    n = std::clamp (n, 0, kScopeMax);
    const unsigned end = scopePos.load (std::memory_order_acquire);
    const unsigned li = (unsigned) scopeInLate.load (std::memory_order_relaxed), lx = (unsigned) scopeXLate.load (std::memory_order_relaxed);
    for (int k = 0; k < n; ++k)
    {
        const unsigned at = end - (unsigned) (n - k);
        in[k] = scopeIn[(at - li) % (unsigned) kScopeLen].load (std::memory_order_relaxed);
        x[k] = scopeX[(at - lx) % (unsigned) kScopeLen].load (std::memory_order_relaxed);
        out[k] = scopeOut[at % (unsigned) kScopeLen].load (std::memory_order_relaxed);
    }
}

} // namespace fd
