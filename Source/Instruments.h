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
    virtual void setBend (float semitones) { bendRatio = std::pow (2.0, semitones / 12.0); }
    virtual void setMod (float amount) { mod = amount; }
    double bendRatio = 1.0; float mod = 0.0f;
    static float panL (float p) { return std::sqrt (0.5f * (1.0f - p)) * 1.414f; }
    static float panR (float p) { return std::sqrt (0.5f * (1.0f + p)) * 1.414f; }
    virtual void noteOff (int pitch) = 0;
    virtual void allOff() = 0;
    // ADDS stereo output into out[0], out[1] for n samples
    virtual void render (float* l, float* r, int n) = 0;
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
    explicit SynthInstrument (const SynthParams& p) : params (p) {}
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
        v->freq = v->targetFreq = 440.0 * std::pow (2.0, (pitch + params.octave * 12 - 69) / 12.0); v->glideFrom = -1;
        for (int k = 0; k < 7; ++k) v->ph[k] = (double) k / 7.0;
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
        const double g = std::tan (MathConstants<double>::pi * jlimit (40.0, sr * 0.45, (double) params.cutoff * (1.0 + mod * 4.0)) / sr);
        const double k = 2.0 - 1.9 * jlimit (0.0f, 1.0f, params.resonance);
        const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        for (auto& v : voices)
        {
            if (! v.active) continue;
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
        double freq = 440, targetFreq = 440, glideFrom = -1, glideT = 0, ph[7] {}, ic1 = 0, ic2 = 0;
        ADSR adsr;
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
            default:
            {
                const double ph = v.ph[0];
                out = 4.0 * std::abs (ph - 0.5) - 1.0;
                v.ph[0] += dt; if (v.ph[0] >= 1.0) v.ph[0] -= 1.0;
                break;
            }
        }
        return (float) out;
    }

    SynthParams params;
    std::array<Voice, 16> voices;
};

// ---------------------------------------------------------------- sampler
class SamplerInstrument : public Instrument
{
public:
    void setSample (std::shared_ptr<AudioBuffer<float>> b, double rate, int root) { buffer = std::move (b); bufRate = rate; rootNote = root; }
    void setParams (const SamplerParams& p) { params = p; }

    void noteOn (int pitch, float velocity, bool slide = false) override
    {
        if (buffer == nullptr || buffer->getNumSamples() == 0) return;
        const double step = std::pow (2.0, (pitch - rootNote + params.pitch) / 12.0) * bufRate / sr;
        if (slide && ! plays.empty()) { plays.back().step = step; plays.back().pitch = pitch; return; }
        Play p; p.vel = velocity; p.step = step; p.pitch = pitch; p.gl = panL (nextPan); p.gr = panR (nextPan);
        p.pos = params.reverse ? buffer->getNumSamples() - 2 : 0;
        p.env.setSampleRate (sr);
        p.env.setParameters ({ jmax (0.0005f, params.attack), 0.0f, 1.0f, jmax (0.002f, params.release) });
        p.env.noteOn();
        if (plays.size() >= 12) plays.erase (plays.begin());
        plays.push_back (p);
    }
    void noteOff (int pitch) override
    {
        if (params.oneShot) return;
        for (auto& p : plays) if (p.pitch == pitch) p.env.noteOff();
    }
    void allOff() override { plays.clear(); }

    void render (float* l, float* r, int n) override
    {
        if (buffer == nullptr) return;
        const int len = buffer->getNumSamples(), chs = buffer->getNumChannels();
        const float* L = buffer->getReadPointer (0);
        const float* R = buffer->getReadPointer (chs > 1 ? 1 : 0);
        const double dir = params.reverse ? -1.0 : 1.0;
        for (auto& p : plays)
        {
            for (int i = 0; i < n; ++i)
            {
                const int i0 = (int) p.pos;
                if (i0 < 0 || i0 + 1 >= len || ! p.env.isActive()) { p.done = true; break; }
                const float f = (float) (p.pos - i0), e = p.env.getNextSample() * p.vel;
                l[i] += (L[i0] + (L[i0 + 1] - L[i0]) * f) * e * p.gl;
                r[i] += (R[i0] + (R[i0 + 1] - R[i0]) * f) * e * p.gr;
                p.pos += p.step * dir * bendRatio;
            }
        }
        plays.erase (std::remove_if (plays.begin(), plays.end(), [] (const Play& p) { return p.done; }), plays.end());
    }

private:
    struct Play { double pos = 0, step = 1; float vel = 1, gl = 1, gr = 1; int pitch = 60; bool done = false; ADSR env; };
    std::shared_ptr<AudioBuffer<float>> buffer;
    double bufRate = 44100; int rootNote = 60;
    SamplerParams params;
    std::vector<Play> plays;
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
