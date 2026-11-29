#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#include "AppState.h"
#include "SamplerEditor.h"
#include "FLImport.h"
#undef private
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static AudioBuffer<float> runEngine (AppState& st, int blocks, int n = 512)
{
    AudioBuffer<float> all (2, blocks * n); all.clear(); AudioBuffer<float> out (2, n);
    for (int b = 0; b < blocks; ++b) { out.clear(); float* const o[] = { out.getWritePointer (0), out.getWritePointer (1) }; st.engine.audioDeviceIOCallbackWithContext (nullptr, 0, o, 2, n, {}); all.copyFrom (0, b * n, out, 0, 0, n); all.copyFrom (1, b * n, out, 1, 0, n); }
    return all;
}
int main()
{
    auto home = File ("/tmp/zs_home8"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    // a long 808: 3 s of 55 Hz
    auto f = File ("/tmp/zs_808_long.wav");
    { AudioBuffer<float> b (1, 48000 * 3); for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.4f * (float) std::sin (2 * MathConstants<double>::pi * 55 * i / 48000.0));
      f.deleteFile(); WavAudioFormat w; std::unique_ptr<AudioFormatWriter> x (w.createWriterFor (new FileOutputStream (f), 48000, 1, 24, {}, 0)); x->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
    // ---- defaults
    {
        SamplerParams p;
        check (! p.volEnv.on && p.oneShot, "a new sampler sound plays to its end (volume envelope off), like FL");
        auto ch = AppState::makeSampler (f);
        check (ch.sampler.volEnv.on && ! ch.sampler.oneShot && ch.sampler.cutItself, "a new 808 channel stops at note end and cuts itself");
    }
    // ---- the user's FL setting: envelope on, hold all the way up, decay / sustain / release down
    auto* st = new AppState();
    st->engine.sampleRate = 48000; st->engine.blockSize = 512;
    st->project.channels.clear();
    auto ch = AppState::makeSampler (f); ch.name = "808"; ch.sampler.cutItself = false;      // envelope alone must stop the overlap
    ch.sampler.setFollowNoteLength (true);
    auto& e = ch.sampler.volEnv; e.attack = 0.001f; e.hold = 10; e.decay = 0; e.sustain = 0; e.release = 0.003f;
    st->addChannel (ch);
    st->edit ([] (Project& p) { p.bpm = 120; auto& pt = p.patterns[0]; pt.lengthSteps = 16; pt.forChannel (0).push_back (mkNote (60, 0, 2, 1.0f)); pt.forChannel (0).push_back (mkNote (60, 8, 2, 1.0f)); }, true);
    st->engine.prepareAll(); st->engine.rewind(); st->engine.playing = true;
    auto a = runEngine (*st, 90);            // 120 bpm: 1 step = 6000 samples
    st->engine.playing = false;
    const float during = a.getRMSLevel (0, 1000, 8000), gap = a.getRMSLevel (0, 13000, 30000), second = a.getRMSLevel (0, 49000, 8000), after = a.getRMSLevel (0, 62000, 20000);
    check (during > 0.1f, "the 808 plays while the note is held (" + String (during, 3) + ")");
    check (gap < 0.002f, "and stops at the end of the note - no overlap into the gap (" + String (gap, 5) + ")");
    check (second > 0.1f && after < 0.002f, "second 808 plays and stops too (" + String (second, 3) + ", " + String (after, 5) + ")");
    // ---- same notes with the envelope off: rings on (one-shot), as in FL with no envelope
    st->edit ([] (Project& p) { p.channels[0].sampler.setFollowNoteLength (false); }, false);
    st->engine.updateSynthParams (0);
    { const ScopedLock sl (st->project.lock); for (auto& i : st->engine.instruments) i->allOff(); }
    st->engine.rewind(); st->engine.playing = true;
    auto b = runEngine (*st, 90); st->engine.playing = false;
    check (b.getRMSLevel (0, 13000, 30000) > 0.1f, "with the envelope off the sound plays to its end (one-shot)");
    // ---- cut itself: overlapping long notes, the new one cuts the old
    { const ScopedLock sl (st->project.lock); for (auto& i : st->engine.instruments) i->allOff(); }
    st->edit ([] (Project& p) { auto& c = p.channels[0]; c.sampler.setFollowNoteLength (false); c.sampler.cutItself = true; }, false);
    st->engine.updateSynthParams (0);
    st->engine.rewind(); st->engine.playing = true;
    runEngine (*st, 20);
    auto* si = dynamic_cast<SamplerInstrument*> (st->engine.instruments[0].get());
    runEngine (*st, 4);
    check (si != nullptr && si->activeVoices() == 1, "cut itself: only one 808 sounding after the second note (" + String (si ? si->activeVoices() : -1) + " voices)");
    st->engine.playing = false;
    // ---- old projects keep their sound
    {
        XmlElement c ("Channel"); c.setAttribute ("sone", true);
        auto* sm = c.createNewChildElement ("Sampler"); sm->setAttribute ("v", 2); sm->createNewChildElement ("VolEnv")->setAttribute ("on", true);
        SamplerParams p; p.readLegacy (c);
        check (! p.volEnv.on && p.oneShot, "2.3 project with ONE-SHOT on: still plays to the end");
        c.setAttribute ("sone", false); SamplerParams q; q.readLegacy (c);
        check (q.volEnv.on && ! q.oneShot, "2.3 project with ONE-SHOT off: still stops at note end");
        XmlElement old ("Channel"); old.setAttribute ("sone", true); SamplerParams r; r.readLegacy (old);
        check (! r.volEnv.on && r.oneShot, "2.1 project (no Sampler element) keeps one-shot");
        SamplerParams s; s.setFollowNoteLength (true); s.volEnv.hold = 7; XmlElement w ("Channel"); s.writeLegacy (w); SamplerParams t; t.readLegacy (w);
        check (t.volEnv.on && ! t.oneShot && t.volEnv.hold == 7, "new projects save and load the envelope switch");
    }
    // ---- the editor: ONE-SHOT and the volume ON switch are the same setting; editing the envelope switches it on
    {
        st->edit ([] (Project& p) { p.channels[0].sampler.setFollowNoteLength (false); }, false);
        SamplerEditor ed (*st, 0); ed.setBounds (0, 0, 900, 640);
        StringArray toasts; st->notify = [&] (const String& m) { toasts.add (m); };
        ed.onB.setToggleState (true, dontSendNotification); ed.onB.onClick();
        check (st->project.channels[0].sampler.volEnv.on && ! st->project.channels[0].sampler.oneShot && ! ed.shotB.getToggleState(), "volume ON turns ONE-SHOT off");
        ed.shotB.setToggleState (true, dontSendNotification); ed.shotB.onClick();
        check (! st->project.channels[0].sampler.volEnv.on && ! ed.onB.getToggleState(), "ONE-SHOT on turns the volume envelope off");
        ed.tabKnobs[2]->k->setValue (9.0, sendNotificationSync);       // HOLD
        check (st->project.channels[0].sampler.volEnv.on && st->project.channels[0].sampler.volEnv.hold > 8.9f && toasts.joinIntoString ("|").contains ("switched on"), "turning HOLD switches the envelope on and says so");
    }
    delete st;
    // ---- the user's real FLP
    for (auto& flp : File ("/mnt/user-data/uploads/Downloads--ZoneTune").findChildFiles (File::findFiles, false, "whitemask*.flp"))
    {
        MemoryBlock mb; flp.loadFileAsData (mb); fl::Project p; String err; fl::read (mb, p, err);
        int n808 = 0, ok = 0, drumsOneShot = 0, drums = 0;
        for (auto& c : p.channels) if (c.type == 0)
        {
            SamplerParams sp; fl::applySamplerSettings (c, sp);
            if (c.name.startsWith ("808")) { ++n808; ok += sp.volEnv.on && sp.volEnv.sustain == 0 && sp.volEnv.hold > 9 && sp.volEnv.attack < 0.05f; }
            else { ++drums; drumsOneShot += ! sp.volEnv.on; }
        }
        check (n808 == 2 && ok == 2, "whitemask.flp: both 808s import with FL's envelope (on, hold up, sustain 0) -> stop at note end");
        check (drums > 5 && drumsOneShot == drums, "whitemask.flp: drums without an envelope stay one-shot");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
