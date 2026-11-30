// Zone Studios - Zone Comp 2, Zone Delay 2 and Zone Stereo: wide-range vocal tools that can hold the settings FL projects use.
// Included from FX.h (uses the ZoneFX base). The older Comp / Delay / Spreader stay as they are so old projects sound the same.
#pragma once

namespace zs
{

class ZoneComp2 : public ZoneFX
{
public:
    ZoneComp2() : ZoneFX ("Zone Comp 2", "comp2", "Compressor with knee types, slow attacks and full gain range")
    {
        thresh  = addFloat ("thresh", "Threshold", -60, 0, 0, 0, "dB");
        ratio   = addFloat ("ratio", "Ratio", 0.4f, 30, 1, 4);
        gain    = addFloat ("gain", "Gain", -30, 30, 0, 0, "dB");
        attack  = addFloat ("attack", "Attack", 0, 400, 15, 30, "ms");
        release = addFloat ("release", "Release", 1, 4000, 200, 250, "ms");
        knee    = addChoice ("knee", "Knee", { "Hard", "Medium", "Vintage", "Soft" }, 0);
        mix     = addFloat ("mix", "Mix", 0, 1, 1);
    }
    AudioParameterFloat *thresh, *ratio, *gain, *attack, *release, *mix; AudioParameterChoice* knee;
    // gain change in dB for a level in dB
    static float curve (float level, float th, float r, float width)
    {
        const float over = level - th, slope = 1.0f / r - 1.0f;
        if (width > 0 && std::abs (over) * 2 < width) { const float x = over + width * 0.5f; return slope * x * x / (2 * width); }
        return over > 0 ? slope * over : 0.0f;
    }
private:
    void prepareFX() override { env = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        static const float widths[] { 0, 6, 7, 15 };
        const float th = *thresh, r = *ratio, w = widths[knee->getIndex()], m = *mix, g = *gain;
        const auto coef = [this] (float ms) { return ms <= 0.01f ? 0.0f : std::exp (-1000.0f / (ms * (float) sampleRate)); };
        const float aC = coef (*attack), rC = coef (*release);
        for (int i = 0; i < n; ++i)
        {
            const float l = b.getSample (0, i), rr = b.getSample (1, i);
            const float want = curve (Decibels::gainToDecibels (jmax (std::abs (l), std::abs (rr)), -100.0f), th, r, w);
            const float c = std::abs (want) > std::abs (env) ? aC : rC;
            env = want + (env - want) * c;
            const float k = db (env + g);
            b.setSample (0, i, l * (1 - m) + l * k * m); b.setSample (1, i, rr * (1 - m) + rr * k * m);
        }
    }
    float env = 0;
};

class ZoneDelay2 : public ZoneFX
{
public:
    ZoneDelay2() : ZoneFX ("Zone Delay 2", "delay2", "Echo timed in steps (16ths), with panned input and ping-pong")
    {
        steps = addFloat ("steps", "Time", 0.25f, 16, 4, 4, "steps");
        pan   = addFloat ("pan", "Input Pan", -1, 1, 0);
        in    = addFloat ("in", "Input Level", 0, 1.25f, 1);
        mode  = addChoice ("mode", "Feedback", { "Normal", "Swap sides", "Ping-pong" }, 0);
        fb    = addFloat ("fb", "Feedback Amount", 0, 0.98f, 0.5f);
        cut   = addFloat ("cut", "Cutoff", 20, 20000, 20000, 2000, "Hz");
        dry   = addFloat ("dry", "Dry", 0, 1.25f, 1);
        offs  = addFloat ("offs", "L / R Offset", -500, 500, 0, 0, "ms");
    }
    AudioParameterFloat *steps, *pan, *in, *fb, *cut, *dry, *offs; AudioParameterChoice* mode;
private:
    void prepareFX() override { line.setSize (2, (int) (sampleRate * 8) + 2); line.clear(); w = 0; lp[0] = lp[1] = 0; pre.setSize (2, (int) (sampleRate * 0.51) + 2); pre.clear(); pw = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const int len = line.getNumSamples(), d = jlimit (1, len - 1, roundToInt (*steps * 15.0 / jmax (1.0f, bpm()) * sampleRate));
        const float f = *fb, a = *cut >= 19900 ? 0.0f : std::exp (-MathConstants<float>::twoPi * *cut / (float) sampleRate), p = *pan, lv = *in, dr = *dry;
        const float gl = lv * jmin (1.0f, 1.0f - p), gr = lv * jmin (1.0f, 1.0f + p);
        const int md = mode->getIndex();
        const int plen = pre.getNumSamples(), od = jlimit (0, plen - 1, roundToInt (std::abs (offs->get()) * 0.001 * sampleRate)), os = *offs < 0 ? 0 : 1;
        for (int i = 0; i < n; ++i)
        {
            const int r = (w - d + len) % len;
            const float dl = line.getSample (0, r), dR = line.getSample (1, r), inL = b.getSample (0, i), inR = b.getSample (1, i);
            lp[0] = dl * (1 - a) + lp[0] * a; lp[1] = dR * (1 - a) + lp[1] * a;
            // the offset delays one side on its way in; swap turns the sides round once there, ping-pong does that and again at every echo
            float x[2] { inL * gl, inR * gr };
            pre.setSample (0, pw, x[0]); pre.setSample (1, pw, x[1]); if (od > 0) x[os] = pre.getSample (os, (pw - od + plen) % plen); pw = (pw + 1) % plen;
            const float sl = md >= 1 ? x[1] : x[0], sr = md >= 1 ? x[0] : x[1];
            line.setSample (0, w, sl + (md == 2 ? lp[1] : lp[0]) * f);
            line.setSample (1, w, sr + (md == 2 ? lp[0] : lp[1]) * f);
            b.setSample (0, i, inL * dr + dl); b.setSample (1, i, inR * dr + dR);
            w = (w + 1) % len;
        }
    }
    AudioBuffer<float> line, pre; int w = 0, pw = 0; float lp[2] {};
};

class ZoneStereo : public ZoneFX
{
public:
    ZoneStereo() : ZoneFX ("Zone Stereo", "stereo", "Width, left / right delay, polarity, pan and level")
    {
        width  = addFloat ("width", "Width", 0, 2, 1);
        offset = addFloat ("offset", "Delay L / R", -500, 500, 0, 0, "ms");
        place  = addChoice ("place", "Delay", { "Before width", "After width" }, 1);
        inv    = addChoice ("inv", "Invert", { "None", "Left", "Right" }, 0);
        pan    = addFloat ("pan", "Pan", -1, 1, 0);
        level  = addFloat ("level", "Level", 0, 1.25f, 1);
    }
    AudioParameterFloat *width, *offset, *pan, *level; AudioParameterChoice *place, *inv;
private:
    void prepareFX() override { line.setSize (2, (int) (sampleRate * 0.51) + 2); line.clear(); w = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const int len = line.getNumSamples(), d = jlimit (0, len - 1, (int) (std::abs (offset->get()) * 0.001 * sampleRate)), side = *offset < 0 ? 0 : 1;
        const float wd = *width, p = *pan, gl = *level * jmin (1.0f, 1.0f - p), gr = *level * jmin (1.0f, 1.0f + p);
        const bool after = place->getIndex() == 1; const int iv = inv->getIndex();
        for (int i = 0; i < n; ++i)
        {
            float x[2] { b.getSample (0, i), b.getSample (1, i) };
            if (iv > 0) x[iv - 1] = -x[iv - 1];
            auto shift = [&] { line.setSample (0, w, x[0]); line.setSample (1, w, x[1]); if (d > 0) x[side] = line.getSample (side, (w - d + len) % len); w = (w + 1) % len; };
            if (! after) shift();
            const float m = (x[0] + x[1]) * 0.5f, s = (x[0] - x[1]) * 0.5f * wd; x[0] = m + s; x[1] = m - s;
            if (after) shift();
            b.setSample (0, i, x[0] * gl); b.setSample (1, i, x[1] * gr);
        }
    }
    AudioBuffer<float> line; int w = 0;
};

// three bands, each driven, levelled and topped out on its own, then blended with the clean sound
class ZoneMax : public ZoneFX
{
public:
    ZoneMax() : ZoneFX ("Zone Max", "max", "3-band maximizer: loud, dense, bright. Blend with Mix")
    {
        lowX  = addFloat ("lowx", "Low / Mid", 40, 5000, 150, 300, "Hz");
        highX = addFloat ("highx", "Mid / High", 500, 16000, 2500, 3500, "Hz");
        static const char* names[] { "Low", "Mid", "High" };
        for (int k = 0; k < 3; ++k)
        {
            const String n (names[k]), id (k);
            gain[(size_t) k] = addFloat ("g" + id, n + " Drive", -12, 30, 0, 0, "dB");
            th[(size_t) k]   = addFloat ("t" + id, n + " Threshold", -48, 0, 0, 0, "dB");
            post[(size_t) k] = addFloat ("p" + id, n + " Level", -18, 18, 0, 0, "dB");
        }
        ratio   = addFloat ("ratio", "Density", 1, 20, 4, 4);
        attack  = addFloat ("att", "Attack", 0.1f, 50, 3, 5, "ms");
        release = addFloat ("rel", "Release", 10, 800, 90, 100, "ms");
        ceil    = addFloat ("ceil", "Ceiling", -12, 0, 0, 0, "dB");
        mix     = addFloat ("mix", "Mix", 0, 1, 1);
    }
    AudioParameterFloat *lowX, *highX, *ratio, *attack, *release, *ceil, *mix;
    std::array<AudioParameterFloat*, 3> gain, th, post;
private:
    // Linkwitz-Riley 4th order split: the bands add back up to a flat response
    struct Split { std::array<std::array<SvfMono, 4>, 2> f; };
    void prepareFX() override
    {
        for (auto& c : ch) for (auto& q : c.f) for (auto& x : q) x.reset();
        for (auto& e : env) e = 0;
        topEnv = 0;
    }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        for (auto& c : ch) { for (auto& x : c.f[0]) x.set (*lowX, 0.70710678, sampleRate); for (auto& x : c.f[1]) x.set (*highX, 0.70710678, sampleRate); }
        const float aC = std::exp (-1000.0f / (*attack * (float) sampleRate)), rC = std::exp (-1000.0f / (*release * (float) sampleRate)), r = *ratio, m = *mix, top = db (*ceil), tC = std::exp (-1000.0f / (60.0f * (float) sampleRate));
        std::array<float, 3> g, p, t; for (size_t k = 0; k < 3; ++k) { g[k] = db (*gain[k]); p[k] = db (*post[k]); t[k] = *th[k]; }
        for (int i = 0; i < n; ++i)
        {
            float bands[2][3];
            for (size_t c = 0; c < 2; ++c)
            {
                const float x = b.getSample ((int) c, i); float lp, hp, l2, h2, un;
                auto& lo = ch[c].f[0]; auto& hi = ch[c].f[1];
                lo[0].process (x, lp, hp);
                lo[1].process (lp, l2, un); lo[2].process (hp, un, h2);
                float lp2, hp2, l3, h3;
                hi[0].process (h2, lp2, hp2); hi[1].process (lp2, l3, un); hi[2].process (hp2, un, h3);
                // the low band goes through the second split's all-pass so the three stay in phase
                float ap1, ap2; const float bp = hi[3].process (l2, ap1, ap2);
                bands[c][0] = ap1 + ap2 - bp * 1.41421356f; bands[c][1] = l3; bands[c][2] = h3;
            }
            float out[2] { 0, 0 };
            for (size_t k = 0; k < 3; ++k)
            {
                const float lv = Decibels::gainToDecibels (jmax (std::abs (bands[0][k]), std::abs (bands[1][k])) * g[k], -100.0f);
                const float want = ZoneComp2::curve (lv, t[k], r, 6);
                env[k] = want + (env[k] - want) * (want < env[k] ? aC : rC);
                const float a = g[k] * p[k] * db (env[k]);
                out[0] += bands[0][k] * a; out[1] += bands[1][k] * a;
            }
            // keep the top under the ceiling: quick gain, then a soft corner for what slips through
            const float pk = jmax (std::abs (out[0]), std::abs (out[1])), need = pk > top ? top / pk : 1.0f, red = 1 - need;
            topEnv = jmax (red, topEnv * tC);
            for (int c = 0; c < 2; ++c)
            {
                float w = out[c] * (1 - topEnv);
                b.setSample (c, i, b.getSample (c, i) * (1 - m) + w * m);
            }
        }
    }
    std::array<Split, 2> ch; std::array<float, 3> env {}; float topEnv = 0;
};

} // namespace zs
