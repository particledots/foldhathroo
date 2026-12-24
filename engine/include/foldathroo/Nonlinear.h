// foldathroo engine: the fold shapes, the overdrive and the output limiter, all band-limited.
//
// Each stage is a function f(x) with a known antiderivative F(x) (the area under it). First-order antiderivative
// anti-aliasing (ADAA; the method of COMPLICATOR's Nonlinear.h) replaces f(x[n]) by the average of f over the straight
// line between the previous and the current input sample:
//
//        y[n] = (F(x[n]) - F(x[n-1])) / (x[n] - x[n-1])
//
// On top of the oversampling this rounds the corners, so far less of their harmonics fold back into the audible range.
// It adds half an oversampled sample of delay. The maths is done in double precision. Header only.

#pragma once
#include <cmath>

namespace fd
{
namespace nl
{
    // Triangle fold (COMPLICATOR's TriFold): f(x) = x while |x| <= 1, then mirrored back at +-1, again at +-3, and so on.
    struct TriFold
    {
        static double f (double x)
        {
            double u = x + 1.0;
            u -= 4.0 * std::floor (u * 0.25);          // 0 <= u < 4
            const double v = u - 1.0;                   // -1 <= v < 3
            return v <= 1.0 ? v : 2.0 - v;
        }
        static double F (double x)                     // the area over one period is zero, so F has the same period
        {
            double u = x + 1.0;
            u -= 4.0 * std::floor (u * 0.25);
            const double v = u - 1.0;
            return v <= 1.0 ? 0.5 * v * v : 0.5 + 2.0 * (v - 1.0) - 0.5 * (v * v - 1.0);
        }
    };

    // The fold shapes. Triangle is COMPLICATOR's. The three rounder ones are foldathroo's own designs (the module's curve
    // is not published): an odd curve given by its turning points (x, y) on the positive side, with smooth cubic pieces
    // between them, so no corner anywhere; after the last point the last two pieces repeat for ever.
    //   Round: folds the whole way back, round corners.
    //   Body:  folds only part of the way back, so the wave keeps its low end.
    //   Soft:  every fold is wider and shallower than the one before (the first five; then it keeps repeating).
    // (The last point's height must equal the last but two's, so the repeats join up.)
    inline constexpr int kNumShapes = 4;
    struct Table { int n; double x[7], y[7]; };
    inline constexpr Table kTables[kNumShapes] = {
        { 3, { 0.0, 1.0, 3.0 }, { 0.0, 1.0, -1.0 } },                                                       // (Triangle: not used)
        { 6, { 0.0, 1.0, 3.0, 5.0, 7.0, 9.0 }, { 0.0, 1.0, -1.0, 1.0, -1.0, 1.0 } },                        // Round
        { 7, { 0.0, 1.0, 2.2, 3.4, 4.6, 5.8, 7.0 }, { 0.0, 1.0, 0.2, 0.92, 0.28, 1.0, 0.28 } },             // Body
        { 7, { 0.0, 1.1, 3.3, 5.9, 8.9, 12.2, 15.7 }, { 0.0, 1.0, -0.8, 0.66, -0.56, 0.5, -0.56 } },        // Soft
    };

    struct Fold
    {
        int shape = 2;

        double f (double x) const
        {
            if (shape == 0) return TriFold::f (x);
            const Table& T = kTables[shape];
            double a = std::fabs (x);
            if (! (a < 1.0e9)) return 0.0;               // (broken input)
            double periods;
            const int i = piece (T, a, periods);
            double y;
            if (i == 1) { const double t = a / T.x[1]; y = T.y[1] * (1.5 * t - 0.5 * t * t * t); }
            else
            {
                const double t = (a - T.x[i - 1]) / (T.x[i] - T.x[i - 1]);
                y = T.y[i - 1] + (T.y[i] - T.y[i - 1]) * t * t * (3.0 - 2.0 * t);
            }
            return x < 0.0 ? -y : y;
        }
        double F (double x) const
        {
            if (shape == 0) return TriFold::F (x);
            const Table& T = kTables[shape];
            double a = std::fabs (x);
            if (! (a < 1.0e9)) return 0.0;               // (broken input)
            double periods;
            const int i = piece (T, a, periods);
            double area = periods * (areaOf (T, T.n - 1) + areaOf (T, T.n - 2));
            for (int k = 1; k < i; ++k) area += areaOf (T, k);
            if (i == 1) { const double t2 = (a / T.x[1]) * (a / T.x[1]); return area + T.y[1] * T.x[1] * (0.75 * t2 - 0.125 * t2 * t2); }
            const double h = T.x[i] - T.x[i - 1], t = (a - T.x[i - 1]) / h;
            return area + h * (T.y[i - 1] * t + (T.y[i] - T.y[i - 1]) * t * t * t * (1.0 - 0.5 * t));
        }

    private:
        // The area under piece k (between points k - 1 and k).
        static double areaOf (const Table& T, int k)
        {
            return k == 1 ? 0.625 * T.y[1] * T.x[1] : 0.5 * (T.y[k] + T.y[k - 1]) * (T.x[k] - T.x[k - 1]);
        }
        // Which piece 'a' is in; past the last point 'a' is brought back by whole repeats of the last two pieces.
        static int piece (const Table& T, double& a, double& periods)
        {
            periods = 0.0;
            const double last = T.x[T.n - 1], from = T.x[T.n - 3];
            if (a >= last)
            {
                const double len = last - from;
                periods = std::floor ((a - from) / len);
                a -= periods * len;
            }
            int i = 1;
            while (i < T.n - 1 && a > T.x[i]) ++i;
            return i;
        }
    };

    // tanh: the overdrive.
    struct Tanh
    {
        double f (double x) const { return std::tanh (x); }
        double F (double x) const          // log (cosh x), written so it never overflows
        {
            const double a = std::fabs (x);
            return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994530942;
        }
    };

    // A soft knee (the output's Limit, from PEDWAR by way of Resona 0-47): exactly linear up to 'knee', then a smooth bend
    // up to a flat ceiling of knee + bend, reached at knee + 2 * bend. The slope never jumps.
    struct Knee
    {
        double knee = 0.6, bend = 0.4;     // ceiling 1.0

        double f (double x) const
        {
            const double a = std::fabs (x);
            double y;
            if (a <= knee) y = a;
            else if (a < knee + 2.0 * bend) { const double u = a - knee; y = knee + u - u * u / (4.0 * bend); }
            else y = knee + bend;
            return x < 0.0 ? -y : y;
        }
        double F (double x) const
        {
            const double a = std::fabs (x), t = knee, c = bend;
            if (a <= t) return 0.5 * a * a;
            if (a < t + 2.0 * c) { const double u = a - t; return 0.5 * t * t + t * u + 0.5 * u * u - u * u * u / (12.0 * c); }
            const double top = 0.5 * t * t + 2.0 * t * c + (4.0 / 3.0) * c * c;
            return top + (t + c) * (a - t - 2.0 * c);
        }
    };

    // A stage that is switched off is "unprimed": the first sample after switching it on starts its memory afresh.
    template <class Fn>
    struct Adaa1
    {
        Fn fn;
        double xp = 0.0, Fp = 0.0;
        bool primed = false;

        void unprime() { primed = false; }

        double next (double x)
        {
            const double Fx = fn.F (x);
            if (! primed) { xp = x; Fp = Fx; primed = true; return fn.f (x); }
            const double dx = x - xp;
            const double y = (std::fabs (dx) < 1.0e-6) ? fn.f (0.5 * (x + xp)) : (Fx - Fp) / dx;
            xp = x;
            Fp = Fx;
            return y;
        }
    };
} // namespace nl
} // namespace fd
