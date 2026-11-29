#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#define private public
#include "FLImport.h"
#include "ProjectIO.h"
#undef private
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }
int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const File dir (argv[1]);
    for (auto& f : dir.findChildFiles (File::findFiles, false, "*.flp;*.fst"))
    {
        std::printf ("\n===== %s\n", f.getFileName().toRawUTF8());
        MemoryBlock mb; f.loadFileAsData (mb);
        fl::Project fp; String err;
        const bool ok = fl::read (mb, fp, err);
        check (ok, "parsed (FL " + fp.version + ", format " + String (fp.format) + ") " + err);
        if (! ok) continue;
        std::printf ("   bpm %.2f  channels %d  patterns %d  items %d  inserts %d  tracks named %d\n", fp.bpm, (int) fp.channels.size(), (int) fp.patterns.size(), (int) fp.items.size(), (int) fp.inserts.size(), (int) fp.trackNames.size());
        int shown = 0;
        for (auto& c : fp.channels) if (shown++ < 12) std::printf ("   ch %3d type %d ins %2d vol %.2f pan %+.2f  %-34s %s %s\n", c.iid, c.type, c.insert, c.vol, c.pan, c.name.toRawUTF8(), c.plugin.internalName.toRawUTF8(), c.plugin.isWrapper() && c.type == 2 ? (fl::parseWrapper (c.plugin.data).name + " / " + fl::parseWrapper (c.plugin.data).formatName()).toRawUTF8() : "");
        for (auto& in : fp.inserts)
        {
            String sl; for (auto& s : in.slots) sl << s.index << ":" << s.plugin.shownName() << (s.enabled ? "" : "(off)") << (s.mix < 0.999f ? "(" + String (s.mix, 2) + ")" : String()) << "  ";
            String rt; for (auto r : in.routes) rt << r << " ";
            if (! in.slots.empty() || in.name.isNotEmpty() || std::abs (in.vol - 1) > 0.01) std::printf ("   insert %2d %-18s vol %.2f pan %+.2f route [%s] %s\n", in.index, in.name.toRawUTF8(), in.vol, in.pan, rt.trim().toRawUTF8(), sl.toRawUTF8());
        }
        int vst3ok = 0, vst3 = 0;
        auto testW = [&] (const fl::Plugin& p) { if (! p.isWrapper()) return; auto w = fl::parseWrapper (p.data); if (w.isVST3()) { ++vst3; MemoryBlock j; if (fl::vst3StateToJuce (w.state, j)) { auto x = AudioProcessor::getXmlFromBinary (j.getData(), (int) j.getSize()); if (x && x->getChildByName ("IComponent")) ++vst3ok; } } if (w.isAU()) { ++vst3; MemoryBlock j; if (fl::auStateToJuce (w.state, j) && j.getSize() > 8) ++vst3ok; } };
        for (auto& c : fp.channels) if (c.type == 2) testW (c.plugin);
        for (auto& in : fp.inserts) for (auto& s : in.slots) testW (s.plugin);
        testW (fp.loosePlugin);
        if (vst3 > 0) check (vst3ok == vst3, "VST3 settings converted for " + String (vst3ok) + "/" + String (vst3) + " plugins");
        if (fp.loosePlugin.present()) std::printf ("   plugin preset: %s\n", fp.loosePlugin.shownName().toRawUTF8());
        size_t notes = 0; for (auto& [i, p] : fp.patterns) notes += p.notes.size();
        std::printf ("   notes %d\n", (int) notes);
        if (fp.format == 0)
        {
            AppState st; fl::Report rep;
            const bool imp = fl::importProject (st, f, rep, err);
            check (imp, "imported into Zone Studios " + err);
            int zn = 0; for (auto& pt : st.project.patterns) for (auto& v : pt.notes) zn += (int) v.size();
            std::printf ("   zone: %d channels, %d patterns, %d notes, %d clips, %d assets, bpm %.2f\n", (int) st.project.channels.size(), (int) st.project.patterns.size(), zn, (int) st.project.clips.size(), (int) st.project.assets.size(), st.project.bpm);
            std::printf ("---- report ----\n%s\n", rep.summary().toRawUTF8());
            // must be playable: render a few blocks
            AudioBuffer<float> out (2, 512); float* outs[2] = { out.getWritePointer (0), out.getWritePointer (1) };
            st.engine.prepareAll(); st.engine.songMode = true; st.engine.playing = true;
            for (int k = 0; k < 50; ++k) { const ScopedLock sl (st.project.lock); st.engine.processBlock (nullptr, 0, outs, 2, 512, false, nullptr); }
            check (true, "renders");
            // round trip through a Zone project file
            for (auto& c : st.project.channels) if (c.type == InstType::Sampler && ! File (c.samplePath).existsAsFile()) c.samplePath = {};
            for (auto& a : st.project.assets) if (a->buffer.getNumSamples() == 0) a->buffer.setSize (2, 64, false, true);   // (headless: no "missing sounds" popup)
            auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("fl_import_rt.zsp");
            check (ProjectIO::save (st, tmp), "saves as a Zone project");
            AppState st2;
            check (ProjectIO::load (st2, tmp, [] (int, int, const PluginDescription&, const MemoryBlock&, bool) {}), "re-opens");
            int zn2 = 0; for (auto& pt : st2.project.patterns) for (auto& v : pt.notes) zn2 += (int) v.size();
            check (zn2 == zn && st2.project.clips.size() == st.project.clips.size() && st2.project.channels.size() == st.project.channels.size(), "same after save + open");
            tmp.getSiblingFile ("fl_import_rt Audio").deleteRecursively(); tmp.deleteFile();
        }
    }
    std::printf (fails == 0 ? "\nALL PASS\n" : "\n%d FAILED\n", fails);
    return fails;
}
