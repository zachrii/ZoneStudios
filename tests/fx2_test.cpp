#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include "Model.h"
#include "Theme.h"
#include "FX.h"
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static const double SR = 48000;
static void setP (ZoneFX& fx, const String& id, float v)
{
    for (auto* p : fx.getParameters()) if (auto* rp = dynamic_cast<RangedAudioParameter*> (p)) if (rp->getParameterID() == id) { rp->setValueNotifyingHost (rp->convertTo0to1 (v)); return; }
    std::printf ("  (no param %s)\n", id.toRawUTF8());
}
static void run (ZoneFX& fx, AudioBuffer<float>& b, AudioBuffer<float>* sc = nullptr)
{
    MidiBuffer m;
    for (int p = 0; p < b.getNumSamples(); p += 512)
    {
        const int n = jmin (512, b.getNumSamples() - p);
        AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, p, n);
        AudioBuffer<float> scv;
        if (sc) { scv = AudioBuffer<float> (sc->getArrayOfWritePointers(), 2, p, n); fx.sidechain = &scv; }
        fx.processBlock (view, m);
    }
}
static AudioBuffer<float> tone (double hz, double secs, float amp)
{
    AudioBuffer<float> b (2, (int) (secs * SR));
    for (int i = 0; i < b.getNumSamples(); ++i) { const float v = amp * (float) std::sin (2 * MathConstants<double>::pi * hz * i / SR); b.setSample (0, i, v); b.setSample (1, i, v); }
    return b;
}
static float rms (const AudioBuffer<float>& b, int s0, int s1) { return b.getRMSLevel (0, s0, s1 - s0); }
static double goertzel (const AudioBuffer<float>& b, double f, int s0, int s1)
{ double w = 2 * std::cos (2 * MathConstants<double>::pi * f / SR), q1 = 0, q2 = 0; for (int i = s0; i < s1; ++i) { double q0 = w * q1 - q2 + b.getSample (0, i); q2 = q1; q1 = q0; } return std::sqrt (q1 * q1 + q2 * q2 - w * q1 * q2) / (s1 - s0) * 2; }
int main()
{
    ScopedJuceInitialiser_GUI init;
    for (auto* id : { "strike", "gate", "deesser", "bitcrush", "tape", "vocoder" })
    {
        auto fx = createZoneFX (id);
        check (fx != nullptr && zoneFXDescription (id).name.isNotEmpty(), String ("registered: ") + id);
        // state round-trip
        fx->prepareToPlay (SR, 512);
        MemoryBlock mb; fx->getStateInformation (mb);
        auto fx2 = createZoneFX (id); fx2->setStateInformation (mb.getData(), (int) mb.getSize());
        // silence in -> silence out, no NaN on loud noise
        AudioBuffer<float> z (2, 4800); z.clear(); run (*fx, z);
        bool finite = true; AudioBuffer<float> nz (2, 48000); Random r (1); for (int c = 0; c < 2; ++c) for (int i = 0; i < 48000; ++i) nz.setSample (c, i, r.nextFloat() * 4 - 2);
        run (*fx, nz); for (int c = 0; c < 2; ++c) for (int i = 0; i < 48000; ++i) if (! std::isfinite (nz.getSample (c, i))) finite = false;
        check (finite && (std::string (id) == "vocoder" || z.getMagnitude (0, z.getNumSamples()) < 1e-6f), String (id) + ": silent on silence, stable on loud noise");
    }
    // ---- Strike: +100% attack raises the hit's first 5 ms relative to its tail
    auto hit = [] { AudioBuffer<float> b (2, (int) SR); b.clear(); for (int i = 0; i < (int) SR; ++i) { const float v = (float) (0.5 * std::exp (-i / (0.15 * SR)) * std::sin (2 * MathConstants<double>::pi * 100 * i / SR)); b.setSample (0, i, v); b.setSample (1, i, v); } return b; };
    {
        auto fx = createZoneFX ("strike"); fx->prepareToPlay (SR, 512); setP (*fx, "attack", 100); setP (*fx, "sustain", -100);
        auto dry = hit(), wet = hit(); run (*fx, wet);
        const float dHead = rms (dry, 0, 240), wHead = rms (wet, 0, 240), dTail = rms (dry, 9600, 24000), wTail = rms (wet, 9600, 24000);
        check (wHead / dHead > 1.5f && wTail / dTail < 0.7f, "Strike: more snap, shorter tail (head x" + String (wHead / dHead, 2) + ", tail x" + String (wTail / dTail, 2) + ")");
    }
    // ---- Gate: -60 dB hiss between two loud notes gets cut, notes pass
    {
        auto fx = createZoneFX ("gate"); fx->prepareToPlay (SR, 512); setP (*fx, "thresh", -40); setP (*fx, "range", -80); setP (*fx, "release", 50);
        AudioBuffer<float> b (2, (int) SR * 2); Random r (2);
        for (int i = 0; i < b.getNumSamples(); ++i) { const bool loud = i < 24000 || i > 72000; const float v = loud ? 0.3f * (float) std::sin (i * 0.05) : (r.nextFloat() - 0.5f) * 0.002f; b.setSample (0, i, v); b.setSample (1, i, v); }
        const float hissIn = rms (b, 40000, 60000); run (*fx, b);
        const float hissOut = rms (b, 40000, 60000), noteOut = rms (b, 80000, 90000);
        check (hissOut < hissIn * 0.05f && noteOut > 0.2f, "Gate: hiss removed (" + String (Decibels::gainToDecibels (hissOut / hissIn), 1) + " dB), notes pass");
    }
    // ---- De-esser: a loud 7 kHz "S" is cut, a 300 Hz voice is untouched
    {
        auto fx = createZoneFX ("deesser"); fx->prepareToPlay (SR, 512); setP (*fx, "freq", 7000); setP (*fx, "thresh", -30); setP (*fx, "range", 12);
        auto s = tone (7000, 1.0, 0.3f); run (*fx, s);
        auto v = tone (300, 1.0, 0.3f); auto fx2 = createZoneFX ("deesser"); fx2->prepareToPlay (SR, 512); setP (*fx2, "freq", 7000); setP (*fx2, "thresh", -30); run (*fx2, v);
        const double sCut = Decibels::gainToDecibels (rms (s, 24000, 48000) / (0.3 / std::sqrt (2.0)));
        const double vCut = Decibels::gainToDecibels (rms (v, 24000, 48000) / (0.3 / std::sqrt (2.0)));
        check (sCut < -6 && std::abs (vCut) < 0.5, "De-esser: S cut " + String (sCut, 1) + " dB, voice " + String (vCut, 2) + " dB");
    }
    // ---- Bit crush: 4 bits -> at most 16 distinct levels
    {
        auto fx = createZoneFX ("bitcrush"); fx->prepareToPlay (SR, 512); setP (*fx, "bits", 4); setP (*fx, "rate", 48000);
        auto b = tone (220, 0.5, 0.9f); run (*fx, b);
        std::set<int> lv; for (int i = 0; i < b.getNumSamples(); ++i) lv.insert ((int) std::round (b.getSample (0, i) * 1000));
        check (lv.size() <= 17, "Bit crush 4-bit: " + String ((int) lv.size()) + " levels");
        auto fx2 = createZoneFX ("bitcrush"); fx2->prepareToPlay (SR, 512); setP (*fx2, "bits", 24); setP (*fx2, "rate", 4000);
        auto c = tone (220, 0.5, 0.5f); run (*fx2, c);
        int same = 0; for (int i = 1; i < c.getNumSamples(); ++i) same += c.getSample (0, i) == c.getSample (0, i - 1);
        check (same > c.getNumSamples() * 0.8, "Bit crush 4 kHz: samples held (" + String (same) + ")");
    }
    // ---- Tape: quiet signal ~unchanged in level, loud signal gets harmonics
    {
        auto fx = createZoneFX ("tape"); fx->prepareToPlay (SR, 512); setP (*fx, "drive", 18); setP (*fx, "wow", 0); setP (*fx, "out", 0);
        auto q = tone (200, 1.0, 0.01f); run (*fx, q);
        check (std::abs (Decibels::gainToDecibels (goertzel (q, 200, 10000, 40000) / 0.01)) < 1.0, "Tape: quiet parts keep their level (" + String (Decibels::gainToDecibels (goertzel (q, 200, 10000, 40000) / 0.01), 2) + " dB)");
        auto fx2 = createZoneFX ("tape"); fx2->prepareToPlay (SR, 512); setP (*fx2, "drive", 18); setP (*fx2, "wow", 0);
        auto l = tone (200, 1.0, 0.8f); run (*fx2, l);
        const double h3 = goertzel (l, 600, 10000, 40000) / goertzel (l, 200, 10000, 40000), h2 = goertzel (l, 400, 10000, 40000) / goertzel (l, 200, 10000, 40000);
        check (h3 > 0.05 && h2 > 0.001, "Tape: loud parts saturate (3rd " + String (h3 * 100, 1) + "%, 2nd " + String (h2 * 100, 2) + "%)");
        auto fx3 = createZoneFX ("tape"); fx3->prepareToPlay (SR, 512); setP (*fx3, "drive", 0); setP (*fx3, "wow", 0); setP (*fx3, "mix", 0.5f); setP (*fx3, "out", 0);
        auto w = tone (1000, 1.0, 0.1f); run (*fx3, w);
        check (goertzel (w, 1000, 10000, 40000) > 0.08, "Tape: MIX at 50% doesn't comb-filter (" + String (goertzel (w, 1000, 10000, 40000), 3) + ")");
    }
    // ---- Vocoder: output follows the voice's loudness and the carrier's pitch
    {
        auto fx = createZoneFX ("vocoder"); fx->prepareToPlay (SR, 512); setP (*fx, "note", 57); setP (*fx, "mix", 1);   // A3 = 220 Hz buzz
        AudioBuffer<float> v (2, (int) SR); Random r (3);
        for (int i = 0; i < (int) SR; ++i) { const float on = i < 24000 ? 1.0f : 0.0f; const float x = on * ((r.nextFloat() - 0.5f) * 0.3f); v.setSample (0, i, x); v.setSample (1, i, x); }
        run (*fx, v);
        const float talk = rms (v, 4000, 20000), quiet = rms (v, 34000, 46000);
        const double at220 = goertzel (v, 220, 4000, 20000), at233 = goertzel (v, 233, 4000, 20000);
        check (talk > 0.005f && quiet < talk * 0.02f, "Vocoder follows the voice (talk " + String (talk, 3) + ", silence " + String (quiet, 4) + ")");
        check (at220 > at233 * 4, "Vocoder takes its pitch from the buzz (220 Hz " + String (at220, 4) + " vs " + String (at233, 4) + ")");
        // external carrier on an insert
        auto fx2 = createZoneFX ("vocoder"); fx2->prepareToPlay (SR, 512); setP (*fx2, "carrier", 3);
        check (fx2->sidechainTrack() == 3, "Vocoder: carrier from Insert 3 (engine routes it)");
        auto car = tone (330, 1.0, 0.5f);
        AudioBuffer<float> v2 (v); for (int i = 0; i < (int) SR; ++i) { const float x = i < 24000 ? (r.nextFloat() - 0.5f) * 0.3f : 0; v2.setSample (0, i, x); v2.setSample (1, i, x); }
        run (*fx2, v2, &car);
        check (goertzel (v2, 330, 4000, 20000) > goertzel (v2, 220, 4000, 20000) * 4, "...and plays the carrier's pitch");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
