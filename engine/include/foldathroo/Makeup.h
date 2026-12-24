// foldathroo engine: the automatic loudness make-up (dB), by fold shape, Drive (off, on the input, on the output) and the
// place of the fader (0, 10 .. 100%). Measured, not guessed: "foldathroo_engine_test --fit" folds the five test sounds (a
// sine, a triangle, a drum loop, a bass line, pink noise), measures the loudness (K-weighted, as loudness meters do) and
// prints this table. It keeps the fader's fade towards silence, but once a sound folds it comes out as loud as it went in,
// on average over the five sounds, whichever shape or Drive is chosen.

#pragma once
#include <algorithm>

namespace fd
{
    inline constexpr int kMakeupSteps = 11;
    inline constexpr float kMakeup[4][3][kMakeupSteps] = {
        {   // Triangle: Drive off, on the input, on the output
          { 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.63f, 1.49f, 2.60f, 2.78f },
          { 5.86f, 5.86f, 5.86f, 5.86f, 5.86f, 5.86f, 5.87f, 1.55f, 2.07f, 2.27f, 2.76f },
          { 7.92f, 7.91f, 7.90f, 7.85f, 7.64f, 6.94f, 5.09f, 3.43f, 4.25f, 5.21f, 5.44f } },
        {   // Round: Drive off, on the input, on the output
          { 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 2.33f, 3.18f, 4.22f, 4.42f },
          { 5.86f, 5.86f, 5.86f, 5.85f, 5.81f, 5.64f, 4.88f, 3.24f, 3.79f, 3.96f, 4.40f },
          { 7.92f, 7.91f, 7.88f, 7.76f, 7.34f, 6.14f, 3.86f, 4.30f, 5.08f, 5.98f, 6.20f } },
        {   // Body: Drive off, on the input, on the output
          { 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 2.32f, 2.56f, 3.14f, 3.28f },
          { 5.86f, 5.86f, 5.86f, 5.85f, 5.81f, 5.64f, 4.88f, 3.40f, 2.76f, 3.29f, 4.09f },
          { 7.92f, 7.91f, 7.88f, 7.76f, 7.34f, 6.14f, 3.86f, 4.30f, 4.62f, 5.11f, 5.28f } },
        {   // Soft: Drive off, on the input, on the output
          { 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 2.04f, 2.84f, 3.42f, 2.70f },
          { 5.86f, 5.86f, 5.86f, 5.85f, 5.82f, 5.68f, 5.07f, 3.91f, 2.98f, 1.70f, 0.64f },
          { 7.92f, 7.91f, 7.88f, 7.79f, 7.43f, 6.37f, 4.21f, 4.12f, 4.86f, 5.72f, 5.58f } },
    };
    inline float makeupDb (int shape, int driveState, float pos)
    {
        const float u = std::clamp (pos, 0.0f, 1.0f) * (float) (kMakeupSteps - 1);
        const int i = std::min ((int) u, kMakeupSteps - 2);
        const auto& row = kMakeup[shape][driveState];
        return row[i] + (row[i + 1] - row[i]) * (u - (float) i);
    }
} // namespace fd
