// Vocal chains from FL Studio: settings of FL's own effects, installed plugins found by name, and the new vocal effects
#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#define protected public
#include "MainComponent.h"
#undef private
#undef protected
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static MemoryBlock ints (std::initializer_list<int> v) { MemoryOutputStream o; for (int x : v) o.writeInt (x); return o.getMemoryBlock(); }
template <typename FX> static bool load (const char* name, const MemoryBlock& d, FX& fx) { MemoryBlock s; if (! fl::nativeState (name, d, s)) return false; fx.setStateInformation (s.getData(), (int) s.getSize()); return true; }
static bool near (float a, double b, double e = 0.02) { return std::abs (a - b) < e; }

int main()
{
    auto home = File ("/tmp/zs_home_voc"); home.deleteRecursively(); home.getChildFile ("Library").createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1); setenv ("CFFIXED_USER_HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    const double sr = 44100;
    {   // values from a real vocal preset
        ZoneComp2 c; check (load ("fruity compressor", ints ({ 3, -238, 51, 39, 150, 200, 0, 1, 0 }), c) && near (*c.thresh, -23.8) && near (*c.ratio, 5.1) && near (*c.gain, 3.9) && near (*c.attack, 15) && near (*c.release, 200, 0.5) && c.knee->getIndex() == 0,
            "Fruity Compressor: -23.8 dB, 5.1:1, +3.9 dB, 15 ms, 200 ms, hard");
        ZoneComp2 k; check (load ("fruity compressor", ints ({ 3, -170, 80, 77, 199, 1864, 5, 0, 0 }), k) && near (*k.release, 1864, 2) && k.knee->getIndex() == 1, "long release and knee type kept (" + String (k.release->get(), 1) + ")");
        MemoryBlock o; check (! fl::nativeState ("fruity compressor", ints ({ 3, 5000, 51, 39, 150, 200, 0 }), o) && ! fl::nativeState ("fruity compressor", ints ({ 3, -1 }), o), "values outside FL's ranges are refused, not guessed");
        c.prepareToPlay (sr, 512); AudioBuffer<float> b (2, 512); MidiBuffer m; double out = 0; int64 t = 0;
        for (int q = 0; q < 200; ++q) { for (int i = 0; i < 512; ++i, ++t) { const float v = (t / 25) % 2 ? 0.5f : -0.5f; b.setSample (0, i, v); b.setSample (1, i, v); } c.processBlock (b, m); out = b.getMagnitude (0, 512); }
        const double want = -6.02 + (1 / 5.1 - 1) * (-6.02 + 23.8) + 3.9; check (std::abs (20 * std::log10 (out) - want) < 0.1, "compresses by the right amount (" + String (20 * std::log10 (out), 2) + " dB, expected " + String (want, 2) + ")");
        check (near (ZoneComp2::curve (-30, -24, 4, 0), 0) && ZoneComp2::curve (-24, -24, 4, 15) < -0.5f && near (ZoneComp2::curve (-10, -24, 4, 15), ZoneComp2::curve (-10, -24, 4, 0), 0.001), "soft knee starts early and meets the hard curve");
    }
    {
        ZoneDelay2 d; check (load ("fruity delay 2", ints ({ -52, 128, 128, 64, 384, 0, 2, 128 }), d) && near (*d.steps, 8) && near (*d.fb, 0.5) && near (*d.pan, -52 / 128.0) && near (*d.dry, 1) && d.mode->getIndex() == 2, "Fruity Delay 2: 8 steps, 50% feedback, panned, ping-pong");
        ZoneDelay2 e; load ("fruity delay 2", ints ({ 0, 128, 128, 64, 192, 0, 2, 128 }), e); *e.pan = -1.0f; e.prepareToPlay (sr, 512);      // no play head: 120 bpm, 4 steps = 0.5 s
        AudioBuffer<float> b (2, 512); MidiBuffer m; std::vector<float> L, R;
        for (int q = 0; q < 140; ++q) { b.clear(); if (q == 0) { b.setSample (0, 0, 1); b.setSample (1, 0, 1); } e.processBlock (b, m); for (int i = 0; i < 512; ++i) { L.push_back (b.getSample (0, i)); R.push_back (b.getSample (1, i)); } }
        check (near (L[0], 1) && near (R[0], 1) && near (L[22050], 0) && near (R[22050], 1) && near (L[44100], 0.5) && near (R[44100], 0), "echoes land on the beat; ping-pong starts on the other side, as measured in FL");
        ZoneDelay2 o; check (load ("fruity delay 2", ints ({ 0, 128, 128, 64, 192, 182, 2, 128 }), o) && near (*o.offs, 5.33, 0.02), "Delay 2 offset 182 is 5.33 ms, as measured in FL (" + String (o.offs->get(), 2) + ")");
        o.prepareToPlay (sr, 512); int at = -1; for (int q = 0; q < 60; ++q) { b.clear(); if (q == 0) { b.setSample (0, 0, 1); b.setSample (1, 0, 1); } o.processBlock (b, m); for (int i = 0; i < 512; ++i) if (at < 0 && q > 2 && b.getSample (0, i) > 0.5f) at = q * 512 + i; }
        check (std::abs (at - 22050 - 235) < 2, "the right side goes in late and comes out late on the left (" + String (at - 22050) + " samples, FL 235)");
    }
    {
        ZoneStereo s; check (load ("fruity stereo enhancer", ints ({ 0, 256, 96, -301, 1, 0 }), s) && near (*s.width, 0) && near (*s.offset, -28.56, 0.1) && near (*s.level, 1), "Fruity Stereo Enhancer: mono, left delayed (" + String (s.offset->get(), 2) + " ms)");
        s.prepareToPlay (sr, 512); AudioBuffer<float> b (2, 512); MidiBuffer m; int l = -1, r = -1;
        for (int q = 0; q < 40; ++q) { b.clear(); if (q == 0) { b.setSample (0, 0, 1); b.setSample (1, 0, 1); } s.processBlock (b, m); for (int i = 0; i < 512; ++i) { if (l < 0 && b.getSample (0, i) > 0.5f) l = q * 512 + i; if (r < 0 && b.getSample (1, i) > 0.5f) r = q * 512 + i; } }
        check (r == 0 && std::abs (l - (int) (0.02856 * sr)) < 8, "right plays now, left about 29 ms later (" + String (l / sr * 1000, 1) + " ms)");
        ZoneStereo n; n.prepareToPlay (sr, 512); b.clear(); b.setSample (0, 5, 0.5f); b.setSample (1, 9, -0.25f); n.processBlock (b, m); check (near (b.getSample (0, 5), 0.5, 1e-6) && near (b.getSample (1, 9), -0.25, 1e-6), "does nothing at its defaults");
    }
    check (std::abs (fl::flOffsetMs (248) - 13.696f) < 0.03f && fl::flOffsetMs (0) == 0 && std::abs (fl::flOffsetMs (-512) + 500) < 0.01f, "Stereo Enhancer 248 is 13.7 ms, as measured in FL");
    check (fl::zoneEffectFor ("Fruity Love Philter").isEmpty() && fl::zoneEffectFor ("Effector").isEmpty() && fl::zoneEffectFor ("Fruity Filter") == "filter", "Love Philter is never replaced by a low-pass");
    {
        ZoneFlange f; check (load ("fruity flangus", ints ({ 4, 512, 768, 8, 128, -32, 110, 96 }), f) && std::abs (f.dry->get() - 0.859f) < 0.01f && f.right->get() == 0 && std::abs (f.cross->get() + 0.0625f) < 0.001f, "FL flanger settings come across");
        f.prepareToPlay (44100, 512); AudioBuffer<float> b (2, 512); MidiBuffer m; double in[2] {}, out[2] {}; Random r (5);
        for (int k = 0; k < 60; ++k) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const float v = r.nextFloat() - 0.5f; b.setSample (c, i, v); in[c] += v * v; } f.processBlock (b, m); for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) out[c] += square (b.getSample (c, i)); }
        check (std::abs (10 * std::log10 (out[1] / in[1]) + 1.3) < 0.2, "...the right side only gets the dry level: " + String (10 * std::log10 (out[1] / in[1]), 2) + " dB");
        MemoryBlock o; check (! fl::nativeState ("fruity flangus", ints ({ 4, 764, 770, 8, 128, 29, -7, 96 }), o), "...and a flanger with the dry turned down isn't guessed");
    }
    {
        ZoneMax b, c; check (load ("soundgoodizer", ints ({ 3, 1, 814 }), b) && load ("soundgoodizer", ints ({ 3, 2, 814 }), c) && std::abs (b.mix->get() - 0.814f) < 0.01f && b.gain[1]->get() < 7 && c.gain[1]->get() > 10, "Soundgoodizer B and C each have their own sound");
        ZoneVerb v; check (load ("fruity reeverb 2", ints ({ 10001, 574, 190, 0, 50, 100, 11, 12, 100, 500, 0, 128, 64, 41, 684, 0 }), v) && std::abs (v.mix->get() - 0.234f) < 0.01f && std::abs (v.size->get() - 0.277f) < 0.01f, "a short FL reverb comes across as a short reverb");
        MemoryBlock o; check (! fl::nativeState ("fruity reeverb 2", ints ({ 10001, 33, 21, 27, 90, 100, 45, 31, 150, 298, 0, 128, 128, 90, 684, 0 }), o), "...and a long one isn't guessed");
    }
    for (auto id : { "comp2", "delay2", "stereo", "flange" }) { auto fx = createZoneFX (id); check (fx != nullptr && fx->id == id, String (id) + " is in the effect list"); }
    {
        AppState st; auto add = [&] (const char* n, const char* v) { PluginDescription d; d.name = n; d.manufacturerName = v; d.pluginFormatName = "VST3"; d.fileOrIdentifier = String (n) + ".vst3"; st.knownPlugins.addType (d); };
        add ("Pro-Q 3", "FabFilter"); add ("Other Pro-Q 3", "Other");
        PluginDescription w, f; w.name = "FabFilter Pro-Q 3"; w.manufacturerName = "FabFilter"; w.pluginFormatName = "VST";
        check (! st.findPlugin (w, f) && fl::findInstalled (st, w, f) && f.name == "Pro-Q 3", "\"FabFilter Pro-Q 3\" finds the installed Pro-Q 3");
        PluginDescription x; x.name = "FabFilter Nope"; x.manufacturerName = "FabFilter"; check (! fl::findInstalled (st, x, f), "a plugin you don't have stays missing");
    }
    for (auto& flp : File (SystemStats::getEnvironmentVariable ("ZS_TEST_FLP_DIR", "/nowhere")).findChildFiles (File::findFiles, false, "wassup*.flp"))
    {
        MemoryBlock mb; flp.loadFileAsData (mb); fl::Project p; String err; fl::read (mb, p, err); int c = 0, cok = 0, pq = 0, pqok = 0;
        for (auto& i : p.inserts) for (auto& s : i.slots)
        {
            const auto n = s.plugin.internalName.toLowerCase();
            if (n == "fruity compressor" || n == "fruity delay 2" || n == "fruity stereo enhancer" || n.contains ("parametric eq 2")) { ++c; MemoryBlock o; cok += fl::nativeState (n, s.plugin.data, o); }
            if (s.plugin.isWrapper()) { auto w = fl::parseWrapper (s.plugin.data); PluginDescription t; t.pluginFormatName = "VST3"; t.name = w.name.replace ("FabFilter ", ""); if (t.name == "Pro-Q 3" || t.name == "Pro-Q 4") { ++pq; MemoryBlock o; pqok += fl::convertState (w, t, o) && o.getSize() > 1000; } }
        }
        check (c > 40 && cok == c && pq == 7 && pqok == pq, "real song: " + String (cok) + " of " + String (c) + " FL effects and " + String (pqok) + " of " + String (pq) + " Pro-Q settings come across");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
