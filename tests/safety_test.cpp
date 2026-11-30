// Saving never loses audio, clips keep their own insert, the track EQ and faders survive, the master obeys its knobs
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
static double level (AppState& st, int blocks = 60)
{
    auto& e = st.engine; AudioBuffer<float> b (2, 512); float* o[2] { b.getWritePointer (0), b.getWritePointer (1) }; double m = 0;
    e.songMode = true; e.position = 0; e.playing = true;
    for (int k = 0; k < blocks; ++k) { for (auto* c : o) FloatVectorOperations::clear (c, 512); e.processBlock (nullptr, 0, o, 2, 512, false, nullptr); if (k > blocks / 2) m = jmax (m, (double) b.getMagnitude (0, 512)); }
    e.playing = false; return m;
}
int main()
{
    auto home = File ("/tmp/zs_home_safe"); home.deleteRecursively(); home.getChildFile ("Library").createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1); setenv ("CFFIXED_USER_HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    auto make = [] (AppState& st, float amp, double hz) {
        auto a = std::make_shared<AudioAsset>(); a->name = "take"; a->buffer.setSize (2, 44100 * 4);
        for (int i = 0; i < a->buffer.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) a->buffer.setSample (c, i, amp * (float) std::sin (MathConstants<double>::twoPi * hz * i / 44100.0));
        st.edit ([&] (Project& p) { p.assets = { a }; p.clips.clear(); Clip c; c.kind = Clip::AudioClip; c.asset = 0; c.length = 32; p.clips = { c }; p.tracks[0].insert = 1; for (auto& t : p.mixer) t->volume = 1.0f; }); };
    auto zsp = home.getChildFile ("a.zsp");
    {
        AppState st; make (st, 1.7f, 440); check (ProjectIO::save (st, zsp), "saves");
        AppState b; ProjectIO::load (b, zsp, nullptr); float worst = 0; auto& x = st.project.assets[0]->buffer; auto& y = b.project.assets[0]->buffer;
        for (int i = 0; i < x.getNumSamples(); ++i) worst = jmax (worst, std::abs (x.getSample (0, i) - y.getSample (0, i)));
        check (worst == 0, "a recording above 0 dB comes back exactly (worst error " + String (worst, 6) + ")");
        auto before = zsp.loadFileAsString(); ProjectIO::save (b, zsp); check (zsp.loadFileAsString().contains (b.project.assets[0]->file.getFileName()), "saving again keeps the same audio file");
    }
    {
        auto dir = home.getChildFile ("a Audio"); auto wav = dir.findChildFiles (File::findFiles, false, "*.wav")[0]; auto hidden = home.getChildFile ("hidden.wav"); wav.moveFileTo (hidden);
        AppState b; ProjectIO::load (b, zsp, nullptr); check (b.project.assets[0]->buffer.getNumSamples() == 0, "audio file missing"); ProjectIO::save (b, zsp);
        hidden.moveFileTo (wav); AppState c; ProjectIO::load (c, zsp, nullptr); check (c.project.assets[0]->buffer.getNumSamples() == 44100 * 4, "save while it's missing, put the file back: the recording is there again");
    }
    {
        AppState st; make (st, 0.5f, 440); auto locked = home.getChildFile ("ro"); locked.createDirectory(); auto f = locked.getChildFile ("p.zsp"); f.replaceWithText ("old project"); locked.setReadOnly (true);
        check (! ProjectIO::save (st, f) && f.loadFileAsString() == "old project", "a save that can't write says so and leaves the old project alone"); locked.setReadOnly (false);
    }
    {
        AppState st; make (st, 0.2f, 440); st.engine.prepareAll(); const double base = level (st);
        st.edit ([] (Project& p) { p.mixer[1]->volume = 1.6f; }); check (std::abs (level (st) / base - 1.6) < 0.01, "a fader above the old limit plays at its level");
        st.edit ([] (Project& p) { p.mixer[1]->volume = 1.0f; p.mixer[1]->eqGain[1] = 6.0f; p.mixer[1]->eqFreq[1] = 440.0f; }); check (std::abs (20 * std::log10 (level (st) / base) - 6) < 0.15, "track EQ boosts by what it says");
        st.edit ([] (Project& p) { p.mixer[1]->eqGain[1] = 0; p.mixer[0]->pan = -1.0f; }); check (level (st) < base * 1.5 && std::abs (level (st) / base - std::sqrt (2.0)) < 0.02, "the master pan works");
        st.edit ([] (Project& p) { p.mixer[0]->pan = 0; p.clips[0].insert = 5; p.mixer[5]->volume = 0.5f; }); check (std::abs (level (st) / base - 0.5) < 0.01 && st.engine.trackHasSources (5), "a clip plays through its own insert");
        st.edit ([] (Project& p) { p.mixer[3]->eqGain[2] = -3.5f; p.mixer[3]->eqFreq[2] = 5000; p.mixer[3]->volume = 1.8f; }); auto f = home.getChildFile ("m.zsp"); ProjectIO::save (st, f); AppState b; ProjectIO::load (b, f, nullptr);
        check (b.project.clips[0].insert == 5 && std::abs (b.project.mixer[3]->eqGain[2] + 3.5f) < 1e-4f && std::abs (b.project.mixer[3]->eqFreq[2] - 5000) < 0.1f && std::abs (b.project.mixer[3]->volume - 1.8f) < 1e-4f, "clip insert, track EQ and fader survive save and reopen");
    }
    {
        AppState st; make (st, 1.5f, 440); st.engine.prepareAll(); AudioFormatManager fm; fm.registerBasicFormats();
        for (int bits : { 32, 24 })
        {
            auto out = home.getChildFile ("x" + String (bits) + ".wav"); Engine::ExportOptions o; o.from = 0; o.to = 16; st.engine.exportAudio (out, File(), o, bits);
            std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (out)); AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); const float m = b.getMagnitude (0, b.getNumSamples());
            check (bits == 32 ? std::abs (m - 1.5f) < 0.01f : m <= 1.0f, String (bits) + "-bit export: " + (bits == 32 ? "peaks above 0 dB are kept (" : "protected from clipping (") + String (m, 3) + ")");
        }
    }
    for (double f : { 50.0, 150.0, 600.0, 2500.0, 9000.0 })
    {
        ZoneMax x; x.prepareToPlay (44100, 512); AudioBuffer<float> b (2, 512); MidiBuffer m; float o = 0; int64 t = 0;
        for (int k = 0; k < 120; ++k) { for (int i = 0; i < 512; ++i, ++t) { const float v = 0.2f * (float) std::sin (MathConstants<double>::twoPi * f * (double) t / 44100); b.setSample (0, i, v); b.setSample (1, i, v); } x.processBlock (b, m); if (k > 60) o = jmax (o, b.getMagnitude (0, 512)); }
        check (std::abs (o - 0.2f) < 0.004f, "Zone Max is flat at its defaults at " + String (f, 0) + " Hz");
    }
    { ZoneMax x; *x.gain[1] = 24; x.prepareToPlay (44100, 512); AudioBuffer<float> b (2, 512); MidiBuffer m; float o = 0; Random r (1); for (int k = 0; k < 100; ++k) { for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, r.nextFloat() - 0.5f); x.processBlock (b, m); o = jmax (o, b.getMagnitude (0, 512)); } check (o <= 1.0001f, "Zone Max never passes its ceiling (" + String (o, 4) + ")"); }
    for (auto& flp : File (SystemStats::getEnvironmentVariable ("ZS_TEST_FLP_DIR", "/nowhere")).findChildFiles (File::findFiles, false, "wassup*.flp"))
    {
        MemoryBlock mb; flp.loadFileAsData (mb); fl::Project p; String err; fl::read (mb, p, err); bool cla = false;
        for (auto& in : p.inserts) if (in.index == 22) for (auto& s : in.slots) { auto d = fl::describe (fl::parseWrapper (s.plugin.data), {}); cla = d.uniqueId == -743038935 && d.deprecatedUid == -1815059513; }
        check (cla, "FL's id for CLA-76 is the id the scanner gives it");
        AppState st; fl::Report rep; fl::importProject (st, flp, rep, err); int main = 0; for (auto& c : st.project.clips) main += c.kind == Clip::AudioClip && ! c.muted && (c.insert >= 0 ? c.insert : st.project.tracks[(size_t) c.track].insert) == 3;
        check (main == 56 && std::abs (st.project.mixer[3]->volume - 1.568f) < 0.01f && st.project.mixer[3]->sends[0].target == 22 && st.project.mixer[3]->sends[0].level == 1.0f && std::abs (st.project.mixer[3]->eqGain[0] + 4.02f) < 0.01f, "real song: all 56 main vocal clips, fader, parallel send and track EQ");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
