#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#include "AppState.h"
#include "Pads.h"
#include "ProjectIO.h"
#include "ChannelRack.h"
#undef private
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static File wav (const String& n, double hz, double secs, float amp)
{
    auto f = File ("/tmp/zs_pads").getChildFile (n + ".wav"); f.getParentDirectory().createDirectory();
    AudioBuffer<float> b (1, (int) (48000 * secs));
    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, amp * (float) std::sin (2 * MathConstants<double>::pi * hz * i / 48000.0));
    f.deleteFile(); WavAudioFormat w; std::unique_ptr<AudioFormatWriter> x (w.createWriterFor (new FileOutputStream (f), 48000, 1, 24, {}, 0)); x->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}
// run the real engine block callback
static AudioBuffer<float> runEngine (AppState& st, int blocks, int n = 512)
{
    AudioBuffer<float> all (2, blocks * n); all.clear();
    AudioBuffer<float> out (2, n);
    for (int b = 0; b < blocks; ++b)
    {
        out.clear();
        float* const outs[] = { out.getWritePointer (0), out.getWritePointer (1) };
        st.engine.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, n, {});
        all.copyFrom (0, b * n, out, 0, 0, n); all.copyFrom (1, b * n, out, 1, 0, n);
    }
    return all;
}
static void silence (AppState& st) { const ScopedLock sl (st.project.lock); for (auto& i : st.engine.instruments) i->allOff(); st.engine.pendingOffs.clear(); }
static double freqOf (const AudioBuffer<float>& b, int a, int e)
{
    int z = 0, first = -1, last = -1;
    for (int i = a + 1; i < e; ++i) if (b.getSample (0, i - 1) < 0 && b.getSample (0, i) >= 0) { if (first < 0) first = i; last = i; ++z; }
    return z > 1 ? (z - 1) * 48000.0 / (last - first) : 0;
}
int main()
{
    auto home = File ("/tmp/zs_home2"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    auto* st = new AppState();
    StringArray toasts; st->notify = [&] (const String& s) { toasts.add (s); };
    st->engine.sampleRate = 48000; st->engine.blockSize = 512;
    st->project.channels.clear();
    st->addChannel (AppState::makeDrum (DrumKind::Kick));
    st->addChannel (AppState::makeSampler (wav ("sub", 110, 1.0, 0.3f)));     // root note of samplers = 60, plays at recorded pitch
    st->engine.rebuildInstruments(); st->engine.prepareAll();
    {
        DrumPads pads (*st);
        pads.setBounds (0, 0, 560, 520);
        check (pads.padChannels().size() == 2 && pads.channelForPad (0) == 0 && pads.channelForPad (1) == 1 && pads.channelForPad (2) == -1, "pads map to drum + sampler channels");
        // hit pad 2 (the sub): engine plays it
        pads.hit (1, 1.0f, true);
        auto a = runEngine (*st, 20);
        const float lvl = a.getRMSLevel (0, 2000, 6000);
        check (lvl > 0.05f, "pad hit plays through the engine (rms " + String (lvl, 3) + ")");
        check (std::abs (freqOf (a, 2000, 9000) - 110) < 2, "at the sample's pitch (" + String (freqOf (a, 2000, 9000), 1) + " Hz)");
        pads.hit (1, 0, false); runEngine (*st, 40);
        // layer: add a 330 Hz sound with +0 dB on pad 2 -> output contains both
        pads.loadOnPad (1, wav ("top", 330, 1.0, 0.3f), true);
        check (st->project.channels[1].layers.size() == 1, "shift-drop adds a layer");
        st->engine.prepareAll();
        auto* si = dynamic_cast<SamplerInstrument*> (st->engine.instruments[1].get());
        check (si != nullptr && si->numLayers() == 1, "engine builds the layer stack");
        pads.hit (1, 1.0f, true);
        auto b = runEngine (*st, 20);
        // measure energy at 330 Hz vs 110 Hz with a simple Goertzel
        auto goertzel = [&] (const AudioBuffer<float>& buf, double f, int s0, int s1) { double w = 2 * std::cos (2 * MathConstants<double>::pi * f / 48000), q1 = 0, q2 = 0;
            for (int i = s0; i < s1; ++i) { double q0 = w * q1 - q2 + buf.getSample (0, i); q2 = q1; q1 = q0; } return std::sqrt (q1 * q1 + q2 * q2 - w * q1 * q2) / (s1 - s0); };
        const double g110 = goertzel (b, 110, 2000, 9200), g330 = goertzel (b, 330, 2000, 9200);
        check (g110 > 0.03 && g330 > 0.03, "layered pad plays both sounds (110 Hz " + String (g110, 3) + ", 330 Hz " + String (g330, 3) + ")");
        pads.hit (1, 0, false); runEngine (*st, 40);
        // layer pitch +12 -> 660 Hz instead of 330
        st->edit ([] (Project& p) { p.channels[1].layers[0].pitch = 12; p.channels[1].layers[0].gainDb = -6; }, true);
        st->engine.prepareAll();
        pads.hit (1, 1.0f, true);
        auto c = runEngine (*st, 20);
        check (goertzel (c, 660, 2000, 9200) > 0.01 && goertzel (c, 330, 2000, 9200) < 0.005, "layer tuning +12 st moves it an octave");
        pads.hit (1, 0, false); runEngine (*st, 40);
        // save / load keeps layers
        File pf ("/tmp/zs_pads/p.zsp"); ProjectIO::save (*st, pf);
        AppState st2; ProjectIO::load (st2, pf, nullptr);
        check (st2.project.channels[1].layers.size() == 1 && st2.project.channels[1].layers[0].pitch == 12 && st2.project.channels[1].layers[0].gainDb == -6, "layers survive save / load");
        // channel preset keeps layers (copied next to the preset)
        auto pre = Presets::saveChannel (st->project.channels[1], "Layered Sub");
        Channel pc; Presets::loadChannel (pre, pc);
        check (pc.layers.size() == 1 && File (pc.layers[0].path).existsAsFile() && File (pc.layers[0].path).getParentDirectory() == pre.getParentDirectory(), "channel preset keeps layers (copied with the preset)");
        // drop on an empty pad -> new channel
        pads.loadOnPad (2, wav ("clap", 900, 0.2, 0.3f), false);
        check (st->project.channels.size() == 3 && st->project.channels[2].type == InstType::Sampler && pads.channelForPad (2) == 2, "drop on empty pad makes a new pad");
        // replace sound
        pads.loadOnPad (0, wav ("kick2", 60, 0.4, 0.3f), false);
        check (st->project.channels[0].type == InstType::Sampler && st->project.channels[0].name == "kick2", "drop on a drum pad replaces its sound");
        // recording: REC + PLAY, hit pads 1 and 3 -> notes on both channels
        st->engine.prepareAll();
        st->engine.recording = true; st->engine.playing = true;
        pads.hit (0, 0.9f, true); runEngine (*st, 6); pads.hit (0, 0, false);
        runEngine (*st, 10);
        pads.hit (2, 0.7f, true); runEngine (*st, 6); pads.hit (2, 0, false); runEngine (*st, 4);
        std::vector<Engine::MidiRec> recd; st->engine.drainMidiRecording (recd);
        st->engine.recording = false; st->engine.playing = false;
        int ons = 0; std::set<int> chans; for (auto& r : recd) if (r.on) { ++ons; chans.insert (r.channel); }
        check (ons == 2 && chans.count (0) && chans.count (2), "pad hits are recorded with their channel (" + String (ons) + " hits)");
        // keys: map
        check (DrumPads::keyForPad (0) == 'z' && DrumPads::keyForPad (15) == '4' && DrumPads::padForKey ('Q') == 8, "key layout: Z = pad 1, 4 = pad 16, Q = pad 9");
        // snapshot
        auto img = pads.createComponentSnapshot (pads.getLocalBounds());
        File f ("/tmp/pads.png"); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (img, o);
    }
    // step graph modes: fine / modX / shift on a sampler step, played by the engine
    {
        st->engine.prepareAll();
        st->edit ([] (Project& p) { p.patterns[0].notes.clear(); p.channels[1].layers.clear(); }, true);
        st->engine.prepareAll();
        Note n = mkNote (60, 0, 4, 1.0f); n.fine = 100;     // +100 cents = 1 semitone up
        st->edit ([&] (Project& p) { p.patterns[0].lengthSteps = 16; p.patterns[0].forChannel (1).push_back (n); });
        silence (*st); st->engine.rewind(); st->engine.playing = true;
        auto a = runEngine (*st, 16);
        st->engine.playing = false;
        const double f = freqOf (a, 1500, 7500);
        check (std::abs (f - 110 * std::pow (2.0, 1.0 / 12.0)) < 2, "per-step fine pitch +100 ct (" + String (f, 1) + " Hz)");
        runEngine (*st, 30);
        // modX low -> much quieter top end: use the 330 layer-free sub... use a 4 kHz sample
        st->edit ([] (Project& p) { p.channels[1].samplePath = File ("/tmp/zs_pads/hi.wav").getFullPathName(); }, false);
        wav ("hi", 4000, 1.0, 0.3f);
        st->engine.rebuildInstruments(); st->engine.prepareAll();
        st->edit ([] (Project& p) { auto& v = p.patterns[0].forChannel (1); v[0].fine = 0; v[0].modX = 0.5f; });
        silence (*st); st->engine.rewind(); st->engine.playing = true; auto open = runEngine (*st, 16); st->engine.playing = false; runEngine (*st, 30);
        st->edit ([] (Project& p) { p.patterns[0].forChannel (1)[0].modX = 0.1f; });
        silence (*st); st->engine.rewind(); st->engine.playing = true; auto shut = runEngine (*st, 16); st->engine.playing = false; runEngine (*st, 30);
        const float ro = open.getRMSLevel (0, 1500, 7500), rs = shut.getRMSLevel (0, 1500, 7500);
        check (ro > 0.1f && rs < ro * 0.35f, "per-step Mod X closes the filter (open " + String (ro, 3) + ", closed " + String (rs, 3) + ")");
        // shift: start at 0.5 step -> sound starts later
        st->edit ([] (Project& p) { auto& v = p.patterns[0].forChannel (1); v[0].modX = 0.5f; v[0].start = 0.5; });
        silence (*st); st->engine.rewind(); st->engine.playing = true; auto sh = runEngine (*st, 16); st->engine.playing = false;
        int firstLoud = -1; for (int i = 0; i < sh.getNumSamples(); ++i) if (std::abs (sh.getSample (0, i)) > 0.05f) { firstLoud = i; break; }
        const double halfStep = 0.5 * 60.0 / st->project.bpm / 4.0 * 48000;
        check (std::abs (firstLoud - halfStep) < 300, "Shift 50% delays the step by half a step (" + String (firstLoud) + " vs " + String ((int) halfStep) + " samples)");
        // the rack still sees the shifted step as step 0
        ChannelRack rack (*st);
        check (rack.stepOn (1, 0) && ! rack.stepOn (1, 1), "shifted step still belongs to its step");
    }
    delete st;
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
