// Zone Studios - offline audio processing used by Zone Edit and the Remix tool:
// gain/fades/reverse/DC, WSOLA time-stretch, pitch shift, BPM + transient detection, spectral denoise, rough stem split
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>

namespace zs::ops
{
using namespace juce;

inline void normalize (AudioBuffer<float>& b, int s0, int s1, float targetDb = -0.3f)
{
    float pk = 0;
    for (int c = 0; c < b.getNumChannels(); ++c) pk = jmax (pk, b.getMagnitude (c, s0, s1 - s0));
    if (pk > 1e-6f) for (int c = 0; c < b.getNumChannels(); ++c) b.applyGain (c, s0, s1 - s0, Decibels::decibelsToGain (targetDb) / pk);
}
inline void gain (AudioBuffer<float>& b, int s0, int s1, float g) { for (int c = 0; c < b.getNumChannels(); ++c) b.applyGain (c, s0, s1 - s0, g); }
inline void fade (AudioBuffer<float>& b, int s0, int s1, bool in)
{
    const int n = jmax (1, s1 - s0);
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) n, g = in ? t * t : (1 - t) * (1 - t);
            b.setSample (c, s0 + i, b.getSample (c, s0 + i) * g);
        }
}
inline void reverse (AudioBuffer<float>& b, int s0, int s1) { for (int c = 0; c < b.getNumChannels(); ++c) std::reverse (b.getWritePointer (c) + s0, b.getWritePointer (c) + s1); }
inline void silence (AudioBuffer<float>& b, int s0, int s1) { for (int c = 0; c < b.getNumChannels(); ++c) b.clear (c, s0, s1 - s0); }
inline void invert (AudioBuffer<float>& b, int s0, int s1) { gain (b, s0, s1, -1.0f); }
inline void removeDC (AudioBuffer<float>& b, double sr)
{
    const float a = std::exp (-2.0f * MathConstants<float>::pi * 8.0f / (float) sr);
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        float* d = b.getWritePointer (c); float x1 = 0, y1 = 0;
        for (int i = 0; i < b.getNumSamples(); ++i) { const float y = d[i] - x1 + a * y1; x1 = d[i]; y1 = y; d[i] = y; }
    }
}
inline void toMono (AudioBuffer<float>& b)
{
    if (b.getNumChannels() < 2) return;
    for (int i = 0; i < b.getNumSamples(); ++i) { const float m = (b.getSample (0, i) + b.getSample (1, i)) * 0.5f; b.setSample (0, i, m); b.setSample (1, i, m); }
}
inline void swapLR (AudioBuffer<float>& b)
{
    if (b.getNumChannels() < 2) return;
    for (int i = 0; i < b.getNumSamples(); ++i) { const float l = b.getSample (0, i); b.setSample (0, i, b.getSample (1, i)); b.setSample (1, i, l); }
}
inline AudioBuffer<float> range (const AudioBuffer<float>& b, int s0, int s1)
{
    AudioBuffer<float> out (b.getNumChannels(), jmax (1, s1 - s0));
    for (int c = 0; c < b.getNumChannels(); ++c) out.copyFrom (c, 0, b, c, s0, s1 - s0);
    return out;
}
inline AudioBuffer<float> without (const AudioBuffer<float>& b, int s0, int s1)
{
    const int n = b.getNumSamples() - (s1 - s0);
    AudioBuffer<float> out (b.getNumChannels(), jmax (1, n));
    for (int c = 0; c < b.getNumChannels(); ++c) { out.copyFrom (c, 0, b, c, 0, s0); out.copyFrom (c, s0, b, c, s1, b.getNumSamples() - s1); }
    return out;
}

// ---------------------------------------------------------------- WSOLA time stretch (ratio > 1 = longer / slower)
inline AudioBuffer<float> timeStretch (const AudioBuffer<float>& in, double sr, double ratio)
{
    const int chs = in.getNumChannels(), n = in.getNumSamples();
    const int win = (int) (sr * 0.046), hopS = win / 2, tol = (int) (sr * 0.012);
    const double hopA = hopS / ratio;
    const int outLen = (int) (n * ratio) + win;
    AudioBuffer<float> out (chs, outLen); out.clear();
    std::vector<float> w ((size_t) win), norm ((size_t) outLen, 0.0f);
    for (int i = 0; i < win; ++i) w[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * i / (float) win);
    auto mono = [&] (int i) { float s = 0; for (int c = 0; c < chs; ++c) s += in.getSample (c, jlimit (0, n - 1, i)); return s; };
    int prevPos = 0;
    for (int k = 0; ; ++k)
    {
        const int outPos = k * hopS;
        if (outPos + win >= outLen) break;
        const int nominal = (int) (k * hopA);
        if (nominal >= n) break;
        int best = nominal;
        if (k > 0)
        {
            // find the position near 'nominal' whose start best continues the previous grain
            const int natural = prevPos + hopS;
            double bestScore = -1e30;
            for (int d = -tol; d <= tol; d += 2)
            {
                const int cand = nominal + d;
                if (cand < 0 || cand + win >= n) continue;
                double sc = 0;
                for (int i = 0; i < hopS; i += 4) sc += mono (cand + i) * mono (natural + i);
                if (sc > bestScore) { bestScore = sc; best = cand; }
            }
        }
        for (int c = 0; c < chs; ++c)
        {
            float* o = out.getWritePointer (c);
            for (int i = 0; i < win; ++i) o[outPos + i] += in.getSample (c, jlimit (0, n - 1, best + i)) * w[(size_t) i];
        }
        for (int i = 0; i < win; ++i) norm[(size_t) (outPos + i)] += w[(size_t) i];
        prevPos = best;
    }
    for (int c = 0; c < chs; ++c) { float* o = out.getWritePointer (c); for (int i = 0; i < outLen; ++i) if (norm[(size_t) i] > 0.1f) o[i] /= norm[(size_t) i]; }
    out.setSize (chs, jmax (1, (int) (n * ratio)), true);
    return out;
}
inline AudioBuffer<float> resample (const AudioBuffer<float>& in, double factor)    // factor > 1 = shorter / higher
{
    const int n = (int) (in.getNumSamples() / factor);
    AudioBuffer<float> out (in.getNumChannels(), jmax (1, n));
    for (int c = 0; c < in.getNumChannels(); ++c)
    {
        const float* s = in.getReadPointer (c);
        const int len = in.getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            const double p = i * factor; const int i0 = (int) p; const float f = (float) (p - i0);
            auto at = [&] (int k) { return s[jlimit (0, len - 1, k)]; };
            const float y0 = at (i0 - 1), y1 = at (i0), y2 = at (i0 + 1), y3 = at (i0 + 2);    // Catmull-Rom
            out.setSample (c, i, y1 + 0.5f * f * (y2 - y0 + f * (2 * y0 - 5 * y1 + 4 * y2 - y3 + f * (3 * (y1 - y2) + y3 - y0))));
        }
    }
    return out;
}
inline AudioBuffer<float> pitchShift (const AudioBuffer<float>& in, double sr, double semitones)
{
    const double r = std::pow (2.0, semitones / 12.0);
    return resample (timeStretch (in, sr, r), r);
}

// ---------------------------------------------------------------- analysis
inline std::vector<float> onsetEnvelope (const AudioBuffer<float>& b, double sr, int hop)
{
    std::vector<float> env;
    float prev = 0;
    for (int i = 0; i + hop < b.getNumSamples(); i += hop)
    {
        float e = 0;
        for (int c = 0; c < b.getNumChannels(); ++c) for (int k = 0; k < hop; ++k) { const float v = b.getSample (c, i + k); e += v * v; }
        e = std::log (1e-6f + e);
        env.push_back (jmax (0.0f, e - prev)); prev = e;
    }
    ignoreUnused (sr);
    return env;
}
inline double detectBPM (const AudioBuffer<float>& b, double sr)
{
    const int hop = (int) (sr * 0.01);
    auto env = onsetEnvelope (b, sr, hop);
    if (env.size() < 200) return 0;
    const double hopsPerSec = sr / hop;
    double bestBpm = 0, best = -1;
    for (double bpm = 60; bpm <= 200; bpm += 0.5)
    {
        const double lag = hopsPerSec * 60.0 / bpm;
        double acc = 0;
        for (size_t i = 0; i + (size_t) (lag * 4) + 2 < env.size(); ++i)
            for (int m = 1; m <= 4; ++m)
            {
                const double p = i + lag * m; const size_t i0 = (size_t) p; const float f = (float) (p - (double) i0);
                acc += env[i] * (env[i0] * (1 - f) + env[i0 + 1] * f) / m;
            }
        if (acc > best) { best = acc; bestBpm = bpm; }
    }
    while (bestBpm < 75) bestBpm *= 2;
    while (bestBpm > 175) bestBpm /= 2;
    return bestBpm;
}
// sample positions of hits (for slicing)
inline std::vector<int> detectTransients (const AudioBuffer<float>& b, double sr, float sensitivity = 0.5f)
{
    const int hop = (int) (sr * 0.005);
    auto env = onsetEnvelope (b, sr, hop);
    std::vector<int> pos;
    if (env.empty()) return pos;
    float mean = 0; for (float v : env) mean += v; mean /= (float) env.size();
    const float thr = mean * (1.5f + (1 - sensitivity) * 6.0f);
    const int minGap = (int) (0.07 * sr / hop);
    int last = -minGap;
    for (int i = 1; i + 1 < (int) env.size(); ++i)
        if (env[(size_t) i] > thr && env[(size_t) i] >= env[(size_t) i - 1] && env[(size_t) i] >= env[(size_t) i + 1] && i - last >= minGap)
        { pos.push_back (i * hop); last = i; }
    if (pos.empty() || pos.front() > (int) (0.02 * sr)) pos.insert (pos.begin(), 0);
    return pos;
}

// ---------------------------------------------------------------- spectral helpers
struct STFT
{
    static constexpr int order = 11, size = 1 << order, hop = size / 4;
    static constexpr float kScale = 1.0f / 1.5f;     // Hann^2 overlap at hop N/4 sums to 1.5
    // process every channel: fn (bins as complex, frame index) may change the spectrum
    template <typename Fn> static AudioBuffer<float> process (const AudioBuffer<float>& in, Fn&& fn)
    {
        dsp::FFT fft (order);
        std::vector<float> window ((size_t) size);
        for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * i / (float) size);
        AudioBuffer<float> out (in.getNumChannels(), in.getNumSamples()); out.clear();
        std::vector<dsp::Complex<float>> time ((size_t) size), freq ((size_t) size);
        for (int c = 0; c < in.getNumChannels(); ++c)
        {
            const float* s = in.getReadPointer (c); float* o = out.getWritePointer (c);
            for (int pos = -size; pos < in.getNumSamples(); pos += hop)
            {
                for (int i = 0; i < size; ++i) { const int k = pos + i; time[(size_t) i] = { (k >= 0 && k < in.getNumSamples() ? s[k] : 0.0f) * window[(size_t) i], 0.0f }; }
                fft.perform (time.data(), freq.data(), false);
                fn (freq, (pos + size) / hop);
                fft.perform (freq.data(), time.data(), true);
                for (int i = 0; i < size; ++i) { const int k = pos + i; if (k >= 0 && k < in.getNumSamples()) o[k] += time[(size_t) i].real() * window[(size_t) i] * kScale; }
            }
        }
        return out;
    }
};

// spectral-subtraction noise reduction; profile = a stretch of "just noise"
inline AudioBuffer<float> denoise (const AudioBuffer<float>& in, const AudioBuffer<float>& noiseSample, float amount)
{
    std::vector<float> profile ((size_t) STFT::size, 0.0f); int frames = 0;
    STFT::process (noiseSample, [&] (std::vector<dsp::Complex<float>>& f, int) { for (size_t i = 0; i < f.size(); ++i) profile[i] += std::abs (f[i]); ++frames; });
    if (frames == 0) return in;
    for (auto& p : profile) p /= (float) frames;
    const float k = 1.0f + amount * 2.5f, floorG = 0.06f + (1 - amount) * 0.3f;
    return STFT::process (in, [&] (std::vector<dsp::Complex<float>>& f, int)
    {
        for (size_t i = 0; i < f.size(); ++i)
        {
            const float mag = std::abs (f[i]);
            const float g = mag > 1e-9f ? jmax (floorG, 1.0f - k * profile[i] / mag) : floorG;
            f[i] *= g;
        }
    });
}

// ---------------------------------------------------------------- rough stems (no AI - frequency + stereo + transient tricks)
struct RoughStems { AudioBuffer<float> bass, drums, vocals, music; };
inline RoughStems roughStems (const AudioBuffer<float>& in, double sr)
{
    RoughStems r;
    const int n = in.getNumSamples();
    for (auto* b : { &r.bass, &r.drums, &r.vocals, &r.music }) { b->setSize (2, n); b->clear(); }
    // bass: everything below ~150 Hz
    dsp::LinkwitzRileyFilter<float> lp, hp;
    dsp::ProcessSpec spec { sr, (uint32) 512, 2 };
    lp.prepare (spec); hp.prepare (spec);
    lp.setType (dsp::LinkwitzRileyFilterType::lowpass); hp.setType (dsp::LinkwitzRileyFilterType::highpass);
    lp.setCutoffFrequency (150); hp.setCutoffFrequency (150);
    AudioBuffer<float> upper (2, n);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
        {
            const float x = in.getSample (jmin (c, in.getNumChannels() - 1), i);
            r.bass.setSample (c, i, lp.processSample (c, x));
            upper.setSample (c, i, hp.processSample (c, x));
        }
    // drums: the fast transient part of the upper band
    float fast = 0, slow = 0;
    const float fa = std::exp (-1.0f / (float) (sr * 0.0008)), fr = std::exp (-1.0f / (float) (sr * 0.03));
    const float sa = std::exp (-1.0f / (float) (sr * 0.03)), sr2 = std::exp (-1.0f / (float) (sr * 0.3));
    AudioBuffer<float> tonal (2, n);
    for (int i = 0; i < n; ++i)
    {
        const float lvl = jmax (std::abs (upper.getSample (0, i)), std::abs (upper.getSample (1, i)));
        fast = lvl > fast ? fa * fast + (1 - fa) * lvl : fr * fast + (1 - fr) * lvl;
        slow = lvl > slow ? sa * slow + (1 - sa) * lvl : sr2 * slow + (1 - sr2) * lvl;
        const float t = jlimit (0.0f, 1.0f, fast > 1e-6f ? (fast - slow) / fast * 2.5f : 0.0f);
        for (int c = 0; c < 2; ++c) { const float x = upper.getSample (c, i); r.drums.setSample (c, i, x * t); tonal.setSample (c, i, x * (1 - t)); }
    }
    // vocals: centred (mid) part of the tonal signal in the voice band; music: the rest
    dsp::IIR::Filter<float> vh, vl;
    vh.coefficients = dsp::IIR::Coefficients<float>::makeHighPass (sr, 180.0);
    vl.coefficients = dsp::IIR::Coefficients<float>::makeLowPass (sr, 7000.0);
    for (int i = 0; i < n; ++i)
    {
        const float l = tonal.getSample (0, i), rr = tonal.getSample (1, i);
        const float mid = (l + rr) * 0.5f, side = (l - rr) * 0.5f;
        const float v = vl.processSample (vh.processSample (mid)) * (std::abs (side) < std::abs (mid) * 0.35f ? 1.0f : 0.4f);
        r.vocals.setSample (0, i, v); r.vocals.setSample (1, i, v);
        r.music.setSample (0, i, l - v); r.music.setSample (1, i, rr - v);
    }
    return r;
}

} // namespace zs::ops
