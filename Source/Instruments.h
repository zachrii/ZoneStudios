// Zone Studios - built-in instruments: synthesized drums, a poly synth and a simple sampler
#pragma once
#include "Model.h"
#include <random>

namespace zs
{

class Instrument
{
public:
    virtual ~Instrument() = default;
    virtual void prepare (double sampleRate) { sr = sampleRate; }
    virtual void noteOn (int pitch, float velocity, bool slide = false) = 0;
    float nextPan = 0.0f;          // pan for the next noteOn (-1..1), set by the engine
    float nextSlideSec = 0.0f;     // > 0: this slide takes exactly this long (FL Studio), set by the engine
    float nextFine = 0.0f, nextModX = 0.5f, nextModY = 0.0f;   // per-note fine pitch (cents), cutoff and resonance (step graph)
    virtual void setBend (float semitones) { bendRatio = std::pow (2.0, semitones / 12.0); }
    virtual void setMod (float amount) { mod = amount; }
    double bendRatio = 1.0; float mod = 0.0f;
    static float panL (float p) { return std::sqrt (0.5f * (1.0f - p)) * 1.414f; }
    static float panR (float p) { return std::sqrt (0.5f * (1.0f + p)) * 1.414f; }
    virtual void noteOff (int pitch) = 0;
    virtual void allOff() = 0;
    // stop everything quickly but without a click (choke groups)
    virtual void choke() { allOff(); }
    // ADDS stereo output into out[0], out[1] for n samples
    virtual void render (float* l, float* r, int n) = 0;
    double tempo = 120.0;          // project BPM, set by the engine every block (synced LFOs)
protected:
    double sr = 44100.0;
};

// ---------------------------------------------------------------- simple filters
struct OnePole
{
    float a = 0, z = 0;
    void setLP (float hz, double sr) { a = (float) std::exp (-2.0 * MathConstants<double>::pi * hz / sr); }
    float lp (float x) { z = x * (1.0f - a) + z * a; return z; }
    float hp (float x) { return x - lp (x); }
};

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void bandpass (double f, double q, double sr)
    {
        const double w = 2 * MathConstants<double>::pi * f / sr, al = std::sin (w) / (2 * q), a0 = 1 + al;
        b0 = (float) (al / a0); b1 = 0; b2 = (float) (-al / a0);
        a1 = (float) (-2 * std::cos (w) / a0); a2 = (float) ((1 - al) / a0);
    }
    void highpass (double f, double q, double sr)
    {
        const double w = 2 * MathConstants<double>::pi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
        b0 = (float) ((1 + c) / 2 / a0); b1 = (float) (-(1 + c) / a0); b2 = b0;
        a1 = (float) (-2 * c / a0); a2 = (float) ((1 - al) / a0);
    }
    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// ---------------------------------------------------------------- drums
class DrumInstrument : public Instrument
{
public:
    struct Shape { float tune, decay, tone, drive; };
    explicit DrumInstrument (DrumKind k, Shape sh = { 1.0f, 1.0f, 1.0f, 1.0f }, unsigned seed = 1234) : kind (k), shape (sh), rng (seed) {}

    void noteOn (int pitch, float velocity, bool slide = false) override
    {
        if (slide && kind == DrumKind::Bass808)
            for (auto& o : hits) if (! o.choke && ! o.done) { o.glideFrom = o.curPitch; o.pitch = pitch; o.glideT = 0; return; }
        Hit h;
        h.vel = velocity; h.pitch = pitch; h.t = 0; h.curPitch = pitch; h.gl = panL (nextPan); h.gr = panR (nextPan);
        h.bp.bandpass ((kind == DrumKind::Clap ? 1200.0 : 1800.0) * shape.tone, 1.2, sr);
        h.hp.highpass (jmin (sr * 0.45, (kind == DrumKind::OpenHat || kind == DrumKind::HiHat ? 7000.0 : 900.0) * shape.tone), 0.7, sr);
        h.toneLp.setLP (kind == DrumKind::Snare ? 5000.0f : 3000.0f, sr);
        if (hits.size() >= 8) hits.erase (hits.begin());
        // choke: a closed hat cuts an open hat
        if (kind == DrumKind::HiHat || kind == DrumKind::OpenHat || kind == DrumKind::Bass808)
            for (auto& o : hits) o.choke = true;
        hits.push_back (h);
    }
    void noteOff (int) override {}
    void allOff() override { hits.clear(); }

    void render (float* l, float* r, int n) override
    {
        for (auto& h : hits)
            for (int i = 0; i < n; ++i)
            {
                const float s = sample (h) * h.vel;
                l[i] += s * h.gl; r[i] += s * h.gr;
            }
        hits.erase (std::remove_if (hits.begin(), hits.end(), [] (const Hit& h) { return h.done; }), hits.end());
    }

private:
    struct Hit
    {
        float vel = 1; int pitch = 60; double t = 0, phase = 0; bool done = false, choke = false; float chokeGain = 1;
        double curPitch = 60, glideFrom = -1, glideT = 0; float gl = 1, gr = 1;
        Biquad bp, hp; OnePole toneLp;
    };

    float noise() { return dist (rng); }

    float sample (Hit& h)
    {
        const double dt = 1.0 / sr;
        const double t = h.t;
        h.t += dt;
        if (h.choke) { h.chokeGain *= 0.995f; if (h.chokeGain < 0.001f) h.done = true; }
        float out = 0;
        const double dk = shape.decay, tn = shape.tune;
        auto env = [t, dk] (double tau) { return (float) std::exp (-t / (tau * dk)); };
        switch (kind)
        {
            case DrumKind::Kick:
            {
                const double f = (48.0 + 110.0 * std::exp (-t / (0.035 * shape.tone))) * tn;
                h.phase += f * dt;
                out = (float) std::sin (2 * MathConstants<double>::pi * h.phase) * env (0.32);
                out += (float) (noise() * 0.25 * std::exp (-t / 0.004));       // click
                out = std::tanh (out * 1.6f * shape.drive) * 0.9f;
                if (t > 1.2) h.done = true;
                break;
            }
            case DrumKind::Bass808:
            {
                double pc = h.pitch;
                if (h.glideFrom >= 0) { h.glideT += dt; const double g = jmin (1.0, h.glideT / 0.09); pc = h.glideFrom + (h.pitch - h.glideFrom) * (1 - (1 - g) * (1 - g)); if (g >= 1) h.glideFrom = -1; }
                h.curPitch = pc;
                const double base = 440.0 * std::pow (2.0, (pc - 69) / 12.0) * tn;
                const double f = base * (1.0 + 1.0 * std::exp (-t / (0.02 * shape.tone)));
                h.phase += f * dt;
                out = (float) std::sin (2 * MathConstants<double>::pi * h.phase) * env (0.9);
                out = std::tanh (out * 2.2f * shape.drive) * 0.75f;
                if (t > 3.0 * dk) h.done = true;
                break;
            }
            case DrumKind::Snare:
            {
                h.phase += 185.0 * tn * dt;
                const float tone = (float) std::sin (2 * MathConstants<double>::pi * h.phase) * env (0.06) * 0.6f;
                const float nz = h.toneLp.lp (h.hp.process (noise())) * env (0.16);
                out = (tone + nz * 1.4f) * 0.8f;
                if (t > 0.8) h.done = true;
                break;
            }
            case DrumKind::Clap:
            {
                float e = 0;
                for (double o : { 0.0, 0.011, 0.023 }) if (t >= o) e = std::max (e, (float) std::exp (-(t - o) / 0.008));
                if (t >= 0.033) e = std::max (e, (float) (0.8 * std::exp (-(t - 0.033) / 0.12)));
                out = h.bp.process (noise()) * e * 2.2f;
                if (t > 0.9) h.done = true;
                break;
            }
            case DrumKind::HiHat:
            case DrumKind::OpenHat:
            {
                const double tau = (kind == DrumKind::HiHat ? 0.035 : 0.28);
                out = h.hp.process (noise()) * env (tau) * 0.55f;
                if (t > tau * 8 * dk) h.done = true;
                break;
            }
            case DrumKind::Rim:
            {
                h.phase += 1700.0 * tn * dt;
                out = (float) std::sin (2 * MathConstants<double>::pi * h.phase) * env (0.012) * 0.7f
                    + h.bp.process (noise()) * env (0.008) * 0.8f;
                if (t > 0.2) h.done = true;
                break;
            }
            case DrumKind::Perc:
            default:
            {
                const double base = 440.0 * std::pow (2.0, (h.pitch - 69) / 12.0);
                h.phase += base * (1.0 + 0.5 * std::exp (-t / 0.01)) * dt;
                out = (float) std::sin (2 * MathConstants<double>::pi * h.phase) * env (0.18) * 0.8f;
                if (t > 1.0) h.done = true;
                break;
            }
        }
        return out * h.chokeGain;
    }

    DrumKind kind;
    Shape shape;
    std::vector<Hit> hits;
    std::minstd_rand rng;
    std::uniform_real_distribution<float> dist { -1.0f, 1.0f };
};

// ---------------------------------------------------------------- poly synth
class SynthInstrument : public Instrument
{
public:
    explicit SynthInstrument (const SynthParams& p) : params (p) { Wavetables::get(); }     // build the tables now, never on the audio thread
    void setParams (const SynthParams& p) { params = p; }

    void prepare (double sampleRate) override
    {
        Instrument::prepare (sampleRate);
        for (auto& v : voices) { v.adsr.setSampleRate (sampleRate); v.active = false; }
    }

    void noteOn (int pitch, float velocity, bool slide = false) override
    {
        if (slide)
        {
            Voice* last = nullptr;
            for (auto& c : voices) if (c.active && ! c.releasing && (last == nullptr || c.age < last->age)) last = &c;
            if (last != nullptr)
            {
                last->glideFrom = last->freq; last->pitch = pitch; last->vel = velocity; last->glideT = 0;
                last->targetFreq = 440.0 * std::pow (2.0, (pitch + params.octave * 12 - 69) / 12.0);
                return;
            }
        }
        Voice* v = nullptr;
        for (auto& c : voices) if (! c.active) { v = &c; break; }
        if (v == nullptr) { v = &voices[0]; for (auto& c : voices) if (c.age > v->age) v = &c; }
        v->active = true; v->pitch = pitch; v->vel = velocity; v->age = 0; v->gl = panL (nextPan); v->gr = panR (nextPan);
        v->freq = v->targetFreq = 440.0 * std::pow (2.0, (pitch + nextFine * 0.01 + params.octave * 12 - 69) / 12.0); v->glideFrom = -1;
        v->cutMul = (float) std::exp2 ((nextModX - 0.5f) * 8.0f); v->resAdd = nextModY;
        for (int k = 0; k < 7; ++k) v->ph[k] = (double) k / 7.0;
        if (params.wave >= SynthParams::kFM) { v->ph[0] = v->ph[1] = 0; }       // FM / wavetable start in phase: consistent attack
        v->t = 0; v->fmPrev = 0;
        v->ic1 = v->ic2 = 0;
        v->adsr.setSampleRate (sr);
        v->adsr.setParameters ({ params.attack, params.decay, params.sustain, params.release });
        v->adsr.noteOn();
    }

    void noteOff (int pitch) override
    {
        for (auto& v : voices) if (v.active && v.pitch == pitch && ! v.releasing) { v.adsr.noteOff(); v.releasing = true; }
    }
    void allOff() override { for (auto& v : voices) { v.active = false; v.releasing = false; v.adsr.reset(); } }

    void render (float* l, float* r, int n) override
    {
        const double g0 = std::tan (MathConstants<double>::pi * jlimit (40.0, sr * 0.45, (double) params.cutoff * (1.0 + mod * 4.0)) / sr);
        const double k0 = 2.0 - 1.9 * jlimit (0.0f, 1.0f, params.resonance);
        for (auto& v : voices)
        {
            if (! v.active) continue;
            double g = g0, k = k0;
            if (v.cutMul != 1.0f || v.resAdd > 0.0f)
            {
                g = std::tan (MathConstants<double>::pi * jlimit (40.0, sr * 0.45, (double) params.cutoff * (1.0 + mod * 4.0) * v.cutMul) / sr);
                k = 2.0 - 1.9 * jlimit (0.0f, 1.0f, params.resonance + v.resAdd * (1.0f - params.resonance));
            }
            const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
            ++v.age;
            for (int i = 0; i < n; ++i)
            {
                if (v.glideFrom > 0)
                {
                    v.glideT += 1.0 / sr;
                    const double gl = jmin (1.0, v.glideT / jmax (0.005, (double) params.glide));
                    v.freq = v.glideFrom * std::pow (v.targetFreq / v.glideFrom, gl);
                    if (gl >= 1.0) v.glideFrom = -1;
                }
                const float osc = oscillate (v);
                // TPT state-variable low-pass
                const double v3 = osc - v.ic2;
                const double v1 = a1 * v.ic1 + a2 * v3;
                const double v2 = v.ic2 + a2 * v.ic1 + a3 * v3;
                v.ic1 = 2 * v1 - v.ic1; v.ic2 = 2 * v2 - v.ic2;
                const float s = (float) v2 * v.adsr.getNextSample() * v.vel * 0.28f;
                l[i] += s * v.gl; r[i] += s * v.gr;
            }
            if (! v.adsr.isActive()) { v.active = false; v.releasing = false; }
        }
    }

private:
    struct Voice
    {
        bool active = false, releasing = false; int pitch = 60; float vel = 1, gl = 1, gr = 1; int age = 0;
        float cutMul = 1, resAdd = 0;     // per-step Mod X / Mod Y
        double freq = 440, targetFreq = 440, glideFrom = -1, glideT = 0, ph[7] {}, ic1 = 0, ic2 = 0;
        double t = 0; float fmPrev = 0;      // seconds since note-on, FM feedback memory
        ADSR adsr;
    };

    // 8 morphing shapes x 3 band limits (so high notes don't alias), built once
    struct Wavetables
    {
        static constexpr int kSize = 2048, kFrames = 8, kLevels = 3;
        static constexpr int harmonics[kLevels] = { 128, 32, 8 };
        std::vector<float> data;          // [level][frame][sample]
        Wavetables() : data ((size_t) (kLevels * kFrames * kSize))
        {
            for (int lv = 0; lv < kLevels; ++lv)
                for (int fr = 0; fr < kFrames; ++fr)
                {
                    float* d = &data[(size_t) ((lv * kFrames + fr) * kSize)];
                    float peak = 0;
                    for (int i = 0; i < kSize; ++i)
                    {
                        const double x = (double) i / kSize * MathConstants<double>::twoPi;
                        double s = 0;
                        for (int h = 1; h <= harmonics[lv]; ++h)
                        {
                            double a = 0;
                            switch (fr)
                            {
                                case 0: a = h == 1 ? 1.0 : 0.0; break;                                        // sine
                                case 1: a = (h % 2) ? ((h / 2) % 2 ? -1.0 : 1.0) / (h * h) : 0.0; break;       // triangle
                                case 2: a = 1.0 / h; break;                                                    // saw
                                case 3: a = (h % 2) ? 1.0 / h : 0.0; break;                                    // square
                                case 4: a = std::sin (MathConstants<double>::pi * h * 0.2) / h; break;           // 20% pulse
                                case 5: a = std::exp (-std::pow ((h - 6.0) / 2.5, 2.0)) + 0.3 / h; break;      // formant "aah"
                                case 6: a = std::exp (-std::pow ((h - 14.0) / 4.0, 2.0)) + 0.2 / h; break;     // nasal / brass
                                default: a = (h % 3 == 0 ? 0.0 : 1.0) / std::sqrt ((double) h); break;           // harsh digital
                            }
                            if (a != 0.0) s += a * std::sin (h * x);
                        }
                        d[i] = (float) s; peak = jmax (peak, std::abs ((float) s));
                    }
                    if (peak > 0) for (int i = 0; i < kSize; ++i) d[i] /= peak;
                }
        }
        float read (double freq, double sr, float pos, double ph) const
        {
            int lv = 0; while (lv < kLevels - 1 && freq * harmonics[lv] > sr * 0.45) ++lv;
            const float fp = jlimit (0.0f, (float) (kFrames - 1) - 0.0001f, pos * (kFrames - 1));
            const int f0 = (int) fp; const float ff = fp - (float) f0;
            const double ip = ph * kSize; const int i0 = (int) ip; const float fi = (float) (ip - i0);
            auto at = [&] (int fr, int i) { return data[(size_t) ((lv * kFrames + fr) * kSize + (i & (kSize - 1)))]; };
            const float a = at (f0, i0) + (at (f0, i0 + 1) - at (f0, i0)) * fi;
            const float b = at (f0 + 1, i0) + (at (f0 + 1, i0 + 1) - at (f0 + 1, i0)) * fi;
            return a + (b - a) * ff;
        }
        static const Wavetables& get() { static const Wavetables w; return w; }
    };

    static double blep (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }

    float oscillate (Voice& v)
    {
        const double dt = v.freq * bendRatio / sr;
        double out = 0;
        auto saw = [&] (double& ph, double d)
        {
            double s = 2.0 * ph - 1.0 - blep (ph, d);
            ph += d; if (ph >= 1.0) ph -= 1.0;
            return s;
        };
        switch (params.wave)
        {
            case 0: out = saw (v.ph[0], dt); break;
            case 1:
            {
                double ph = v.ph[0];
                double s = (ph < 0.5 ? 1.0 : -1.0) + blep (ph, dt) - blep (std::fmod (ph + 0.5, 1.0), dt);
                v.ph[0] += dt; if (v.ph[0] >= 1.0) v.ph[0] -= 1.0;
                out = s * 0.8; break;
            }
            case 2:
                out = std::sin (2 * MathConstants<double>::pi * v.ph[0]);
                v.ph[0] += dt; if (v.ph[0] >= 1.0) v.ph[0] -= 1.0;
                break;
            case 3:
            {
                static const double det[7] = { 0, -0.11, 0.11, -0.06, 0.06, -0.02, 0.02 };
                for (int k = 0; k < 7; ++k)
                    out += saw (v.ph[k], dt * (1.0 + det[k] * params.detune * 0.2)) * (k == 0 ? 1.0 : 0.6);
                out *= 0.33; break;
            }
            case SynthParams::kFM:
            {
                // 2-operator FM: modulator (with feedback) -> carrier; brightness falls from the index over fmDecay
                const double idx = params.fmIndex * (0.2 + 0.8 * std::exp (-v.t / jmax (0.005, (double) params.fmDecay)));
                const double m = std::sin (MathConstants<double>::twoPi * v.ph[1] + params.fmFeedback * 2.5 * v.fmPrev);
                v.fmPrev = (float) m;
                out = std::sin (MathConstants<double>::twoPi * v.ph[0] + idx * m);
                v.ph[0] += dt; if (v.ph[0] >= 1.0) v.ph[0] -= 1.0;
                v.ph[1] += dt * params.fmRatio; v.ph[1] -= std::floor (v.ph[1]);
                break;
            }
            case SynthParams::kWavetable:
            {
                const float pos = jlimit (0.0f, 1.0f, params.wtPos + params.wtLfoDepth * 0.5f * (float) std::sin (MathConstants<double>::twoPi * params.wtLfoRate * v.t));
                out = Wavetables::get().read (v.freq * bendRatio, sr, pos, v.ph[0]);
                v.ph[0] += dt; if (v.ph[0] >= 1.0) v.ph[0] -= 1.0;
                break;
            }
            default:
            {
                const double ph = v.ph[0];
                out = 4.0 * std::abs (ph - 0.5) - 1.0;
                v.ph[0] += dt; if (v.ph[0] >= 1.0) v.ph[0] -= 1.0;
                break;
            }
        }
        v.t += 1.0 / sr;
        return (float) out;
    }

    SynthParams params;
    std::array<Voice, 16> voices;
};

// ---------------------------------------------------------------- sampler
// ---------------------------------------------------------------- envelope generator (delay/attack/hold/decay/sustain/release)
// curve: -1 fast .. 0 linear .. +1 slow (exponent 4^curve)
struct ZEnvelope
{
    enum Stage { Idle, Delay, Attack, Hold, Decay, Sustain, Release };
    Stage stage = Idle;
    double t = 0, sr = 44100;
    float value = 0, releaseFrom = 0;
    const EnvParams* p = nullptr;

    static float shape (float x, float curve) { return curve == 0 ? x : std::pow (jlimit (0.0f, 1.0f, x), std::pow (4.0f, curve)); }
    void start (const EnvParams& params, double rate) { p = &params; sr = rate; t = 0; stage = p->delay > 0 ? Delay : Attack; if (stage == Attack && p->attack <= 0) stage = Hold; }
    void release() { if (stage != Idle && stage != Release) { releaseFrom = value; stage = Release; t = 0; } }
    bool active() const { return stage != Idle; }
    float next()
    {
        if (p == nullptr) return 0;
        const double dt = 1.0 / sr;
        switch (stage)
        {
            case Idle: value = 0; break;
            case Delay: value = 0; t += dt; if (t >= p->delay) { t = 0; stage = p->attack > 0 ? Attack : Hold; } break;
            case Attack: value = shape ((float) (t / p->attack), p->attackCurve); t += dt; if (t >= p->attack) { t = 0; value = 1; stage = Hold; } break;
            case Hold: value = 1; t += dt; if (t >= p->hold) { t = 0; stage = p->decay > 0 ? Decay : Sustain; } break;
            case Decay:
            {
                const float x = (float) (t / p->decay);
                value = 1.0f - (1.0f - p->sustain) * (1.0f - shape (1.0f - x, -p->decayCurve));
                t += dt; if (t >= p->decay) { t = 0; stage = Sustain; } break;
            }
            case Sustain: value = p->sustain; break;
            case Release:
            {
                if (p->release <= 0) { value = 0; stage = Idle; break; }
                const float x = (float) (t / p->release);
                value = releaseFrom * shape (1.0f - x, -p->releaseCurve);
                t += dt; if (t >= p->release) { value = 0; stage = Idle; } break;
            }
        }
        return value;
    }
};

// ---------------------------------------------------------------- the Zone Sampler (808s, one-shots, loops)
class SamplerInstrument : public Instrument
{
public:
    SamplerInstrument() { held.reserve (128); }
    void setSample (std::shared_ptr<AudioBuffer<float>> b, double rate, int root) { buffer = std::move (b); bufRate = rate; rootNote = root; }
    void setParams (const SamplerParams& p)
    {
        params = p;
        for (auto& l : layers) l.inst->setParams (layerParams (l.def));
    }
    const SamplerParams& getParams() const { return params; }
    int activeVoices() const { int n = 0; for (auto& v : voices) n += v.active ? 1 : 0; return n; }
    int numLayers() const { return (int) layers.size(); }
    void setBend (float semitones) override { bendSemis = semitones; bendRatio = 1.0; for (auto& l : layers) l.inst->setBend (semitones); }
    void setMod (float amount) override { Instrument::setMod (amount); for (auto& l : layers) l.inst->setMod (amount); }
    void prepare (double rate) override { Instrument::prepare (rate); for (auto& l : layers) l.inst->prepare (rate); }

    // extra sounds stacked on this one (they share the envelopes, filter and LFO; each has its own level / tuning / pan)
    void addLayer (std::shared_ptr<AudioBuffer<float>> b, double rate, const SampleLayer& def)
    {
        if (b == nullptr || b->getNumSamples() < 4) return;
        Layer l; l.def = def; l.inst = std::make_unique<SamplerInstrument>();
        l.inst->setSample (std::move (b), rate, rootNote);
        l.inst->setParams (layerParams (def));
        l.inst->prepare (sr);
        layers.push_back (std::move (l));
    }

    void noteOn (int pitch, float velocity, bool slide = false) override
    {
        for (auto& l : layers)
        {
            auto& li = *l.inst;
            li.nextPan = jlimit (-1.0f, 1.0f, nextPan + l.def.pan); li.nextFine = nextFine; li.nextModX = nextModX; li.nextModY = nextModY; li.nextSlideSec = nextSlideSec;
            li.noteOn (pitch, velocity, slide);
        }
        noteOnSelf (pitch, velocity, slide);
    }
    void noteOnSelf (int pitch, float velocity, bool slide)
    {
        if (buffer == nullptr || buffer->getNumSamples() < 4) return;
        held.erase (std::remove (held.begin(), held.end(), pitch), held.end());
        held.push_back (pitch);
        const bool monoMode = params.voiceMode != SamplerParams::Poly;
        if (monoMode || slide)
        {
            Voice* cur = nullptr;
            for (auto& v : voices)      // the newest note still held; a ringing tail only when nothing is held
                if (v.active && ! v.fadingOut && (cur == nullptr || (cur->released && ! v.released) || (cur->released == v.released && v.age > cur->age))) cur = &v;
            if (slide && nextSlideSec > 0)      // FL: bends the held note, which still ends where its own length ends
            {
                if (cur != nullptr) { cur->targetNote = (float) pitch; cur->glideRate = jmax (0.01f, std::abs ((float) pitch - cur->curNote) / nextSlideSec); }
                return;
            }
            if (cur != nullptr && (slide || params.voiceMode == SamplerParams::Legato))
            {
                cur->targetNote = (float) pitch; cur->note = pitch;           // glide there, keep the envelopes running
                cur->glideRate = slide && params.glide <= 0.0005f ? 12.0 / 0.06 : glideRate();
                return;
            }
            for (auto& v : voices) if (v.active) fadeOut (v, 0.003f);
            startVoice (pitch, velocity, cur != nullptr ? cur->curNote : (float) pitch);
            return;
        }
        if (params.cutItself) for (auto& v : voices) if (v.active) fadeOut (v, jmax (0.001f, params.chokeFade));
        // voice limit: steal the oldest
        int count = 0; for (auto& v : voices) count += (v.active && ! v.fadingOut) ? 1 : 0;
        if (count >= params.maxVoices)
        {
            Voice* oldest = nullptr;
            for (auto& v : voices) if (v.active && ! v.fadingOut && (oldest == nullptr || v.age < oldest->age)) oldest = &v;
            if (oldest != nullptr) fadeOut (*oldest, 0.003f);
        }
        startVoice (pitch, velocity, (float) pitch);
    }
    void noteOff (int pitch) override
    {
        for (auto& l : layers) l.inst->noteOff (pitch);
        held.erase (std::remove (held.begin(), held.end(), pitch), held.end());
        if (params.voiceMode != SamplerParams::Poly && ! held.empty())
        {
            // last-note priority: fall back to the newest key still held
            for (auto& v : voices) if (v.active && ! v.fadingOut && v.note == pitch) { v.note = held.back(); v.targetNote = (float) held.back(); v.glideRate = glideRate(); }
            return;
        }
        if (! params.volEnv.on) return;          // envelope off = one-shot: the sound plays to its end
        for (auto& v : voices) if (v.active && ! v.released && v.note == pitch) { v.released = true; v.vol.release(); v.pit.release(); v.flt.release(); }
    }
    void allOff() override { for (auto& v : voices) v.active = false; held.clear(); for (auto& l : layers) l.inst->allOff(); }
    void choke() override { for (auto& v : voices) if (v.active) fadeOut (v, jmax (0.001f, params.chokeFade)); held.clear(); for (auto& l : layers) l.inst->choke(); }

    void render (float* l, float* r, int n) override
    {
        for (auto& ly : layers) { ly.inst->tempo = tempo; ly.inst->render (l, r, n); }
        if (buffer == nullptr) return;
        const int len = buffer->getNumSamples();
        const float* L = buffer->getReadPointer (0);
        const float* R = buffer->getReadPointer (buffer->getNumChannels() > 1 ? 1 : 0);
        const auto& P = params;
        // region in samples
        int s0 = jlimit (0, len - 2, (int) (P.start * (len - 1))), s1 = jlimit (s0 + 1, len - 1, (int) (P.end * (len - 1)));
        int ls = jlimit (s0, s1 - 1, (int) (P.loopStart * (len - 1))), le = jlimit (ls + 1, s1, (int) (P.loopEnd * (len - 1)));
        const bool looping = P.loop != SamplerParams::NoLoop && le - ls >= 8;
        const double xfLen = looping && P.loop == SamplerParams::LoopForward ? jmin ((double) (le - ls) * P.crossfade, (double) (ls - s0)) : 0.0;
        const float gain = Decibels::decibelsToGain (P.gainDb);
        const double lfoHz = lfoRate();
        const double declickSamples = P.declick ? sr * 0.0015 : 1.0;

        for (auto& v : voices)
        {
            if (! v.active) continue;
            for (int i = 0; i < n; ++i)
            {
                // ---- modulators
                const float ve = v.vol.next();
                const float pe = P.pitchEnv.on ? v.pit.next() : 0.0f;
                const float fe = P.filterEnv.on ? v.flt.next() : 0.0f;
                float lfo = 0;
                if (P.lfo.on)
                {
                    const double tSec = v.age2 / sr;
                    if (tSec >= P.lfo.delay)
                    {
                        const float fadeIn = P.lfo.fade > 0 ? (float) jmin (1.0, (tSec - P.lfo.delay) / P.lfo.fade) : 1.0f;
                        lfo = lfoValue (P.lfo.retrigger ? v.lfoPhase : globalLfoPhase, v) * fadeIn;
                    }
                    v.lfoPhase += lfoHz / sr; if (v.lfoPhase >= 1.0) { v.lfoPhase -= 1.0; v.rnd = random.nextFloat() * 2.0f - 1.0f; }
                }
                ++v.age2;
                // glide
                if (v.curNote != v.targetNote)
                {
                    const float d = v.targetNote - v.curNote;
                    const float stepN = (float) (v.glideRate / sr);
                    v.curNote = std::abs (d) <= stepN ? v.targetNote : v.curNote + (d > 0 ? stepN : -stepN);
                }
                // ---- pitch
                float semis = (v.curNote - (float) rootNote) + P.pitch + (P.fine + v.noteFine) * 0.01f + P.velToPitch * v.vel + bendSemis * (P.bendRange / 2.0f);
                if (P.pitchEnv.on) semis += P.pitchEnv.amount * pe;
                if (P.lfo.on && P.lfo.dest == LfoParams::ToPitch) semis += lfo * P.lfo.amount * 12.0f;
                if (mod > 0.001f) semis += mod * 0.5f * (float) std::sin ((double) v.age2 * (MathConstants<double>::twoPi * 5.5 / sr));   // mod wheel = vibrato
                const double step = std::exp2 (semis / 12.0) * bufRate / sr;
                // ---- read the sample (4-point Hermite)
                const double pos = v.pos;
                const int i0 = (int) std::floor (pos);
                if (! looping && (P.reverse ? i0 < s0 : i0 >= s1 - 1)) { v.active = false; break; }
                float sl = hermite (L, len, pos), sr2 = hermite (R, len, pos);
                if (xfLen > 0 && ! P.reverse && pos > le - xfLen)
                {
                    const float x = (float) ((pos - (le - xfLen)) / xfLen);
                    const double other = pos - (le - ls);
                    sl = sl * (1.0f - x) + hermite (L, len, other) * x;
                    sr2 = sr2 * (1.0f - x) + hermite (R, len, other) * x;
                }
                // ---- level
                float amp = gain * (1.0f - P.velToVolume + P.velToVolume * v.vel);
                amp *= P.volEnv.on ? (1.0f - P.volEnv.amount + P.volEnv.amount * ve) : 1.0f;
                if (P.lfo.on && P.lfo.dest == LfoParams::ToVolume) amp *= jlimit (0.0f, 2.0f, 1.0f + lfo * P.lfo.amount);
                // declick: fade in at the start, out near the region end (when not looping), and on choke/steal
                if (v.age2 < declickSamples) amp *= (float) (v.age2 / declickSamples);
                if (! looping && P.declick)
                {
                    const double left = P.reverse ? pos - s0 : (s1 - 1) - pos;
                    if (left < declickSamples * step) amp *= (float) jmax (0.0, left / (declickSamples * step));
                }
                if (v.released && ! P.volEnv.on && ! v.fadingOut) fadeOut (v, 0.003f);       // no envelope: a note-off just ends it (cleanly)
                if (v.fadingOut) { amp *= v.fade; v.fade -= v.fadeStep; if (v.fade <= 0) { v.active = false; break; } }
                if (v.released && P.volEnv.on && ! v.vol.active()) { v.active = false; break; }
                // envelope ran down to a zero sustain (e.g. hold up, decay / sustain down): the sound is over
                if (P.volEnv.on && P.volEnv.amount >= 0.999f && P.volEnv.sustain <= 0.0001f && v.vol.stage == ZEnvelope::Sustain && ! v.fadingOut) fadeOut (v, 0.003f);
                // ---- stereo
                if (P.swapLR) std::swap (sl, sr2);
                if (P.invert) { sl = -sl; sr2 = -sr2; }
                if (P.width != 1.0f) { const float m = 0.5f * (sl + sr2), sd = 0.5f * (sl - sr2) * P.width; sl = m + sd; sr2 = m - sd; }
                // ---- filter
                // per-step Mod X / Mod Y work even when the filter is off (they switch on a low-pass for that note)
                const bool noteMod = std::abs (v.modX - 0.5f) > 0.001f || v.modY > 0.001f;
                const int ftype = P.filterType != SamplerParams::FilterOff ? P.filterType : (noteMod ? (int) SamplerParams::LowPass : (int) SamplerParams::FilterOff);
                if (ftype != SamplerParams::FilterOff)
                {
                    if ((v.age2 & 15) == 1 || v.age2 <= 1)
                    {
                        const float baseCut = P.filterType != SamplerParams::FilterOff ? P.cutoff : 20000.0f;
                        const float res = jlimit (0.0f, 0.98f, (P.filterType != SamplerParams::FilterOff ? P.resonance : 0.1f) + v.modY * 0.85f);
                        float oct = P.filterEnv.on ? P.filterEnv.amount * fe : 0.0f;
                        oct += (v.modX - 0.5f) * 8.0f;
                        oct += P.velToFilter * (v.vel - 1.0f) * 4.0f + P.keyTrack * (v.curNote - 60.0f) / 12.0f;
                        if (P.lfo.on && P.lfo.dest == LfoParams::ToFilter) oct += lfo * P.lfo.amount * 4.0f;
                        v.svf.set ((float) jlimit (20.0, sr * 0.45, (double) baseCut * std::exp2 (oct)), res, sr);
                    }
                    v.svf.process (sl, sr2, ftype);
                }
                float gl = v.gl, gr = v.gr;
                if (P.lfo.on && P.lfo.dest == LfoParams::ToPan) { const float pn = jlimit (-1.0f, 1.0f, v.pan + lfo * P.lfo.amount); gl = panL (pn); gr = panR (pn); }
                l[i] += sl * amp * gl;
                r[i] += sr2 * amp * gr;
                // ---- advance
                double np = pos + (P.reverse ? -step : step) * v.dir;
                if (looping)
                {
                    if (P.loop == SamplerParams::LoopForward)
                    {
                        if (! P.reverse && np >= le) np -= (le - ls);
                        else if (P.reverse && np < ls) np += (le - ls);
                    }
                    else
                    {
                        const int d = (P.reverse ? -1 : 1) * v.dir;
                        if (np >= le && d > 0) { np = le - (np - le); v.dir = -v.dir; }
                        else if (np < ls && d < 0) { np = ls + (ls - np); v.dir = -v.dir; }
                    }
                }
                v.pos = np;
            }
        }
        globalLfoPhase += lfoHz * n / sr; globalLfoPhase -= std::floor (globalLfoPhase);
    }

private:
    struct Layer { std::unique_ptr<SamplerInstrument> inst; SampleLayer def; };
    std::vector<Layer> layers;
    SamplerParams layerParams (const SampleLayer& d) const
    {
        auto p = params; p.gainDb += d.gainDb; p.pitch += d.pitch;
        p.chokeGroup = 0;                 // the main sound handles choking for the whole stack
        return p;
    }

    struct Svf
    {
        float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;
        float ic1[2] {}, ic2[2] {};
        void set (float hz, float res, double rate)
        {
            g = (float) std::tan (MathConstants<double>::pi * hz / rate);
            k = 2.0f - 1.9f * jlimit (0.0f, 1.0f, res);
            a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        }
        void process (float& l, float& r, int type)
        {
            float* io[2] = { &l, &r };
            for (int c = 0; c < 2; ++c)
            {
                const float v0 = *io[c];
                const float v3 = v0 - ic2[c];
                const float v1 = a1 * ic1[c] + a2 * v3;
                const float v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
                ic1[c] = 2 * v1 - ic1[c]; ic2[c] = 2 * v2 - ic2[c];
                *io[c] = type == SamplerParams::LowPass ? v2 : type == SamplerParams::HighPass ? v0 - k * v1 - v2 : v1;
            }
        }
    };
    struct Voice
    {
        bool active = false, released = false, fadingOut = false;
        double pos = 0, lfoPhase = 0; int dir = 1;
        float vel = 1, pan = 0, gl = 1, gr = 1, fade = 1, fadeStep = 0, rnd = 0;
        int note = 60; float curNote = 60, targetNote = 60; double glideRate = 0;
        float noteFine = 0, modX = 0.5f, modY = 0;      // per-step graph values
        uint32 age = 0; int64 age2 = 0;
        ZEnvelope vol, pit, flt;
        Svf svf;
    };

    static float hermite (const float* d, int len, double pos)
    {
        const int i = (int) std::floor (pos);
        const float f = (float) (pos - i);
        auto at = [d, len] (int k) { return d[jlimit (0, len - 1, k)]; };
        const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
        const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
    double glideRate() const { return params.glide > 0.0005f ? 12.0 / params.glide : 1.0e9; }        // semitones per second (an octave in `glide` s)
    double lfoRate() const
    {
        const auto& d = lfoDivisions();
        if (params.lfo.sync > 0 && params.lfo.sync < (int) d.size()) return (tempo / 60.0) / d[(size_t) params.lfo.sync].second;
        return params.lfo.rate;
    }
    float lfoValue (double phase, const Voice& v) const
    {
        const float ph = (float) (phase - std::floor (phase));
        switch (params.lfo.wave)
        {
            case LfoParams::Triangle: return 1.0f - 4.0f * std::abs (ph - 0.5f);
            case LfoParams::Square:   return ph < 0.5f ? 1.0f : -1.0f;
            case LfoParams::Saw:      return 2.0f * ph - 1.0f;
            case LfoParams::Random:   return v.rnd;
            default:                  return std::sin (ph * MathConstants<float>::twoPi);
        }
    }
    void fadeOut (Voice& v, float seconds) { v.fadingOut = true; v.fadeStep = (float) (1.0 / jmax (1.0, seconds * sr)); }
    void startVoice (int pitch, float velocity, float fromNote)
    {
        Voice* slot = nullptr;
        for (auto& v : voices) if (! v.active) { slot = &v; break; }
        if (slot == nullptr)
        {
            for (auto& v : voices) if (slot == nullptr || v.age < slot->age) slot = &v;      // all busy: reuse the oldest
        }
        auto& v = *slot;
        v = Voice();
        const int len = buffer->getNumSamples();
        const int s0 = jlimit (0, len - 2, (int) (params.start * (len - 1))), s1 = jlimit (s0 + 1, len - 1, (int) (params.end * (len - 1)));
        v.active = true; v.vel = jlimit (0.0f, 1.0f, velocity); v.note = pitch; v.targetNote = (float) pitch;
        v.curNote = params.voiceMode != SamplerParams::Poly && params.glide > 0.0005f ? fromNote : (float) pitch;
        v.glideRate = glideRate();
        v.pan = nextPan; v.gl = panL (nextPan); v.gr = panR (nextPan);
        v.noteFine = nextFine; v.modX = nextModX; v.modY = nextModY;
        v.pos = params.reverse ? (double) (s1 - 1) : (double) s0;
        v.age = ++ageCounter;
        v.vol.start (params.volEnv, sr); v.pit.start (params.pitchEnv, sr); v.flt.start (params.filterEnv, sr);
        v.rnd = random.nextFloat() * 2.0f - 1.0f;
    }

    std::shared_ptr<AudioBuffer<float>> buffer;
    double bufRate = 44100; int rootNote = 60;
    SamplerParams params;
    std::array<Voice, 64> voices;
    std::vector<int> held;
    uint32 ageCounter = 0;
    double globalLfoPhase = 0;
    float bendSemis = 0;
    Random random;
};

// ---------------------------------------------------------------- AU / VST3 instrument
// The engine renders channels in pieces between note events; each piece runs the plugin once with the
// notes that start there at offset 0 (hosts may always call plugins with smaller blocks).
class PluginInstrument : public Instrument
{
public:
    explicit PluginInstrument (std::shared_ptr<AudioPluginInstance> p) : plugin (std::move (p))
    {
        buf.setSize (jmax (2, plugin->getTotalNumOutputChannels(), plugin->getTotalNumInputChannels()), 4096);
        midi.ensureSize (2048);
        midi.addEvent (MidiMessage::allNotesOff (1), 0);   // a fresh wrapper never leaves old notes hanging
    }
    void prepare (double sampleRate) override { sr = sampleRate; }
    void noteOn (int pitch, float velocity, bool) override
    {
        midi.addEvent (MidiMessage::noteOn (1, jlimit (0, 127, pitch), (uint8) jlimit (1, 127, (int) std::round (velocity * 127.0f))), 0);
        held.insert (pitch);
    }
    void noteOff (int pitch) override { midi.addEvent (MidiMessage::noteOff (1, jlimit (0, 127, pitch)), 0); held.erase (pitch); }
    void allOff() override { midi.addEvent (MidiMessage::allNotesOff (1), 0); held.clear(); }
    void setBend (float semitones) override
    {
        Instrument::setBend (semitones);
        midi.addEvent (MidiMessage::pitchWheel (1, jlimit (0, 16383, 8192 + (int) (semitones / 2.0f * 8191.0f))), 0);
    }
    void setMod (float amount) override { Instrument::setMod (amount); midi.addEvent (MidiMessage::controllerEvent (1, 1, jlimit (0, 127, (int) (amount * 127))), 0); }
    void render (float* l, float* r, int n) override
    {
        int done = 0;
        while (done < n)
        {
            const int k = jmin (n - done, buf.getNumSamples(), jmax (32, plugin->getBlockSize()));
            buf.clear (0, k);
            AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), k);
            plugin->processBlock (view, midi);
            midi.clear();
            FloatVectorOperations::add (l + done, view.getReadPointer (0), k);
            FloatVectorOperations::add (r + done, view.getReadPointer (view.getNumChannels() > 1 ? 1 : 0), k);
            done += k;
        }
    }
    AudioPluginInstance* get() const { return plugin.get(); }
private:
    std::shared_ptr<AudioPluginInstance> plugin;
    AudioBuffer<float> buf;
    MidiBuffer midi;
    std::set<int> held;
};
// a plugin channel whose instrument isn't installed: plays nothing
class SilentInstrument : public Instrument
{
public:
    void noteOn (int, float, bool) override {}
    void noteOff (int) override {}
    void allOff() override {}
    void render (float*, float*, int) override {}
};

inline std::unique_ptr<Instrument> makeInstrument (const Channel& c, std::shared_ptr<AudioBuffer<float>> sample = nullptr, double sampleRate = 44100)
{
    switch (c.type)
    {
        case InstType::Plugin:
            if (c.plugin != nullptr) return std::make_unique<PluginInstrument> (c.plugin);
            return std::make_unique<SilentInstrument>();
        case InstType::Drum:  return std::make_unique<DrumInstrument> (c.drum);
        case InstType::Synth: return std::make_unique<SynthInstrument> (c.synth);
        case InstType::Sampler:
        default:
        {
            auto s = std::make_unique<SamplerInstrument>();
            s->setSample (std::move (sample), sampleRate, c.rootNote);
            s->setParams (c.sampler);
            return s;
        }
    }
}

// render one drum hit offline (used to build the built-in sound pack)
inline AudioBuffer<float> renderDrumHit (DrumKind k, DrumInstrument::Shape sh, unsigned seed, int pitch, double sr, double seconds)
{
    DrumInstrument d (k, sh, seed);
    d.prepare (sr);
    AudioBuffer<float> b (2, (int) (sr * seconds));
    b.clear();
    d.noteOn (pitch, 1.0f);
    d.render (b.getWritePointer (0), b.getWritePointer (1), b.getNumSamples());
    // trim trailing silence + tiny fade
    int end = b.getNumSamples();
    while (end > 64 && std::abs (b.getSample (0, end - 1)) < 1e-4f) --end;
    b.setSize (2, jmax (64, end), true);
    const float pk = b.getMagnitude (0, b.getNumSamples());
    if (pk > 0) b.applyGain (0.89f / pk);
    b.applyGainRamp (b.getNumSamples() - 32, 32, 1.0f, 0.0f);
    return b;
}

} // namespace zs
