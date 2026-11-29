#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#include "AppState.h"
#include "ChannelRack.h"
#include "ProjectIO.h"
#undef private
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static const double SR = 48000;
static std::vector<float> play (SynthParams p, int note, double secs)
{
    SynthInstrument s (p); s.prepare (SR);
    std::vector<float> l ((size_t) (secs * SR)), r (l.size());
    s.noteOn (note, 1.0f);
    for (size_t i = 0; i < l.size(); i += 256) s.render (l.data() + i, r.data() + i, (int) jmin ((size_t) 256, l.size() - i));
    return l;
}
static double mag (const std::vector<float>& x, double f, double t0, double t1)
{ const int a = (int) (t0 * SR), b = (int) (t1 * SR); double w = 2 * std::cos (2 * MathConstants<double>::pi * f / SR), q1 = 0, q2 = 0;
  for (int i = a; i < b; ++i) { const double hann = 0.5 - 0.5 * std::cos (2 * MathConstants<double>::pi * (i - a) / (b - a)); double q0 = w * q1 - q2 + x[(size_t) i] * hann; q2 = q1; q1 = q0; } return std::sqrt (std::max (0.0, q1 * q1 + q2 * q2 - w * q1 * q2)) / (b - a) * 4; }
int main()
{
    auto home = File ("/tmp/zs_home6"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    const double A = 220;   // note 57
    // ---- FM: ratio 1, index 3 -> strong harmonics; index decays -> darker later
    SynthParams fm; fm.wave = SynthParams::kFM; fm.cutoff = 18000; fm.resonance = 0; fm.sustain = 1; fm.fmRatio = 1; fm.fmIndex = 3; fm.fmDecay = 0.3f; fm.attack = 0.001f;
    auto x = play (fm, 57, 2.0);
    const double early3 = mag (x, A * 3, 0.02, 0.12) / mag (x, A, 0.02, 0.12), late3 = mag (x, A * 3, 1.5, 1.9) / mag (x, A, 1.5, 1.9);
    check (early3 > 0.3 && late3 < early3 * 0.6, "FM: bright attack (3rd harm " + String (early3, 2) + ") that mellows (" + String (late3, 2) + ")");
    SynthParams fm2 = fm; fm2.fmRatio = 3.5f; fm2.fmDecay = 4.0f;
    auto y = play (fm2, 57, 0.6);
    check (mag (y, A * 4.5, 0.1, 0.5) > 0.02 && mag (y, A * 2.5, 0.1, 0.5) > 0.02, "FM ratio 3.5: inharmonic bell partials (" + String (mag (y, A * 4.5, 0.1, 0.5), 3) + ", " + String (mag (y, A * 2.5, 0.1, 0.5), 3) + ")");
    SynthParams fm0 = fm; fm0.fmIndex = 0;
    auto z = play (fm0, 57, 0.5);
    check (mag (z, A * 2, 0.1, 0.4) < mag (z, A, 0.1, 0.4) * 0.01, "FM amount 0 = pure sine");
    // ---- wavetable
    SynthParams wt; wt.wave = SynthParams::kWavetable; wt.cutoff = 18000; wt.resonance = 0; wt.sustain = 1; wt.attack = 0.001f; wt.wtLfoDepth = 0;
    wt.wtPos = 0; auto s0 = play (wt, 57, 0.5);
    wt.wtPos = 2.0f / 7.0f; auto s2 = play (wt, 57, 0.5);
    check (mag (s0, A * 2, 0.1, 0.4) < 0.005 && mag (s2, A * 2, 0.1, 0.4) / mag (s2, A, 0.1, 0.4) > 0.4, "Wavetable: position 0 = sine, 2/7 = saw");
    wt.wtPos = 0.5f; wt.wtLfoDepth = 1.0f; wt.wtLfoRate = 1.0f; auto sl = play (wt, 57, 1.0);
    const double a1 = mag (sl, A * 2, 0.20, 0.30) / mag (sl, A, 0.20, 0.30), a2 = mag (sl, A * 2, 0.70, 0.80) / mag (sl, A, 0.70, 0.80);
    check (std::abs (a1 - a2) > 0.1, "Wavetable LFO morphs the tone (" + String (a1, 2) + " vs " + String (a2, 2) + ")");
    // aliasing: saw frame at 3.5 kHz -> energy at non-harmonic frequencies stays tiny
    wt.wtPos = 2.0f / 7.0f; wt.wtLfoDepth = 0; auto hi = play (wt, 105, 0.5);    // A7 = 3520 Hz
    const double f = 3520, fund = mag (hi, f, 0.1, 0.4);
    double worst = 0; for (double g = 500; g < 22000; g += 97) { bool harm = false; for (int h = 1; h < 8; ++h) if (std::abs (g - f * h) < 120) harm = true; if (! harm) worst = jmax (worst, mag (hi, g, 0.1, 0.4)); }
    check (worst < fund * 0.01, "Wavetable high notes don't alias (worst " + String (Decibels::gainToDecibels (worst / fund), 1) + " dB)");
    // ---- save / load + editor knobs
    auto* st = new AppState();
    st->project.channels.clear();
    const int fmPreset = [] { for (int i = 0; i < (int) synthPresets().size(); ++i) if (String (synthPresets()[(size_t) i].name) == "FM Bell") return i; return -1; }();
    check (fmPreset > 0, "FM Bell preset exists");
    st->addChannel (AppState::makeSynth (fmPreset));
    check (st->project.channels[0].synth.wave == SynthParams::kFM && st->project.channels[0].synth.fmRatio == 3.5f, "preset carries the FM settings");
    {
        SoundEditor ed (*st, 0);
        check (ed.knobs.size() == ed.baseKnobs + 4, "FM shows 4 engine knobs");
        ed.combo2.setSelectedId (SynthParams::kWavetable + 1, sendNotificationSync);
        check (ed.knobs.size() == ed.baseKnobs + 3 && st->project.channels[0].synth.wave == SynthParams::kWavetable, "switching to Wavetable swaps the knobs");
        ed.knobs[ed.baseKnobs]->setValue (0.77, sendNotificationSync);
        check (std::abs (st->project.channels[0].synth.wtPos - 0.77f) < 1e-4f, "WT POSITION knob edits the sound");
        ed.combo2.setSelectedId (1, sendNotificationSync);
        check (ed.knobs.size() == ed.baseKnobs, "classic wave hides the engine knobs");
        ed.combo2.setSelectedId (SynthParams::kWavetable + 1, sendNotificationSync);
    }
    File pf ("/tmp/zs_synth.zsp"); ProjectIO::save (*st, pf);
    AppState st2; ProjectIO::load (st2, pf, nullptr);
    check (st2.project.channels[0].synth.wave == SynthParams::kWavetable && std::abs (st2.project.channels[0].synth.wtPos - 0.77f) < 1e-4f && st2.project.channels[0].synth.fmRatio == 3.5f, "engine settings survive save / load");
    delete st;
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
