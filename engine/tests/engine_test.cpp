// foldathroo engine self-test: plain C++, no Logic, no JUCE. Every number promised in the README is measured here, and the
// build fails if one is out of its limit. Run by the build workflow on every push.
//
// Extra modes (not run by the workflow): "--fit" prints the loudness make-up table (Makeup.h), "--match" the presets' levels
// (Presets.h).

#include <foldathroo/Engine.h>
#include <foldathroo/Presets.h>

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace fd;
using V = std::vector<float>;
static constexpr double kPi = 3.14159265358979323846;
static constexpr double SR = 48000.0;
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

// ------------------------------------------------------------------------------------------------ measuring

static double peakOf (const V& v, size_t a = 0, size_t b = (size_t) -1)
{
    double m = 0.0;
    for (size_t i = a; i < std::min (b, v.size()); ++i) m = std::max (m, (double) std::fabs (v[i]));
    return m;
}
static double rmsOf (const V& v, size_t a, size_t b)
{
    b = std::min (b, v.size());
    double s = 0.0;
    for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
}
static double dB (double x) { return 20.0 * std::log10 (std::max (1.0e-12, x)); }
// Loudness (ITU-R BS.1770 K-weighting at 48 kHz, no gate).
static double loudness (const V& x, size_t from = 4800, size_t to = (size_t) -1)
{
    const double b1[3] = { 1.53512485958697, -2.69169618940638, 1.19839281085285 }, a1[2] = { -1.69065929318241, 0.73248077421585 };
    const double b2[3] = { 1, -2, 1 }, a2[2] = { -1.99004745483398, 0.99007225036621 };
    double z1 = 0, z2 = 0, w1 = 0, w2 = 0, s = 0;
    size_t n = 0;
    for (size_t i = 0; i < std::min (to, x.size()); ++i)
    {
        const double v = x[i];
        const double y = b1[0] * v + z1; z1 = b1[1] * v - a1[0] * y + z2; z2 = b1[2] * v - a1[1] * y;
        const double u = b2[0] * y + w1; w1 = b2[1] * y - a2[0] * u + w2; w2 = b2[2] * y - a2[1] * u;
        if (i >= from) { s += u * u; ++n; }
    }
    return -0.691 + 10.0 * std::log10 (s / (double) std::max<size_t> (1, n) + 1.0e-20);
}
static double amplitudeAt (const V& v, size_t a, size_t b, double hz, double sr = SR)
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
static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t l = 2; l <= n; l <<= 1)
    {
        const auto w = std::polar (1.0, -2.0 * kPi / (double) l);
        for (size_t i = 0; i < n; i += l)
        {
            std::complex<double> c = 1.0;
            for (size_t j = 0; j < l / 2; ++j) { const auto u = a[i + j], t = a[i + j + l / 2] * c; a[i + j] = u + t; a[i + j + l / 2] = u - t; c *= w; }
        }
    }
}

// ------------------------------------------------------------------------------------------------ the test sounds

static unsigned seedNow = 12345u;
static double rnd() { seedNow = seedNow * 1664525u + 1013904223u; return (double) seedNow / 4294967296.0 * 2.0 - 1.0; }

static V sine (double hz, double amp, double sec, double sr = SR)
{
    V o ((size_t) (sec * sr));
    for (size_t i = 0; i < o.size(); ++i) o[i] = (float) (amp * std::sin (2.0 * kPi * hz * (double) i / sr));
    return o;
}
static V triangle (double hz, double amp, double sec)
{
    V o ((size_t) (sec * SR));
    for (size_t i = 0; i < o.size(); ++i)
    {
        double y = 0.0;
        for (int k = 1; k * hz < 20000.0 && k < 200; k += 2) y += ((k / 2) % 2 ? -1.0 : 1.0) * std::sin (2.0 * kPi * hz * k * (double) i / SR) / (k * k);
        o[i] = (float) (amp * y * 8.0 / (kPi * kPi));
    }
    return o;
}
// The drum loop of the fold-shape comparison: kick, snare, hats and a tom at 110 bpm, made from scratch.
static V drums (int bars, double peakTo)
{
    const double beat = 60.0 / 110.0, st = beat / 4.0;
    V o ((size_t) (bars * 4 * beat * SR));
    seedNow = 12345u;
    auto add = [&] (double t, const std::function<double (double)>& v, double len)
    {
        const size_t a = (size_t) (t * SR);
        for (size_t i = 0; i < (size_t) (len * SR) && a + i < o.size(); ++i) o[a + i] += (float) v ((double) i / SR);
    };
    auto kick = [&] (double t, double l) { add (t, [=] (double u) { return l * std::exp (-u * 8.0) * std::sin (2.0 * kPi * (48.0 * u + 150.0 / 28.0 * (1.0 - std::exp (-28.0 * u)))) * std::min (1.0, u * 2000.0); }, 0.5); };
    auto snare = [&] (double t, double l)
    {
        double lp = 0.0;
        add (t, [=] (double u) mutable { const double n = rnd(); lp += 0.55 * (n - lp); return l * (0.55 * std::exp (-u * 20.0) * std::sin (2.0 * kPi * 188.0 * u) + 0.6 * std::exp (-u * 17.0) * (n - 0.6 * lp)); }, 0.35);
    };
    auto hat = [&] (double t, double l, double d)
    {
        double a = 0.0, b = 0.0;
        add (t, [=] (double u) mutable { const double n = rnd(), h = n - 2.0 * a + b; b = a; a = n; return l * 0.22 * std::exp (-u * d) * h; }, 0.25);
    };
    auto tom = [&] (double t, double l, double f) { add (t, [=] (double u) { return l * std::exp (-u * 9.0) * std::sin (2.0 * kPi * (f * u + 1.5 * (1.0 - std::exp (-30.0 * u)))); }, 0.5); };
    for (int b = 0; b < bars; ++b)
    {
        const double T = b * 4 * beat;
        for (int s : { 0, 6, 10 }) kick (T + s * st, s == 0 ? 1.0 : 0.8);
        for (int s : { 4, 12 }) snare (T + s * st, 0.85);
        if (b % 2) snare (T + 15 * st, 0.35);
        for (int s = 0; s < 16; ++s) hat (T + s * st, s % 4 == 2 ? 0.8 : (s % 2 ? 0.35 : 0.55), s % 4 == 2 ? 14.0 : 60.0);
        if (b % 2) { tom (T + 13 * st, 0.5, 120.0); tom (T + 14 * st, 0.5, 90.0); }
    }
    const double p = peakOf (o);
    for (auto& v : o) v = (float) (v * peakTo / p);
    return o;
}
static constexpr int kBassNotes[8] = { 33, 33, 45, 36, 33, 40, 43, 31 };
static V bass (double sec)
{
    V o ((size_t) (sec * SR));
    for (size_t i = 0; i < o.size(); ++i)
    {
        const double t = (double) i / SR;
        const int k = (int) (t / 0.25);
        const double u = t - k * 0.25, f = 440.0 * std::pow (2.0, (kBassNotes[k % 8] - 69) / 12.0);
        double y = 0.0;
        for (int h = 1; h < 30; ++h) y += std::sin (2.0 * kPi * f * h * u) / h * std::exp (-h * 0.12 - h * u * 0.8);
        o[i] = (float) (0.3 * y * std::min (1.0, u * 400.0) * std::min (1.0, (0.25 - u) * 200.0));
    }
    const double p = peakOf (o);
    for (auto& v : o) v = (float) (v * 0.355 / p);
    return o;
}
static V pink (double sec, unsigned seed = 99u, double rms = 0.12589)
{
    V o ((size_t) (sec * SR));
    double b[7] = {};
    seedNow = seed;
    for (auto& v : o)
    {
        const double w = rnd();
        b[0] = 0.99886 * b[0] + w * 0.0555179; b[1] = 0.99332 * b[1] + w * 0.0750759; b[2] = 0.969 * b[2] + w * 0.153852;
        b[3] = 0.8665 * b[3] + w * 0.3104856; b[4] = 0.55 * b[4] + w * 0.5329522; b[5] = -0.7616 * b[5] - w * 0.016898;
        v = (float) (b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362);
        b[6] = w * 0.115926;
    }
    const double s = rmsOf (o, 0, o.size());
    for (auto& v : o) v = (float) (v * rms / s);
    return o;
}
struct Sound { const char* name; V x; double loud; };
static const std::vector<Sound>& sounds()
{
    static const std::vector<Sound> s = []
    {
        std::vector<Sound> v { { "sine", sine (110.0, 0.355, 3.0), 0 }, { "triangle", triangle (110.0, 0.355, 3.0), 0 }, { "drums", drums (2, 0.7), 0 },
                               { "bass", bass (4.0), 0 }, { "pink noise", pink (4.0), 0 } };
        for (auto& m : v) m.loud = loudness (m.x);
        return v;
    }();
    return s;
}

// ------------------------------------------------------------------------------------------------ running the engine

struct Run
{
    Engine e;
    Params p;
    double sr;
    V l, r;
    long done = 0;
    std::function<void (long, Run&)> each;       // before every 32-sample block

    explicit Run (double rate = SR, Params start = {}) : p (start), sr (rate) { e.setParams (p); e.prepare (sr, 512); }

    void go (const V* in, const V* side, size_t n, const V* inR = nullptr)
    {
        const size_t block = 32;
        const V zero (block, 0.0f);
        const size_t from = l.size();
        l.resize (from + n); r.resize (from + n);
        V a (block), b (block), c (block);
        for (size_t i = 0; i < n; i += block)
        {
            const size_t m = std::min (block, n - i);
            if (each) each (done, *this);
            e.setParams (p);
            auto fill = [&] (const V* s, V& d) { for (size_t k = 0; k < m; ++k) d[k] = s != nullptr && i + k < s->size() ? (*s)[i + k] : 0.0f; };
            fill (in, a); fill (inR != nullptr ? inR : in, b); fill (side, c);
            e.process (a.data(), b.data(), side != nullptr ? c.data() : nullptr, side != nullptr ? c.data() : nullptr, l.data() + from + i, r.data() + from + i, (int) m);
            done += (long) m;
        }
    }
    void go (const V& in, const V* side = nullptr) { go (&in, side, in.size()); }
    void silent (double sec) { go (nullptr, nullptr, (size_t) (sec * sr)); }
};
static V through (const V& in, const Params& p) { Run r (SR, p); r.go (in); return r.l; }

// Out - in loudness, for one test sound at fixed settings
static double lift (const Sound& s, const Params& p) { return loudness (through (s.x, p)) - s.loud; }

// ------------------------------------------------------------------------------------------------ the make-up table (--fit)

static void setDrive (Params& p, int state) { p.drive = state != 0; p.drivePlace = state == 2 ? DriveOutput : DriveInput; }

static void fit()
{
    float t[4][3][kMakeupSteps];
    for (int s = 0; s < 4; ++s)
        for (int i = 0; i < kMakeupSteps; ++i)
        {
            double target = 0.0;
            for (int d = 0; d < 3; ++d)
            {
                Params p; p.shape = s; setDrive (p, d); p.limit = false;
                const float v = i == 0 ? 0.03f : (float) i / (kMakeupSteps - 1);
                double sum = 0.0;
                for (int nb = -1; nb <= 1; ++nb)             // a little either side, so one odd spot does not set the table
                {
                    p.fold = std::min (1.0f, v + 0.03f * (float) nb * (i == 0 ? 0.0f : 1.0f));
                    double a = 0.0;
                    for (const auto& m : sounds()) a += lift (m, p) / (double) sounds().size();
                    sum += (a + makeupDb (s, d, p.fold)) / 3.0;
                }
                if (d == 0) target = std::min (0.0, sum);     // below folding the fader keeps its fade towards silence
                t[s][d][i] = (float) (sum - target);
            }
        }
    for (int s = 0; s < 4; ++s)
    {
        std::printf ("        { ");
        for (int d = 0; d < 3; ++d)
        {
            std::printf ("{ ");
            for (int i = 0; i < kMakeupSteps; ++i) std::printf ("%.2ff%s", t[s][d][i], i < kMakeupSteps - 1 ? ", " : "");
            std::printf (" }%s", d < 2 ? ",\n          " : "");
        }
        std::printf (" },\n");
    }
}

// ------------------------------------------------------------------------------------------------ 1. the shapes and curves

static void testShapes()
{
    const char* names[4] = { "Triangle", "Round", "Body", "Soft" };
    for (int s = 0; s < 4; ++s)
    {
        nl::Fold f; f.shape = s;
        double worst = 0.0, top = 0.0, odd = 0.0;
        for (double x = -60.0; x < 60.0; x += 0.01373)
        {
            const double h = 1.0e-4;
            worst = std::max (worst, std::fabs ((f.F (x + h) - f.F (x - h)) / (2.0 * h) - f.f (x)));
            top = std::max (top, std::fabs (f.f (x)));
            odd = std::max (odd, std::fabs (f.f (x) + f.f (-x)));
        }
        CHECK (worst < 1.0e-3 && top <= 1.000001 && odd < 1.0e-9, "%s: its area matches its curve (%.1e), it stays within 1 (%.4f), it is symmetric", names[s], worst, top);
        // turning points where designed
        const auto& T = nl::kTables[s];
        for (int i = 1; i < T.n; ++i) CHECK (std::fabs (f.f (T.x[i]) - T.y[i]) < 1.0e-9, "%s turns at %.1f to %.2f", names[s], T.x[i], T.y[i]);
    }
    CHECK (foldGain (0.0) == 0.0 && std::fabs (dB (foldGain (1.0)) - 20.0) < 1e-6 && std::fabs (dB (foldGain (0.5)) + 10.0) < 1e-6, "the fader's curve");
    std::printf ("shapes: 4, each area checked against its curve\n");
}

// ------------------------------------------------------------------------------------------------ 2. loudness

static void testLoudness()
{
    double worst = 0.0, worstAvg = 0.0, worstDrive = 0.0, worstBias = 0.0, worstPeak = 0.0;
    for (int s = 0; s < 4; ++s)
        for (float f : { 0.67f, 0.7f, 0.75f, 0.8f, 0.84f, 0.9f, 0.95f, 1.0f })
        {
            double avg = 0.0;
            for (const auto& m : sounds())
            {
                Params p; p.shape = s; p.fold = f;
                const double off = lift (m, p);
                worst = std::max (worst, std::fabs (off));
                avg += off / (double) sounds().size();
                CHECK (std::fabs (off) < 5.0, "loudness: shape %d, fader %.0f%%, %s: %.1f dB from the plain sound (limit 5)", s, f * 100, m.name, off);
            }
            worstAvg = std::max (worstAvg, std::fabs (avg));
        }
    CHECK (worstAvg < 1.5, "loudness: averaged over the five sounds within 1.5 dB from 67%% up (%.2f)", worstAvg);
    for (int s = 0; s < 4; ++s)
        for (float f : { 0.3f, 0.5f, 0.6f, 0.7f, 0.84f, 1.0f })
            for (const auto& m : sounds())
            {
                Params p; p.shape = s; p.fold = f;
                const double off = lift (m, p);
                for (int d = 1; d < 3; ++d)
                {
                    setDrive (p, d);
                    const double jump = lift (m, p) - off;
                    worstDrive = std::max (worstDrive, std::fabs (jump));
                    CHECK (std::fabs (jump) < 6.0, "loudness: Drive (%s), shape %d, fader %.0f%%, %s: a jump of %.1f dB (limit 6)", d == 1 ? "Input" : "Output", s, f * 100, m.name, jump);
                }
            }
    for (int s = 0; s < 4; ++s)
        for (const auto& m : sounds())
        {
            double lo = 1e9, hi = -1e9;
            for (float b : { -1.0f, -0.75f, -0.5f, -0.25f, 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
            {
                Params p; p.shape = s; p.bias = b;
                const double v = lift (m, p);
                lo = std::min (lo, v); hi = std::max (hi, v);
            }
            worstBias = std::max (worstBias, hi - lo);
            CHECK (hi - lo < 5.0, "loudness: Bias over its whole range, shape %d, %s: %.1f dB (limit 5)", s, m.name, hi - lo);
        }
    double first = 0.0;
    for (const auto& m : sounds())
    {
        const V o = through (m.x, Params());
        first += (loudness (o) - m.loud) / (double) sounds().size();
        worstPeak = std::max (worstPeak, peakOf (o));
    }
    {
        // a full-scale track at the first-load settings
        V loud = drums (2, 1.0);
        Params p; p.limit = false;
        worstPeak = std::max (worstPeak, peakOf (through (loud, p)));
        V n = pink (2.0, 5u, 0.3);
        worstPeak = std::max (worstPeak, peakOf (through (n, p)));
    }
    CHECK (std::fabs (first) < 1.0, "first load: as loud as the plain sound on average (%.2f dB)", first);
    CHECK (worstPeak < 0.9, "first load never clips, even without Limit and with a full-scale track (peak %.2f)", worstPeak);
    std::printf ("loudness: fader 67-100%% within %.1f dB of the plain sound on every test sound (limit 5), %.2f dB on average; Drive on/off %.1f dB (limit 6); Bias %.1f dB (limit 5)\n", worst, worstAvg, worstDrive, worstBias);
    std::printf ("first load: %+.2f dB from the plain sound on average, highest peak %.2f of full scale\n", first, worstPeak);
}

// ------------------------------------------------------------------------------------------------ 3. aliasing

static double aliasDb (const Params& p, double hz0)
{
    const size_t N = 65536;
    const int bin = (int) std::lround (hz0 * (double) N / SR) | 1;
    const V o = through (sine (bin * SR / (double) N, 0.355, ((double) N + 9600.0) / SR), p);
    std::vector<std::complex<double>> z (N);
    for (size_t i = 0; i < N; ++i) z[i] = o[i + 9000];
    fft (z);
    double good = 0.0, bad = 0.0;
    for (size_t i = 20; i < (size_t) ((double) N * 20000.0 / SR); ++i) (i % (size_t) bin == 0 ? good : bad) += std::norm (z[i]);
    return 10.0 * std::log10 (bad / good + 1e-20);
}

static void testAliasing()
{
    const double offLimit[3] = { -40.0, -60.0, -85.0 }, onLimit[3] = { -35.0, -40.0, -65.0 };
    const char* qn[3] = { "2x", "4x", "8x" };
    for (int q = 0; q < 3; ++q)
    {
        double a = -200.0, b = -200.0;
        for (int s = 0; s < 4; ++s)
        {
            Params p; p.shape = s; p.fold = 1.0f; p.quality = q; p.limit = false;
            a = std::max (a, aliasDb (p, 1000.0));
            for (int d = 1; d < 3; ++d) { setDrive (p, d); b = std::max (b, aliasDb (p, 1000.0)); }
        }
        CHECK (a < offLimit[q], "aliasing at %s, 1 kHz, fader full: %.1f dB (limit %.0f)", qn[q], a, offLimit[q]);
        CHECK (b < onLimit[q], "aliasing at %s, 1 kHz, fader full, Drive on: %.1f dB (limit %.0f)", qn[q], b, onLimit[q]);
        std::printf ("aliasing %s, 1 kHz, fader full, worst shape: Drive off %.1f dB (limit %.0f), Drive on %.1f dB (limit %.0f)\n", qn[q], a, offLimit[q], b, onLimit[q]);
    }
    Params p; p.inSource = InNoteTri; p.fold = 0.5f; p.limit = false; p.shape = ShBody; p.strikeOpens = 0.0f;
    Run r (SR, p);
    r.e.noteOn (96, 1.0f);
    r.silent (1.5);
    const double hz = 440.0 * std::pow (2.0, (96 - 69) / 12.0);
    double good = 0.0;
    for (int k = 1; k * hz < 20000.0; ++k) good += std::pow (amplitudeAt (r.l, 24000, 64000, hz * k), 2.0) / 2.0;
    const double all = std::pow (rmsOf (r.l, 24000, 64000), 2.0);
    CHECK (std::fabs (all - good) / all < 1.0e-3, "the note triangle is clean at C7 (%.1e of its energy elsewhere)", std::fabs (all - good) / all);
}

// ------------------------------------------------------------------------------------------------ 4. the fader, Bias and the outside sound

static void testBias()
{
    // the fader at the bottom: silence; with an outside sound, only that comes through
    const V in = sine (330.0, 0.3, 1.0), side = sine (500.0, 0.2, 1.0);
    for (int sets = 0; sets < 2; ++sets)
    {
        Params p; p.fold = 0.0f; p.outside = OutsideSide; p.biasSets = sets; p.bias = sets == BiasOutside ? 0.5f : 0.0f; p.limit = false;
        Run r (SR, p);
        r.go (in, &side);
        const double main = amplitudeAt (r.l, 24000, 48000, 330.0), ext = amplitudeAt (r.l, 24000, 48000, 500.0);
        CHECK (main < 1.0e-5 && ext > 0.05, "fader down, switch %s: only the outside sound comes through (main %.1e, outside %.3f)", sets ? "Outside" : "Offset", main, ext);
    }
    {
        Params p; p.fold = 0.0f;
        CHECK (peakOf (through (in, p), 2400) < 1.0e-5, "fader down: silence");
    }
    // Outside: the knob scales and inverts the outside sound; at the centre none of it. Small levels, so nothing folds.
    const V small = sine (500.0, 0.03, 1.0);
    auto level = [&] (float b, int sets)
    {
        Params p; p.fold = 0.0f; p.outside = OutsideSide; p.biasSets = sets; p.bias = b; p.limit = false; p.shape = ShTriangle;
        Run r (SR, p);
        r.go (nullptr, &small, small.size());
        double s = 0.0;
        const int late = r.e.latencySamples();
        for (size_t i = 24000; i < 47000; ++i) s += (double) r.l[i + (size_t) late] * small[i];
        double e = 0.0;
        for (size_t i = 24000; i < 47000; ++i) e += (double) small[i] * small[i];
        return s / e;
    };
    const double full = level (1.0f, 1), half = level (0.5f, 1), none = level (0.0f, 1), inv = level (-1.0f, 1), up = level (0.0f, 0), upMoved = level (0.3f, 0);
    CHECK (full > 0.5 && std::fabs (half / full - 0.5) < 0.01 && std::fabs (none) < 1e-4 && std::fabs (inv / full + 1.0) < 0.01,
           "switch Outside: the knob sets the outside sound's level (%.3f, half %.3f, centre %.4f, inverted %.3f)", full, half, none, inv);
    CHECK (std::fabs (up / full - 1.0) < 0.01 && std::fabs (upMoved / full - 1.0) < 0.05, "switch Offset: the outside sound joins at full level whatever the knob does (%.3f, %.3f)", up, upMoved);
    // Offset: even harmonics appear, more with more offset; none at the centre; one whole fold = the octave
    const V s220 = sine (220.0, 0.2, 1.0);
    auto harm = [&] (float b, int h, float f = 0.75f) { Params p; p.shape = ShRound; p.fold = f; p.bias = b; return amplitudeAt (through (s220, p), 12000, 47000, 220.0 * h); };
    CHECK (harm (0.0f, 2) < 1.0e-5, "Bias at the centre: no even harmonics (%.1e)", harm (0.0f, 2));
    CHECK (harm (0.4f, 2) > 0.02 && std::fabs (harm (0.4f, 2) / harm (-0.4f, 2) - 1.0) < 0.01, "Bias either way: even harmonics (%.3f)", harm (0.4f, 2));
    CHECK (harm (1.0f, 1) < 1.0e-4 && harm (1.0f, 2) > 0.05, "Bias at the end: the octave (fundamental %.1e, octave %.3f)", harm (1.0f, 1), harm (1.0f, 2));
    // silence in, silence out, even with the LFO moving the Bias
    for (int s = 0; s < 4; ++s)
    {
        Params p; p.shape = s; p.bias = 0.4f; p.biasMod = BiasModLfo; p.biasModAmount = 1.0f; p.lfoRate = 1.0f; p.drive = true; p.drivePlace = DriveOutput;
        Run r (SR, p);
        r.silent (1.0);
        CHECK (peakOf (r.l) < 1.0e-4, "shape %d: silence in, silence out with the LFO on Bias (%.1e)", s, peakOf (r.l));
    }
    // no constant part left in the output
    {
        Params p; p.shape = ShSoft; p.bias = 0.5f;
        const V o = through (sine (110.0, 0.355, 3.0), p);
        double m = 0.0;
        for (size_t i = 96000; i < 96000 + 43636; ++i) m += o[i] / 43636.0;
        CHECK (std::fabs (m) < 2.0e-3, "Bias leaves no constant offset in the output (%.1e)", m);
    }
    // the sub sine is an octave under the note
    {
        Params p; p.fold = 0.0f; p.outside = OutsideSub; p.limit = false;
        Run r (SR, p);
        r.e.noteOn (69, 1.0f);
        r.silent (1.0);
        CHECK (amplitudeAt (r.l, 12000, 47000, 220.0) > 0.1 && amplitudeAt (r.l, 12000, 47000, 440.0) < 1e-4, "Note sub: an octave under the note (A4 gives 220 Hz)");
    }
    std::printf ("bias: Offset and Outside as the quick start says; silence in, silence out\n");
}

// ------------------------------------------------------------------------------------------------ 5. Drive

static void testDrive()
{
    const V in = sine (220.0, 0.12, 1.0);
    for (int d = 1; d < 3; ++d)
    {
        Params p; p.fold = 0.6f; p.shape = ShTriangle; p.limit = false;
        const double clean = amplitudeAt (through (in, p), 12000, 47000, 660.0);
        setDrive (p, d);
        const V o = through (in, p);
        const double h1 = amplitudeAt (o, 12000, 47000, 220.0), h3 = amplitudeAt (o, 12000, 47000, 660.0), h2 = amplitudeAt (o, 12000, 47000, 440.0);
        CHECK (h3 / h1 > (d == 1 ? 0.02 : 0.005) && clean < 1.0e-4 && h2 < 1.0e-4, "Drive (%s) adds odd harmonics (3rd at %.1f%%; without Drive %.1e)", d == 1 ? "Input" : "Output", 100.0 * h3 / h1, clean);
    }
    // Input: before the fold, so the outside sound is not driven; Output: everything is
    const V side = sine (300.0, 0.3, 1.0);
    auto third = [&] (int d)
    {
        Params p; p.fold = 0.0f; p.outside = OutsideSide; p.shape = ShTriangle; p.limit = false; setDrive (p, d);
        Run r (SR, p);
        r.go (nullptr, &side, side.size());
        return amplitudeAt (r.l, 12000, 47000, 900.0) / amplitudeAt (r.l, 12000, 47000, 300.0);
    };
    CHECK (third (1) < 1.0e-4 && third (2) > 0.02, "Drive on the Input leaves the outside sound alone, on the Output it drives it (%.1e, %.3f)", third (1), third (2));
    std::printf ("drive: both places\n");
}

// ------------------------------------------------------------------------------------------------ 6. Strike, Burst, LFO, Follower

// when the sound of a strike starts (samples), listening for each rise of the envelope
static std::vector<long> strikeTimes (Run& r, const V* in, const V* side, double sec)
{
    std::vector<long> t;
    int last = r.e.strikeCount();
    const size_t n = (size_t) (sec * r.sr), block = 8;
    V a (block), b (block), ol (block), orr (block);
    for (size_t i = 0; i < n; i += block)
    {
        if (r.each) r.each (r.done, r);
        r.e.setParams (r.p);
        for (size_t k = 0; k < block; ++k) { a[k] = in && i + k < in->size() ? (*in)[i + k] : 0.0f; b[k] = side && i + k < side->size() ? (*side)[i + k] : 0.0f; }
        r.e.process (a.data(), a.data(), b.data(), b.data(), ol.data(), orr.data(), (int) block);
        r.done += (long) block;
        for (int c = r.e.strikeCount(); last < c; ++last) t.push_back (r.done);
        r.l.insert (r.l.end(), ol.begin(), ol.end());
    }
    return t;
}

static void testStrike()
{
    Params voice; voice.inSource = InNoteSine; voice.fold = 0.0f; voice.shape = ShRound;
    // a note: silent before, up within 3 ms of its latency, a tenth of the envelope after Decay
    for (float ms : { 60.0f, 245.0f, 900.0f })
    {
        Params p = voice; p.strikeDecay = presets::decayKnob (ms);
        Run r (SR, p);
        r.silent (0.1);
        CHECK (peakOf (r.l) < 1.0e-6, "Strike: silent before the note");
        r.e.noteOn (60, 1.0f);
        r.silent (0.0015);
        double at = 0.0;
        long n = 0;
        for (; n < 480000 && (at = r.e.strikeNow()) > 0.1; n += 32) r.go (nullptr, nullptr, 32);
        CHECK (std::fabs ((double) n / 48.0 - ms) < 0.05 * ms + 2.0, "Strike decay %.0f ms: a tenth after %.1f ms", ms, (double) n / 48.0);
    }
    {
        Run r (SR, voice);
        r.silent (0.05);
        r.e.noteOn (72, 1.0f);
        r.silent (0.1);
        size_t first = 0;
        for (size_t i = 0; i < r.l.size(); ++i) if (std::fabs (r.l[i]) > 0.01) { first = i; break; }
        const long late = (long) first - 2400 - r.e.latencySamples();
        CHECK (late > -24 && late < 72, "a note is heard within 1.5 ms of where it is (%ld samples after the reported latency)", late);
        CHECK (peakOf (r.l) > 0.15, "a strike opens the folder with the fader down (peak %.2f)", peakOf (r.l));
        r.silent (3.0);
        CHECK (rmsOf (r.l, r.l.size() - 4800, r.l.size()) < 1.0e-4, "and it closes again");
    }
    // velocity: harder = more open; off = always full
    auto topOf = [&] (float vel, bool on) { Params p = voice; p.velocity = on; Run r (SR, p); r.e.noteOn (60, vel); float m = 0.0f; for (int i = 0; i < 20; ++i) { r.go (nullptr, nullptr, 32); m = std::max (m, r.e.strikeNow()); } return m; };
    CHECK (topOf (1.0f, true) > 0.97f && std::fabs (topOf (0.3f, true) - 0.51f) < 0.03f && topOf (0.3f, false) > 0.97f, "velocity (%.2f, %.2f, off %.2f)", topOf (1.0f, true), topOf (0.3f, true), topOf (0.3f, false));
    // Opens scales it
    { Params p = voice; p.strikeOpens = 0.0f; Run r (SR, p); r.e.noteOn (60, 1.0f); r.silent (0.2); CHECK (peakOf (r.l) < 1.0e-6, "Opens at 0: a strike does nothing"); }
    // the fader and the strike add
    { Params p; p.fold = 0.5f; p.strikeOpens = 0.3f; Run r (SR, p); r.e.noteOn (60, 1.0f); r.silent (0.0025); CHECK (r.e.foldNow() > 0.74f && r.e.foldNow() < 0.81f, "the strike adds to the fader (50%% + 30%% = %.0f%%)", 100.0 * r.e.foldNow()); }
    // the button
    { Params p; p.fold = 0.0f; Run r (SR, p); r.silent (0.01); r.p.strike = true; r.silent (0.05); r.p.strike = false; r.silent (0.05); CHECK (r.e.strikeCount() == 1, "the button strikes once (%d)", r.e.strikeCount()); }
    // hits in the track and in the side chain: one strike per hit
    {
        V clicks (96000, 0.0f);
        for (int h = 0; h < 4; ++h) for (int i = 0; i < 4800; ++i) clicks[(size_t) (6000 + h * 24000 + i - (h == 3 ? 6000 : 0))] = (float) (0.5 * std::exp (-i / 900.0) * std::sin (i * 0.05));
        for (int by : { StrikeTrackHits, StrikeSideHits, StrikeNotesOrHits, StrikeNotes })
        {
            Params p; p.strikeBy = by;
            Run r (SR, p);
            const auto t = strikeTimes (r, by == StrikeSideHits ? nullptr : &clicks, by == StrikeSideHits ? &clicks : nullptr, 2.0);
            const int want = by == StrikeNotes ? 0 : 4;
            CHECK ((int) t.size() == want, "Strike by %d: %zu strikes for 4 hits (want %d)", by, t.size(), want);
            if (want == 4 && t.size() == 4) CHECK (std::labs (t[0] - 6000) < 200, "a hit strikes at once (%ld samples)", t[0] - 6000);
        }
    }
    // Burst: the right number, evenly spaced in note values, at the song's tempo; a new note starts it again
    for (double bpm : { 120.0, 93.0 })
    {
        Params p = voice; p.burst = 4; p.spacing = presets::spacingKnob (6);         // 5 strikes, 1/16
        Run r (SR, p);
        r.e.setTransport (bpm, true, 0.0);
        r.e.noteOn (60, 1.0f);
        const auto t = strikeTimes (r, nullptr, nullptr, 2.0);
        CHECK (t.size() == 5, "Burst of 5: %zu strikes", t.size());
        const double step = 0.25 * 60.0 / bpm * SR;
        for (size_t i = 1; i < t.size(); ++i) CHECK (std::fabs ((double) (t[i] - t[0]) - step * (double) i) < 9.0, "burst strike %zu is on its 1/16 at %.0f bpm (%.0f of %.0f)", i, bpm, (double) (t[i] - t[0]), step * (double) i);
        r.e.noteOn (62, 1.0f);
        const auto a = strikeTimes (r, nullptr, nullptr, 0.2);
        r.e.noteOn (64, 1.0f);
        const auto b = strikeTimes (r, nullptr, nullptr, 2.0);
        CHECK (b.size() == 5 && a.size() < 5, "a new note starts the burst again (%zu then %zu)", a.size(), b.size());
    }
    // the LFO strikes on the beat when synced
    {
        Params p = voice; p.strikeBy = StrikeLfo; p.lfoSync = true; p.lfoRate = presets::divisionKnob (7);
        Run r (SR, p);
        r.each = [] (long at, Run& x) { x.e.setTransport (120.0, true, (double) at / SR * 2.0); };
        const auto t = strikeTimes (r, nullptr, nullptr, 4.05);
        int on = 0;
        for (long s : t) { const long k = std::lround ((double) s / 24000.0); if (std::labs (s - k * 24000) <= 48) ++on; }
        CHECK (t.size() == 8 && on == 8, "Strike by LFO at 1/4, 120 bpm: %zu strikes, %d on the beat", t.size(), on);
    }
    std::printf ("strike: decay times, velocity, hits, button, burst (on its note values), LFO on the beat\n");
}

static void testModulation()
{
    // the LFO's rate, shapes in range, and its reach
    for (double hz : { 0.5, 2.0, 7.0 })
    {
        Params p; p.lfoRate = (float) (std::log (hz / 0.01) / std::log (2000.0)); p.lfoShape = LfoSine;
        Run r (SR, p);
        int ups = 0; float last = 0.0f; long firstUp = -1, lastUp = -1;
        for (int i = 0; i < 48000 * 8 / 32; ++i) { r.go (nullptr, nullptr, 32); const float v = r.e.lfoNow(); if (last <= 0.0f && v > 0.0f && i > 40) { if (firstUp < 0) firstUp = i; else ++ups; lastUp = i; } last = v; }
        const double got = ups / ((double) (lastUp - firstUp) * 32.0 / SR);
        CHECK (std::fabs (got / hz - 1.0) < 0.01, "LFO at %.1f Hz runs at %.3f Hz", hz, got);
    }
    for (int s = 0; s < kNumLfoShapes; ++s)
    {
        Params p; p.lfoRate = 0.9f; p.lfoShape = s; p.foldMod = FoldModLfo; p.foldModAmount = 0.2f; p.fold = 0.6f;
        Run r (SR, p);
        float lo = 1, hi = -1, flo = 1, fhi = 0;
        for (int i = 0; i < 3000; ++i) { r.go (nullptr, nullptr, 32); lo = std::min (lo, r.e.lfoNow()); hi = std::max (hi, r.e.lfoNow()); flo = std::min (flo, r.e.foldNow()); fhi = std::max (fhi, r.e.foldNow()); }
        CHECK (lo >= -1.001f && hi <= 1.001f && hi - lo > 1.2f, "LFO shape %d stays within +-1 and uses it (%.2f .. %.2f)", s, lo, hi);
        CHECK (flo >= 0.399f && fhi <= 0.801f && fhi - flo > 0.2f, "Fold mod 20%% moves the fold level by up to 20%% each way (%.2f .. %.2f)", flo, fhi);
    }
    // the Follower: 1 at -9 dBFS with Sense at 0 dB, its times, and both destinations
    {
        const V tone = sine (1000.0, kRef, 1.0);
        Params p; p.foldMod = FoldModFollower; p.foldModAmount = -0.5f; p.fold = 0.8f; p.followAttack = 0.0f; p.followRelease = 0.9f;
        Run r (SR, p);
        r.go (tone);
        CHECK (r.e.followNow() > 0.85f && r.e.followNow() <= 1.0f, "the Follower reaches the top at -9 dBFS (%.2f)", r.e.followNow());
        CHECK (std::fabs (r.e.foldNow() - (0.8f - 0.5f * r.e.followNow())) < 0.02f, "and closes the fold with a negative Amount (%.2f)", r.e.foldNow());
        p.followRelease = presets::releaseKnob (200.0f);
        Run q (SR, p);
        q.go (tone);
        const float top = q.e.followNow();
        long n = 0;
        while (q.e.followNow() > 0.1f * top && n < 96000) { q.go (nullptr, nullptr, 32); n += 32; }
        CHECK (std::fabs ((double) n / 48.0 - 200.0) < 20.0, "Release 200 ms: a tenth after %.0f ms", (double) n / 48.0);
        Params s = p; s.followListen = ListenSide;
        Run z (SR, s);
        z.go (nullptr, &tone, tone.size());
        CHECK (z.e.followNow() > 0.8f, "the Follower listens to the side chain (%.2f)", z.e.followNow());
    }
    // Strike and Follower on Bias: the octave appears with the envelope
    {
        Params p; p.shape = ShRound; p.fold = 0.7f; p.strikeOpens = 0.0f; p.biasMod = BiasModStrike; p.biasModAmount = 1.0f; p.strikeDecay = 1.0f;
        Run r (SR, p);
        const V in = sine (220.0, 0.2, 0.4);
        r.go (in);
        const double before = amplitudeAt (r.l, 9600, 19200, 440.0);
        r.e.noteOn (60, 1.0f);
        r.l.clear();
        r.go (in);
        CHECK (before < 1e-4 && amplitudeAt (r.l, 480, 9600, 440.0) > 0.03, "a strike moves the Bias (even harmonics %.1e, then %.3f)", before, amplitudeAt (r.l, 480, 9600, 440.0));
    }
    // the side chain as Fold mod, at audio rate: sidebands
    {
        Params p; p.shape = ShTriangle; p.fold = 0.5f; p.foldMod = FoldModSide; p.foldModAmount = 0.15f;
        Run r (SR, p);
        const V a = sine (2000.0, 0.2, 1.0), b = sine (300.0, 0.355, 1.0);
        r.go (a, &b);
        const double side1 = amplitudeAt (r.l, 12000, 47000, 2300.0), mid = amplitudeAt (r.l, 12000, 47000, 2000.0);
        CHECK (side1 / mid > 0.05, "the side chain moves the fold level at audio rate (sidebands %.2f of the tone)", side1 / mid);
    }
    std::printf ("modulation: LFO rates and shapes, Follower times, all destinations\n");
}

// ------------------------------------------------------------------------------------------------ 7. stereo, the note oscillator, the side chain standing in

static void testRouting()
{
    {
        Run r;
        const V a = sine (220.0, 0.3, 1.0), b = sine (330.0, 0.3, 1.0);
        r.go (&a, nullptr, a.size(), &b);
        CHECK (amplitudeAt (r.l, 12000, 47000, 330.0) < 1e-5 && amplitudeAt (r.r, 12000, 47000, 220.0) < 1e-5, "left and right are folded separately");
    }
    for (int note : { 36, 60, 69, 96 })
        for (int src : { InNoteSine, InNoteTri })
        {
            Params p; p.inSource = src; p.fold = 0.5f; p.strikeOpens = 0.0f;
            Run r (SR, p);
            r.e.noteOn (note, 1.0f);
            r.silent (1.2);
            const double hz = 440.0 * std::pow (2.0, (note - 69) / 12.0);
            const double at = amplitudeAt (r.l, 9600, 57600, hz), off = amplitudeAt (r.l, 9600, 57600, hz * 1.06);
            CHECK (at > 0.05 && off < 0.05 * at, "the note oscillator plays note %d at %.1f Hz", note, hz);
        }
    // the side chain stands in for a silent track after 2 s; not while it is the outside sound
    const V side = sine (300.0, 0.3, 3.0);
    for (int out : { OutsideOff, OutsideSide })
    {
        Params p; p.outside = out;
        Run r (SR, p);
        r.go (nullptr, &side, side.size());
        CHECK (r.e.sidechainFeeding() == (out == OutsideOff) && rmsOf (r.l, 120000, 144000) > 0.05, "side chain only, outside %d: stands in %d, heard %.3f", out, (int) r.e.sidechainFeeding(), rmsOf (r.l, 120000, 144000));
    }
    { Params p; p.inSource = InSide; Run r (SR, p); r.go (nullptr, &side, 24000); CHECK (rmsOf (r.l, 9600, 24000) > 0.05, "Source Side chain: heard at once"); }
    // Mix 0: the dry sound, delayed by the latency, at every Quality and rate
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int q = 0; q < 3; ++q)
        {
            Params p; p.mix = 0.0f; p.quality = q; p.limit = false;
            Run r (sr, p);
            const V in = sine (1000.0, 0.4, 0.3, sr);
            r.go (in);
            double e = 0.0;
            const size_t late = (size_t) r.e.latencySamples();
            for (size_t i = 4000; i < in.size() - late; ++i) e = std::max (e, (double) std::fabs (r.l[i + late] - in[i]));
            CHECK (e < 1.0e-3, "Mix 0 at %.0f Hz, Quality %d: the dry sound, %zu samples late (error %.1e)", sr, q, late, e);
        }
    std::printf ("routing: stereo, note oscillator, side chain, dry path at every rate and Quality\n");
}

// ------------------------------------------------------------------------------------------------ 8. clicks and robustness

// The largest step of the output's fine detail (above about 6 kHz), for a low sine: clicks stand out of it.
static double clickiness (const V& v, size_t a, size_t b)
{
    double m = 0.0;
    for (size_t i = a + 3; i < std::min (b, v.size()); ++i) m = std::max (m, (double) std::fabs (v[i] - 3.0f * v[i - 1] + 3.0f * v[i - 2] - v[i - 3]));
    return m;
}

static void testClicks()
{
    struct Flip { const char* name; std::function<void (Params&, bool)> set; };
    const std::vector<Flip> flips = {
        { "Source",        [] (Params& p, bool b) { p.inSource = b ? InNoteSine : InTrack; } },
        { "Gain",          [] (Params& p, bool b) { p.gain = b ? 0.7f : 0.5f; } },
        { "Drive",         [] (Params& p, bool b) { p.drive = b; } },
        { "Drive Place",   [] (Params& p, bool b) { p.drive = true; p.drivePlace = b ? 1 : 0; } },
        { "Fold",          [] (Params& p, bool b) { p.fold = b ? 0.75f : 0.6f; } },
        { "Shape",         [] (Params& p, bool b) { p.shape = b ? ShRound : ShBody; } },
        { "Fold mod",      [] (Params& p, bool b) { p.foldMod = b ? FoldModLfo : FoldModOff; p.lfoRate = 0.0f; } },
        { "Bias",          [] (Params& p, bool b) { p.bias = b ? 0.4f : -0.4f; } },
        { "Bias switch",   [] (Params& p, bool b) { p.bias = 0.4f; p.biasSets = b ? 1 : 0; } },
        { "Outside",       [] (Params& p, bool b) { p.outside = b ? OutsideSub : OutsideOff; } },
        { "Bias mod",      [] (Params& p, bool b) { p.biasMod = b ? BiasModFollower : BiasModOff; } },
        { "Level",         [] (Params& p, bool b) { p.level = b ? 0.75f : 0.6f; } },
        { "Mix",           [] (Params& p, bool b) { p.mix = b ? 1.0f : 0.2f; } },
        { "Limit",         [] (Params& p, bool b) { p.limit = b; } },
    };
    const V in = sine (55.0, 0.25, 1.6);
    double worst = 0.0;
    for (const auto& f : flips)
    {
        Params p; p.fold = 0.6f;
        // the steady sound at both settings, then the switch flipped every 0.1 s
        double steady = 0.0;
        for (bool b : { false, true })
        {
            Params q = p; f.set (q, b);
            Run r (SR, q);
            r.e.noteOn (33, 1.0f);
            r.go (in);
            steady = std::max (steady, clickiness (r.l, 48000, 76000));
        }
        Run r (SR, p);
        r.e.noteOn (33, 1.0f);
        r.each = [&] (long at, Run& x) { f.set (x.p, (at / 4800) % 2 == 1); };
        r.go (in);
        const double moved = clickiness (r.l, 48000, 76000);
        worst = std::max (worst, moved);
        // a hard click of the output's size would be about 0.3
        CHECK (moved < 0.006 + 2.0 * steady, "%s flipped while a low sine plays: no click (%.4f, steady %.4f)", f.name, moved, steady);
    }
    // Quality: fades, no click, the same latency
    {
        Run r;
        const int late = r.e.latencySamples();
        r.each = [&] (long at, Run& x) { x.p.quality = (int) (at / 9600) % 3; x.p.fold = 0.6f; };
        r.go (in);
        CHECK (clickiness (r.l, 12000, 76000) < 0.01 && r.e.latencySamples() == late, "Quality changed while playing: no click (%.4f), latency still %d", clickiness (r.l, 12000, 76000), late);
    }
    std::printf ("clicks: %zu controls and Quality flipped on a low sine, worst %.4f\n", flips.size(), worst);
}

static Params randomParams()
{
    auto u = [] { return (float) (0.5 + 0.5 * rnd()); };
    auto n = [&] (int k) { return std::min (k - 1, (int) (u() * (float) k)); };
    Params p;
    p.inSource = n (kNumInSources); p.gain = u(); p.drive = n (2); p.drivePlace = n (2); p.fold = u(); p.shape = n (4);
    p.foldMod = n (kNumFoldMods); p.foldModAmount = 2.0f * u() - 1.0f; p.biasSets = n (2); p.bias = 2.0f * u() - 1.0f;
    p.outside = n (kNumOutsides); p.biasMod = n (kNumBiasMods); p.biasModAmount = 2.0f * u() - 1.0f;
    p.strikeBy = n (kNumStrikeBy); p.burst = n (8); p.spacing = u(); p.strikeDecay = u(); p.strikeOpens = u(); p.threshold = -60.0f * u();
    p.velocity = n (2); p.strike = n (2); p.lfoRate = u(); p.lfoShape = n (kNumLfoShapes); p.lfoSync = n (2);
    p.followListen = n (2); p.followSense = u(); p.followAttack = u(); p.followRelease = u();
    p.level = u(); p.mix = u(); p.limit = n (2); p.quality = n (3);
    return p;
}

static void testRobust()
{
    double top = 0.0, topLimited = 0.0;
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        const V in = pink (4.0, 3u, 0.25), side = drums (2, 1.0);
        Run r (sr);
        bool ok = true;
        r.each = [&] (long at, Run& x)
        {
            const Params q = randomParams();
            // move a few settings at a time, every block
            Params& p = x.p;
            switch ((at / 32) % 7)
            {
                case 0: { const int keep = p.quality; p = q; p.quality = keep; break; }
                case 1: p.fold = q.fold; p.bias = q.bias; break;
                case 2: p.shape = q.shape; p.drive = q.drive; break;
                case 3: p.outside = q.outside; p.foldMod = q.foldMod; break;
                case 4: p.gain = q.gain; p.level = q.level; break;
                case 5: x.e.noteOn (24 + (int) (at % 90), 0.7f); break;
                default: p.strike = q.strike; if (at % 14336 < 224) p.quality = q.quality; break;   // (rarely: it fades)
            }
        };
        r.go (in, &side);
        for (size_t i = 0; i < r.l.size(); ++i) if (! std::isfinite (r.l[i]) || ! std::isfinite (r.r[i])) ok = false;
        top = std::max (top, std::max (peakOf (r.l), peakOf (r.r)));
        CHECK (ok && top < 32.0, "random settings every 32 samples at %.0f Hz: finite and bounded (%.2f)", sr, top);
    }
    // with Limit on, nothing passes full scale (a hair more after the down-sampling filter), however hard it is pushed
    for (int s = 0; s < 4; ++s)
    {
        Params p; p.shape = s; p.gain = 1.0f; p.level = 1.0f; p.fold = 1.0f; p.bias = 0.7f; p.drive = true; p.drivePlace = DriveOutput;
        topLimited = std::max (topLimited, peakOf (through (drums (2, 1.0), p)));
    }
    CHECK (topLimited < 1.25, "Limit holds everything near full scale at +24 dB Gain and +12 dB Level (%.2f)", topLimited);
    std::printf ("held random settings at five sample rates: finite, max %.2f; Limit holds +36 dB of push to %.2f\n", top, topLimited);
}

// ------------------------------------------------------------------------------------------------ 9. presets

static double presetLift (int i, const Params& p)
{
    static const V mats[3] = { pink (8.0, 77u), drums (4, 0.7), bass (8.0) };
    static const double loud[3] = { loudness (mats[0]), loudness (mats[1]), loudness (mats[2]) };
    auto host = [] (long at, Run& x) { x.e.setTransport (120.0, true, (double) at / SR * 2.0); };
    if (presets::kInfo[i].byNotes)
    {
        Run r (SR, p);
        r.each = [&] (long at, Run& x)
        {
            host (at, x);
            // the bass line's notes, two octaves up for the note oscillator, one every half second
            if (at % 24000 == 0) x.e.noteOn (kBassNotes[(at / 24000) % 8] + 12, 0.8f);
        };
        r.silent (8.0);
        return loudness (r.l) - loud[2];
    }
    double a = 0.0;
    for (int m = 0; m < 3; ++m)
    {
        Run r (SR, p);
        r.each = host;
        const V& side = mats[2];
        r.go (mats[m], p.outside == OutsideSide ? &side : nullptr);
        a += (loudness (r.l) - loud[m]) / 3.0;
    }
    return a;
}

static void match()
{
    std::printf ("    inline constexpr float kLevelDb[kNumPresets] = { 0.0f");
    for (int i = 1; i < presets::kNumPresets; ++i)
    {
        double db = 0.0;
        for (int k = 0; k < 6; ++k)
        {
            Params p = presets::presetBase (i, Params());
            p.level = presets::levelKnobFor ((float) db);
            db = std::clamp (db - presetLift (i, p), -30.0, 12.0);
        }
        std::printf (", %.1ff", db);
    }
    std::printf (" };\n");
}

static void testPresets()
{
    double worst = 0.0;
    for (int i = 0; i < presets::kNumPresets; ++i)
    {
        Params keep; keep.quality = 2;
        const Params p = presets::presetParams (i, keep);
        CHECK (p.quality == 2, "preset %s keeps Quality", presets::kInfo[i].name);
        const double v = presetLift (i, presets::presetParams (i, Params()));
        const double limit = i == 0 ? 2.0 : 1.0;
        if (i > 0) worst = std::max (worst, std::fabs (v));
        CHECK (std::fabs (v) < limit, "preset %s: %.2f dB from the material's loudness (limit %.0f)", presets::kInfo[i].name, v, limit);
        std::printf ("preset %2d %-20s %+.2f dB\n", i, presets::kInfo[i].name, v);
        Run r (SR, p);
        r.each = [] (long at, Run& x) { x.e.setTransport (120.0, true, (double) at / SR * 2.0); if (at % 12000 == 0) x.e.noteOn (40 + (int) (at / 12000), 1.0f); };
        r.go (drums (2, 1.0));
        CHECK (peakOf (r.l) < 1.1, "preset %s never passes full scale with a loud track (%.2f)", presets::kInfo[i].name, peakOf (r.l));
    }
    std::printf ("presets: %d level matched, worst %.2f dB (limit 1)\n", presets::kNumPresets, worst);
}

// ------------------------------------------------------------------------------------------------ 10. CPU

static void testCpu()
{
    double pct[3] = {};
    const V in = drums (4, 0.9), side = bass (9.0);
    for (int q = 0; q < 3; ++q)
    {
        double worst = 0.0;
        for (int which = 0; which < 3; ++which)
        {
            Params p; p.quality = q; p.fold = 0.8f; p.drive = true; p.drivePlace = which == 1 ? DriveOutput : DriveInput;
            p.shape = which == 1 ? ShSoft : ShBody; p.bias = 0.3f; p.outside = OutsideSide;
            p.foldMod = which == 2 ? FoldModFollower : FoldModSide; p.foldModAmount = 0.2f;
            p.biasMod = BiasModLfo; p.strikeBy = StrikeTrackHits; p.burst = 7; p.gain = 0.7f;
            if (which == 2) { p.inSource = InNoteTri; p.outside = OutsideSub; }
            double best = 1.0e9;
            for (int rep = 0; rep < 3; ++rep)
            {
                Run r (SR, p);
                const auto t0 = std::chrono::steady_clock::now();
                r.go (in, &side);
                best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
            }
            worst = std::max (worst, 100.0 * best / ((double) in.size() / SR));
        }
        pct[q] = worst;
    }
    std::printf ("ENGINE-CPU: worst case with everything running (stereo, Drive, the outside sound, the side chain moving the fold at audio rate, LFO, Follower, bursts), %% of one core at 48 kHz: 2x %.2f (limit 6), 4x %.2f (limit 10), 8x %.2f (limit 18)\n", pct[0], pct[1], pct[2]);
    CHECK (pct[0] < 6.0 && pct[1] < 10.0 && pct[2] < 18.0, "CPU limits (2x 6%%, 4x 10%%, 8x 18%%): %.2f, %.2f, %.2f", pct[0], pct[1], pct[2]);
}

int main (int argc, char** argv)
{
    if (argc > 1 && std::strcmp (argv[1], "--fit") == 0) { fit(); return 0; }
    if (argc > 1 && std::strcmp (argv[1], "--match") == 0) { match(); return 0; }
    if (argc > 1 && std::strcmp (argv[1], "--probe") == 0)
    {
        for (int s = 0; s < 4; ++s) for (int d = 1; d < 3; ++d) { Params p; p.shape = s; p.fold = 1.0f; p.quality = 0; p.limit = false; setDrive (p, d); std::printf ("2x shape %d drive %d: %.1f\n", s, d, aliasDb (p, 1000.0)); }
        for (double pk : { 0.25, 0.5, 0.7, 1.0 }) { Sound m { "", drums (2, pk), 0 }; m.loud = loudness (m.x); std::printf ("drums peak %.2f (%.1f LUFS): first load %+.1f dB, Drive %+.1f\n", pk, m.loud, lift (m, Params()), [&] { Params p; p.drive = true; return lift (m, p); }()); }
        for (double rm : { 0.03, 0.06, 0.12, 0.25 }) { Sound m { "", pink (3.0, 9u, rm), 0 }; m.loud = loudness (m.x); std::printf ("pink %.1f dB rms: first load %+.1f dB\n", dB (rm), lift (m, Params())); }
        return 0;
    }
    testShapes();
    testLoudness();
    testAliasing();
    testBias();
    testDrive();
    testStrike();
    testModulation();
    testRouting();
    testClicks();
    testRobust();
    testPresets();
    testCpu();
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
