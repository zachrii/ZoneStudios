#pragma once
// High-quality sample reading: windowed-sinc interpolation with anti-aliasing when pitching up.
// Used wherever audio is played at a different speed or sample rate (playlist clips, the sampler, offline pitch/resample).
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>

namespace interp
{
using namespace juce;
constexpr int kHalf = 12;          // taps each side (24-tap kernel: flat to ~0.42 x sample rate at normal speed)
constexpr int kTaps = 2 * kHalf;
constexpr int kRes = 128;          // kernel phases per sample
// Cutoffs (fraction of the source's Nyquist) for pitched-up reads: each table cuts what would alias at that speed.
constexpr std::array<double, 7> kCuts { 1.0, 0.8, 0.65, 0.5, 0.4, 0.32, 0.25 };

inline double kaiser (double u)    // Kaiser window, beta 6, u in [0, 1]
{
    auto i0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 24; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
    constexpr double beta = 6.0;
    return u >= 1 ? 0.0 : i0 (beta * std::sqrt (1 - u * u)) / i0 (beta);
}

struct Kernel
{
    using Row = std::array<float, kTaps>;
    std::array<std::array<Row, kRes + 1>, kCuts.size()> phase {};   // each row sums to 1, so a steady level stays the same
    Kernel()
    {
        for (size_t c = 0; c < kCuts.size(); ++c)
            for (int p = 0; p <= kRes; ++p)
            {
                double sum = 0; std::array<double, kTaps> r {};
                for (int m = 0; m < kTaps; ++m)
                {
                    const double x = (m + 1 - kHalf) - (double) p / kRes, y = MathConstants<double>::pi * kCuts[c] * x;
                    r[(size_t) m] = (std::abs (y) < 1e-9 ? 1.0 : std::sin (y) / y) * kaiser (std::abs (x) / kHalf);
                    sum += r[(size_t) m];
                }
                for (int m = 0; m < kTaps; ++m) phase[c][(size_t) p][(size_t) m] = (float) (r[(size_t) m] / sum);
            }
    }
};

// Built once (about 90 KB); call warm() from the message thread at startup so the audio thread never builds it.
inline const Kernel& kernel() { static const Kernel k; return k; }
inline void warm() { (void) kernel(); }

// Reads d[pos] (fractional). `step` = source samples advanced per output sample; above 1 a lower cutoff stops aliasing.
inline float read (const float* d, int len, double pos, double step = 1.0)
{
    const int i = (int) std::floor (pos);
    const double f = pos - i;
    step = std::abs (step);
    if (step <= 1.0 && (f < 1e-7 || f > 1.0 - 1e-7))      // exactly on a sample (same rate, no pitch): nothing to interpolate
    {
        const int j = f < 0.5 ? i : i + 1;
        return isPositiveAndBelow (j, len) ? d[j] : 0.0f;
    }
    size_t c = 0;
    while (c + 1 < kCuts.size() && kCuts[c] * step > 1.0001) ++c;
    const auto& rows = kernel().phase[c];
    const double pf = f * kRes; const int p = (int) pf; const float fr = (float) (pf - p);
    const float* a = rows[(size_t) p].data(); const float* b = rows[(size_t) p + 1].data();
    const int first = i + 1 - kHalf;
    float acc = 0.0f;
    if (first >= 0 && first + kTaps <= len)          // the common case: no bounds checks, vectorises
    {
        const float* s = d + first;
        for (int m = 0; m < kTaps; ++m) acc += s[m] * (a[m] + (b[m] - a[m]) * fr);
    }
    else
        for (int m = 0; m < kTaps; ++m) if (isPositiveAndBelow (first + m, len)) acc += d[first + m] * (a[m] + (b[m] - a[m]) * fr);
    return acc;
}

// 16-bit exports: TPDF dither (+-1 LSB) so quiet tails fade into soft noise instead of grainy distortion.
struct Dither
{
    Random rng { 0x5eed };
    void apply (AudioBuffer<float>& b, int n)
    {
        constexpr float lsb = 1.0f / 32768.0f;
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            float* p = b.getWritePointer (c);
            for (int i = 0; i < n; ++i) p[i] += (rng.nextFloat() - rng.nextFloat()) * lsb;
        }
    }
};
}
