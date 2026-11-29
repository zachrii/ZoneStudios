// Zone Sampler: objective tests on rendered audio
#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#define private public
#include "Engine.h"
#include "AppState.h"
#undef private
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }
static const double SR = 48000;

// a test "808": sine at 55 Hz (A1) for 2 s, recorded with root A1 (33)
static std::shared_ptr<AudioBuffer<float>> sine (double hz, double secs, double sr = SR, float amp = 0.8f)
{
    auto b = std::make_shared<AudioBuffer<float>> (2, (int) (secs * sr));
    for (int i = 0; i < b->getNumSamples(); ++i) { const float v = amp * (float) std::sin (2 * MathConstants<double>::pi * hz * i / sr); b->setSample (0, i, v); b->setSample (1, i, v); }
    return b;
}
struct Out { std::vector<float> l, r; };
static Out run (SamplerInstrument& s, int samples, std::function<void (int)> at = nullptr, int block = 256)
{
    Out o; o.l.assign ((size_t) samples, 0); o.r.assign ((size_t) samples, 0);
    for (int p = 0; p < samples; p += block)
    {
        const int n = jmin (block, samples - p);
        if (at) at (p);
        s.render (o.l.data() + p, o.r.data() + p, n);
    }
    return o;
}
static float rms (const std::vector<float>& x, double t0, double t1) { double a = 0; int c = 0; for (int i = (int) (t0 * SR); i < (int) (t1 * SR) && i < (int) x.size(); ++i) { a += x[(size_t) i] * x[(size_t) i]; ++c; } return c ? (float) std::sqrt (a / c) : 0; }
// frequency by zero crossings in a window
static double freq (const std::vector<float>& x, double t0, double t1)
{
    int z = 0; double first = -1, last = -1;
    for (int i = (int) (t0 * SR) + 1; i < (int) (t1 * SR) && i < (int) x.size(); ++i)
        if (x[(size_t) i - 1] < 0 && x[(size_t) i] >= 0) { const double t = i / SR; if (first < 0) first = t; last = t; ++z; }
    return z > 1 ? (z - 1) / (last - first) : 0;
}
static float maxJump (const std::vector<float>& x) { float m = 0; for (size_t i = 1; i < x.size(); ++i) m = jmax (m, std::abs (x[i] - x[i - 1])); return m; }

int main()
{
    ScopedJuceInitialiser_GUI init;
    auto smp = sine (55.0, 3.0);

    auto make = [&] (std::function<void (SamplerParams&)> f)
    {
        auto s = std::make_unique<SamplerInstrument>();
        s->prepare (SR); s->setSample (smp, SR, 33);
        SamplerParams p; p.setFollowNoteLength (true); p.volEnv.attack = 0.001f; p.volEnv.decay = 0; p.volEnv.sustain = 1; p.volEnv.release = 0.05f;
        if (f) f (p);
        s->setParams (p);
        return s;
    };

    { // root note / pitch
        auto s = make (nullptr); s->noteOn (33, 1.0f);
        auto o = run (*s, (int) SR);
        check (std::abs (freq (o.l, 0.2, 0.9) - 55.0) < 0.5, "plays at the recorded pitch on its root note (" + String (freq (o.l, 0.2, 0.9), 2) + " Hz)");
        s = make (nullptr); s->noteOn (45, 1.0f); o = run (*s, (int) SR);
        check (std::abs (freq (o.l, 0.2, 0.9) - 110.0) < 1.0, "an octave up plays at 110 Hz (" + String (freq (o.l, 0.2, 0.9), 2) + ")");
        s = make ([] (SamplerParams& p) { p.pitch = -12; p.fine = 50; }); s->noteOn (33, 1.0f); o = run (*s, (int) SR);
        check (std::abs (freq (o.l, 0.2, 0.9) - 55.0 / 2 * std::pow (2.0, 0.5 / 12)) < 0.4, "pitch -12 + fine +50 cents (" + String (freq (o.l, 0.2, 0.9), 2) + ")");
    }
    { // pitch envelope: the 808 drop
        auto s = make ([] (SamplerParams& p) { p.pitchEnv.on = true; p.pitchEnv.amount = 12; p.pitchEnv.attack = 0; p.pitchEnv.hold = 0.05f; p.pitchEnv.decay = 0.1f; p.pitchEnv.sustain = 0; });
        s->noteOn (33, 1.0f); auto o = run (*s, (int) SR);
        const double early = freq (o.l, 0.0, 0.045), late = freq (o.l, 0.3, 0.9);
        check (std::abs (early - 110) < 4 && std::abs (late - 55) < 0.5, "pitch envelope: starts an octave up and drops to the note (" + String (early, 1) + " Hz -> " + String (late, 1) + " Hz)");
    }
    { // volume envelope ADSR
        auto s = make ([] (SamplerParams& p) { p.volEnv.attack = 0.2f; p.volEnv.decay = 0.2f; p.volEnv.sustain = 0.5f; p.volEnv.release = 0.3f; });
        s->noteOn (33, 1.0f);
        auto o = run (*s, (int) (SR * 2), [&] (int pos) { if (pos == 256 * (int) (1.0 * SR / 256)) s->noteOff (33); });
        const float a = rms (o.l, 0.0, 0.05), peak = rms (o.l, 0.19, 0.23), sus = rms (o.l, 0.6, 0.9), rel = rms (o.l, 1.4, 1.5);
        check (a < peak * 0.35f, "attack ramps up (" + String (a, 3) + " vs " + String (peak, 3) + ")");
        check (std::abs (sus / peak - 0.5f) < 0.06f, "sustain holds at 50% (" + String (sus / peak, 3) + ")");
        check (rel < 0.002f, "release fades to silence after note-off");
        check (s->activeVoices() == 0, "voice is freed after release");
    }
    { // one-shot ignores note-off, region start/end
        auto s = make ([] (SamplerParams& p) { p.setFollowNoteLength (false); p.end = 0.25f; });
        s->noteOn (33, 1.0f); auto o = run (*s, (int) (SR * 2), [&] (int pos) { if (pos == 2560) s->noteOff (33); });
        check (rms (o.l, 0.3, 0.7) > 0.3f, "one-shot keeps playing after note-off");
        check (rms (o.l, 0.76, 0.9) < 1e-4f, "sample end at 25% stops it at 0.75 s");
        check (maxJump (o.l) < 0.05f, "no click at the end (declick)");
    }
    { // reverse
        auto s = make ([] (SamplerParams& p) { p.reverse = true; p.setFollowNoteLength (false); });
        s->noteOn (33, 1.0f); auto o = run (*s, (int) (SR * 3.2));
        check (rms (o.l, 0.1, 2.8) > 0.3f && rms (o.l, 3.05, 3.2) < 1e-4f, "reverse plays the whole sample backwards and ends");
    }
    { // looping forever while held
        auto s = make ([] (SamplerParams& p) { p.loop = SamplerParams::LoopForward; p.loopStart = 0.2f; p.loopEnd = 0.4f; p.crossfade = 0.1f; });
        s->noteOn (33, 1.0f); auto o = run (*s, (int) (SR * 6));
        check (rms (o.l, 5.0, 6.0) > 0.3f, "forward loop keeps sounding past the sample length");
        auto p2 = make ([] (SamplerParams& p) { p.loop = SamplerParams::LoopPingPong; p.loopStart = 0.2f; p.loopEnd = 0.4f; });
        p2->noteOn (33, 1.0f); auto o2 = run (*p2, (int) (SR * 6));
        check (rms (o2.l, 5.0, 6.0) > 0.3f && maxJump (o2.l) < 0.05f, "ping-pong loop keeps sounding without clicks");
    }
    { // filter + filter envelope
        auto noise = std::make_shared<AudioBuffer<float>> (2, (int) SR * 2);
        Random rnd (7); for (int i = 0; i < noise->getNumSamples(); ++i) { const float v = rnd.nextFloat() * 2 - 1; noise->setSample (0, i, v * 0.5f); noise->setSample (1, i, v * 0.5f); }
        auto s = std::make_unique<SamplerInstrument>(); s->prepare (SR); s->setSample (noise, SR, 60);
        SamplerParams p; p.setFollowNoteLength (false); s->setParams (p); s->noteOn (60, 1.0f); auto open = run (*s, (int) SR);
        p.filterType = SamplerParams::LowPass; p.cutoff = 200; s->setParams (p); s->noteOn (60, 1.0f); auto closed = run (*s, (int) SR);
        check (rms (closed.l, 0.2, 0.8) < rms (open.l, 0.2, 0.8) * 0.3f, "low-pass at 200 Hz removes most of the noise");
        p.filterEnv.on = true; p.filterEnv.amount = 6; p.filterEnv.attack = 0; p.filterEnv.decay = 0.3f; p.filterEnv.sustain = 0;
        s->setParams (p); s->noteOn (60, 1.0f); auto env = run (*s, (int) SR);
        check (rms (env.l, 0.0, 0.05) > rms (env.l, 0.6, 0.9) * 2.0f, "filter envelope opens it at the start, then closes");
    }
    { // velocity
        auto s = make (nullptr); s->noteOn (33, 1.0f); auto loud = run (*s, (int) (SR * 0.5));
        s = make (nullptr); s->noteOn (33, 0.5f); auto soft = run (*s, (int) (SR * 0.5));
        check (std::abs (rms (soft.l, 0.1, 0.4) / rms (loud.l, 0.1, 0.4) - 0.5f) < 0.02f, "velocity 50% = half the level");
        s = make ([] (SamplerParams& p) { p.velToVolume = 0; }); s->noteOn (33, 0.5f); auto flat = run (*s, (int) (SR * 0.5));
        check (std::abs (rms (flat.l, 0.1, 0.4) - rms (loud.l, 0.1, 0.4)) < 0.01f, "velocity-to-volume 0 ignores velocity");
    }
    { // mono legato glide
        auto s = make ([] (SamplerParams& p) { p.voiceMode = SamplerParams::Legato; p.glide = 0.2f; });
        s->noteOn (33, 1.0f);
        auto o = run (*s, (int) (SR * 1.5), [&] (int pos) { if (pos == 256 * (int) (0.5 * SR / 256)) s->noteOn (45, 1.0f); });
        check (s->activeVoices() == 1, "legato: one voice only");
        const double before = freq (o.l, 0.2, 0.45), during = freq (o.l, 0.54, 0.62), after = freq (o.l, 1.0, 1.4);
        check (std::abs (before - 55) < 0.6 && during > 60 && during < 105 && std::abs (after - 110) < 1.0,
               "glide slides 55 -> 110 Hz (" + String (before, 1) + " / " + String (during, 1) + " / " + String (after, 1) + ")");
        check (maxJump (o.l) < 0.05f, "legato note change doesn't click");
        // mono, releasing the top note falls back to the held one
        s->noteOff (45); auto o2 = run (*s, (int) (SR * 0.8));
        check (std::abs (freq (o2.l, 0.4, 0.75) - 55) < 0.8, "releasing the newer key glides back to the held one");
    }
    { // poly + voice limit + cut itself
        auto s = make ([] (SamplerParams& p) { p.maxVoices = 3; });
        for (int k = 0; k < 6; ++k) s->noteOn (33 + k, 1.0f);
        run (*s, (int) (SR * 0.05));
        check (s->activeVoices() == 3, "voice limit 3 keeps 3 voices (" + String (s->activeVoices()) + ")");
        s = make ([] (SamplerParams& p) { p.cutItself = true; });
        s->noteOn (33, 1.0f); run (*s, 4800); s->noteOn (33, 1.0f); auto o = run (*s, 4800);
        check (s->activeVoices() == 1, "cut itself: a new hit replaces the old one");
    }
    { // LFO synced to tempo, to volume
        auto s = make ([] (SamplerParams& p) { p.lfo.on = true; p.lfo.dest = LfoParams::ToVolume; p.lfo.amount = 1.0f; p.lfo.wave = LfoParams::Square; p.lfo.sync = 5; });  // 1/4
        s->tempo = 120; s->noteOn (33, 1.0f); auto o = run (*s, (int) (SR * 2));
        const float hi = rms (o.l, 0.05, 0.2), lo = rms (o.l, 0.3, 0.45);
        check (hi > 0.5f && lo < 0.02f, "LFO synced to 1/4 at 120 BPM: on for 0.25 s, off for 0.25 s");
    }
    { // engine: choke group (closed hat cuts open hat)
        AppState st;
        st.edit ([&] (Project& p)
        {
            p.channels.clear();
            for (int k = 0; k < 2; ++k) { Channel c; c.type = InstType::Sampler; c.name = k == 0 ? "open" : "closed"; c.sampler.chokeGroup = 1; c.sampler.setFollowNoteLength (false); p.channels.push_back (c); }
        }, true);
        st.engine.sampleRate = SR; st.engine.rebuildInstruments();
        for (auto* in : { st.engine.instruments[0].get(), st.engine.instruments[1].get() }) { auto* s = dynamic_cast<SamplerInstrument*> (in); s->prepare (SR); s->setSample (smp, SR, 60); }
        st.engine.previewNote (0, 60, 1.0f, 2.0);
        AudioBuffer<float> out (2, 512); float* outs[2] = { out.getWritePointer (0), out.getWritePointer (1) };
        for (int k = 0; k < 10; ++k) { const ScopedLock sl (st.project.lock); st.engine.instruments[0]->render (out.getWritePointer (0), out.getWritePointer (1), 512); }
        check (dynamic_cast<SamplerInstrument*> (st.engine.instruments[0].get())->activeVoices() == 1, "open hat playing");
        st.engine.previewNote (1, 60, 1.0f, 2.0);
        for (int k = 0; k < 10; ++k) { const ScopedLock sl (st.project.lock); st.engine.instruments[0]->render (out.getWritePointer (0), out.getWritePointer (1), 512); }
        check (dynamic_cast<SamplerInstrument*> (st.engine.instruments[0].get())->activeVoices() == 0, "closed hat in the same choke group cuts the open hat");
        check (dynamic_cast<SamplerInstrument*> (st.engine.instruments[1].get())->activeVoices() == 1, "...and plays itself");
        ignoreUnused (outs);
    }
    { // save / load
        SamplerParams p; p.pitchEnv.on = true; p.pitchEnv.amount = 7; p.lfo.on = true; p.lfo.sync = 6; p.loop = 2; p.chokeGroup = 3; p.voiceMode = 2; p.glide = 0.12f; p.filterType = 1; p.cutoff = 900;
        XmlElement e ("Ch"); p.writeLegacy (e);
        SamplerParams q; q.readLegacy (e);
        check (q.pitchEnv.on && q.pitchEnv.amount == 7 && q.lfo.on && q.lfo.sync == 6 && q.loop == 2 && q.chokeGroup == 3 && q.voiceMode == 2 && std::abs (q.glide - 0.12f) < 1e-6 && q.filterType == 1 && q.cutoff == 900,
               "every sampler setting saves and loads");
        XmlElement old ("Ch"); old.setAttribute ("sa", 0.2); old.setAttribute ("sr", 0.7); old.setAttribute ("sp", 5); old.setAttribute ("sone", false);
        SamplerParams r; r.readLegacy (old);
        check (std::abs (r.volEnv.attack - 0.2f) < 1e-6 && std::abs (r.volEnv.release - 0.7f) < 1e-6 && r.pitch == 5 && ! r.oneShot, "projects from 2.1 open with their sampler settings");
    }
    { // CPU: 64 voices, filter + LFO + envelopes
        auto s = make ([] (SamplerParams& p) { p.maxVoices = 64; p.filterType = 1; p.filterEnv.on = true; p.pitchEnv.on = true; p.lfo.on = true; p.setFollowNoteLength (false); });
        for (int k = 0; k < 64; ++k) s->noteOn (20 + k, 0.8f);
        const auto t0 = Time::getMillisecondCounterHiRes();
        run (*s, (int) SR);
        const double ms = Time::getMillisecondCounterHiRes() - t0;
        std::printf ("      64 voices, 1 s of audio rendered in %.1f ms (%.1f%% of one core)\n", ms, ms / 10.0);
        check (ms < 400, "64 full voices render far faster than real time");
    }
    std::printf (fails == 0 ? "\nALL PASS\n" : "\n%d FAILED\n", fails);
    return fails;
}
