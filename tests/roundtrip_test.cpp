// Save -> close -> reopen -> save again must give the same file. Anything that doesn't survive the trip shows up here.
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
static void pump (int ms) { auto end = Time::getMillisecondCounter() + (uint32) ms; while (Time::getMillisecondCounter() < end) MessageManager::getInstance()->runDispatchLoopUntil (10); }
// the first difference between two saved projects (ignoring the window layout, which depends on the screen)
static String diff (const XmlElement& a, const XmlElement& b, const String& path = {})
{
    const String here = path + "/" + a.getTagName();
    if (a.getTagName() != b.getTagName()) return here + ": tag " + b.getTagName();
    for (int i = 0; i < a.getNumAttributes(); ++i)
    {
        const auto n = a.getAttributeName (i);
        if (path.isEmpty() && n == "name") continue;          // the project's name is its file name (different on purpose here)
        if (! b.hasAttribute (n)) return here + " @" + n + " missing after reopening";
        if (a.getAttributeValue (i) != b.getStringAttribute (n)) return here + " @" + n + ": " + a.getAttributeValue (i).substring (0, 60) + " -> " + b.getStringAttribute (n).substring (0, 60);
    }
    for (int i = 0; i < b.getNumAttributes(); ++i) if (! a.hasAttribute (b.getAttributeName (i))) return here + " @" + b.getAttributeName (i) + " appeared";
    if (a.getNumChildElements() != b.getNumChildElements()) return here + ": " + String (a.getNumChildElements()) + " children -> " + String (b.getNumChildElements());
    for (int i = 0; i < a.getNumChildElements(); ++i)
    {
        auto* ca = a.getChildElement (i); auto* cb = b.getChildElement (i);
        if (ca->hasTagName ("Workspace")) continue;
        if (ca->isTextElement() || cb->isTextElement()) { if (ca->getText() != cb->getText()) return here + ": text differs"; continue; }
        const auto d = diff (*ca, *cb, here + "[" + String (i) + "]");
        if (d.isNotEmpty()) return d;
    }
    return {};
}
static String roundTrip (std::function<void (MainComponent&)> build, const String& tag, int& nodes)
{
    auto f1 = File ("/tmp/zs_rt_" + tag + "_1.zsp"), f2 = File ("/tmp/zs_rt_" + tag + "_2.zsp");
    f1.deleteFile(); f2.deleteFile();
    {
        auto mc = std::make_unique<MainComponent>(); mc->setSize (1400, 900); pump (100); mc->start.setVisible (false);
        build (*mc); pump (300);
        if (! ProjectIO::save (mc->st, f1)) return "first save failed";
    }
    {
        auto mc = std::make_unique<MainComponent>(); mc->setSize (1400, 900); pump (100);
        mc->st.dirty = false;
        mc->openFile (f1); pump (600);
        if (mc->st.dirty) return "reopening marked the project as changed";
        if (! ProjectIO::save (mc->st, f2)) return "second save failed";
    }
    auto a = parseXML (f1), b = parseXML (f2);
    if (a == nullptr || b == nullptr) return "unreadable file";
    std::function<int (const XmlElement&)> count = [&] (const XmlElement& e) { int n = 1 + e.getNumAttributes(); for (auto* c : e.getChildIterator()) n += count (*c); return n; };
    nodes = count (*a);
    return diff (*a, *b);
}
int main()
{
    auto home = File ("/tmp/zs_home_rt"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    // a short sample to use
    auto wav = File ("/tmp/zs_rt_808.wav");
    { AudioBuffer<float> b (1, 24000); for (int i = 0; i < 24000; ++i) b.setSample (0, i, 0.5f * std::sin (i * 0.01f)); wav.deleteFile(); WavAudioFormat w; std::unique_ptr<AudioFormatWriter> x (w.createWriterFor (new FileOutputStream (wav), 48000, 1, 24, {}, 0)); x->writeFromAudioSampleBuffer (b, 0, 24000); }

    // ---------------------------------------------------------------- everything a producer touches
    int nodes = 0;
    auto d = roundTrip ([&] (MainComponent& mc)
    {
        auto& st = mc.st;
        ProjectIO::applyTemplate (st, "Trap");
        // sampler with an FL-style 808 envelope, layers, glide, cut groups
        auto s = AppState::makeSampler (wav); s.name = "808 Lord"; s.sampler.volEnv.hold = 9.5f; s.sampler.chokeGroup = 3; s.sampler.reverse = true;
        st.addChannel (s);
        // synth with FM / wavetable settings
        Channel syn; syn.type = InstType::Synth; syn.name = "Bell"; syn.synth.cutoff = 0.42f; syn.synth.glide = 0.11f; syn.colour = Colour (0xff3cc7ff);
        st.addChannel (syn);
        st.edit ([&] (Project& p)
        {
            p.bpm = 151.5; p.key = 4; p.scale = 2; p.swing = 0.37f;
            p.info.title = "night drive"; p.info.author = "zachrii"; p.info.genre = "rage"; p.info.notes = "mix the 808 louder";
            p.markers.push_back ({ 64.0, "Hook" }); p.markers.push_back ({ 192.0, "Verse 2" });
            p.keyLabels[36] = "KICK";
            auto& pt = p.patterns[0]; pt.name = "Bounce"; pt.lengthSteps = 32; pt.colour = Colour (0xffb83cff);
            auto& v = pt.forChannel ((int) p.channels.size() - 2);
            auto n = mkNote (36, 0, 6, 0.9f); n.fine = 0.25f; n.modX = 0.7f; n.modY = 0.2f; n.slide = true; v.push_back (n);
            v.push_back (mkNote (31, 8, 4, 0.6f));
            CCLane lane; lane.channel = (int) p.channels.size() - 2; lane.kind = CCLane::Expression; lane.points.push_back ({ 0.0, 0.2f }); lane.points.push_back ({ 16.0, 0.9f }); pt.lanes.push_back (lane);
            Pattern p2; p2.name = "Fill"; p2.lengthSteps = 16; p2.forChannel (0).push_back (mkNote (60, 2, 1, 1.0f)); p.patterns.push_back (p2);
            Clip c; c.kind = Clip::PatternClip; c.pattern = 1; c.track = 3; c.start = 96; c.length = 16; c.muted = true; c.colour = Colour (0xffff7a2e); c.name = "fill A"; p.clips.push_back (c);
            Clip a; a.kind = Clip::AutomationClip; a.track = 7; a.start = 0; a.length = 128; a.target.kind = AutoTarget::MixerVolume; a.target.index = 2;
            a.points.push_back ({ 0.0, 0.1f, 0.0f }); a.points.push_back ({ 64.0, 0.95f, 0.4f }); a.points.push_back ({ 128.0, 0.5f, -0.3f }); p.clips.push_back (a);
            p.tracks[3].name = "Drums"; p.tracks[3].colour = Colour (0xff7bd88f); p.tracks[3].height = 1.6f; p.tracks[3].mute = true; p.tracks[5].insert = 9;
            auto& m = *p.mixer[2]; m.name = "808 bus"; m.volume = 0.66f; m.pan = -0.3f; m.width = 1.4f; m.invert = true; m.route = 5; m.colour = Colour (0xffd8a24a);
            m.sends[0] = { 7, 0.35f, true }; m.slotMix[1] = 0.5f;
            p.midiLinks.push_back ({ 21, a.target, "Fader" });
        }, true);
        // effects: built-in Zone effects with changed settings + bypass
        for (auto id : { "eq", "comp", "verb" })
        {
            auto fx = createZoneFX (id);
            if (fx->getNumParameters() > 0) fx->getParameters()[0]->setValueNotifyingHost (0.73f);
            st.putPlugin (2, String (id) == "eq" ? 0 : String (id) == "comp" ? 1 : 4, std::unique_ptr<AudioPluginInstance> (fx.release()));
        }
        { const ScopedLock sl (st.project.lock); st.project.mixer[2]->bypass[4] = true; }
        // an instrument plugin that isn't installed here, with its full settings
        PluginDescription sd; sd.name = "Serum 2"; sd.pluginFormatName = "VST3"; sd.manufacturerName = "Xfer Records"; sd.fileOrIdentifier = "/x/Serum2.vst3";
        MemoryBlock serumState; for (int i = 0; i < 30000; ++i) serumState.append (&i, 1);
        st.addChannel (AppState::makePluginChannel (sd, serumState));
        // an effect that isn't installed: kept
        st.project.mixer[6]->missingSlot[3] = AppState::effectXml ([] { PluginDescription x; x.name = "Pro-Q 4"; x.pluginFormatName = "VST3"; x.fileOrIdentifier = "/x/ProQ4.vst3"; return x; }(), MemoryBlock ("qqqq", 4), 3, true);
    }, "full", nodes);
    check (d.isEmpty(), "save -> quit -> reopen -> save gives an identical project (" + String (nodes) + " values compared)" + (d.isEmpty() ? String() : ": " + d));
    // five more save / reopen cycles: still identical (nothing creeps)
    {
        auto prev = File ("/tmp/zs_rt_full_2.zsp");
        String drift;
        for (int i = 0; i < 5 && drift.isEmpty(); ++i)
        {
            auto next = File ("/tmp/zs_rt_cycle_" + String (i) + ".zsp"); next.deleteFile();
            auto mc = std::make_unique<MainComponent>(); mc->setSize (1400, 900); pump (100);
            mc->openFile (prev); pump (400);
            ProjectIO::save (mc->st, next);
            auto a2 = parseXML (prev), b2 = parseXML (next);
            drift = diff (*a2, *b2);
            prev = next;
        }
        check (drift.isEmpty(), "five more save / reopen cycles: nothing drifts" + (drift.isEmpty() ? String() : ": " + drift));
    }

    // ---------------------------------------------------------------- your real FL Studio projects
    for (auto& flp : File ("/mnt/user-data/uploads/Downloads--ZoneTune").findChildFiles (File::findFiles, false, "*.flp"))
    {
        int n2 = 0;
        auto d2 = roundTrip ([&] (MainComponent& mc)
        {
            fl::Report rep; String err;
            fl::importProject (mc.st, flp, rep, err);
        }, "flp", n2);
        check (d2.isEmpty(), flp.getFileName() + ": imported, saved, reopened, saved again - identical (" + String (n2) + " values)" + (d2.isEmpty() ? String() : ": " + d2));
    }

    // ---------------------------------------------------------------- crash recovery
    {
        auto mc = std::make_unique<MainComponent>(); mc->setSize (1400, 900); pump (100); mc->start.setVisible (false);
        auto proj = File ("/tmp/zs_rt_rec.zsp"); proj.deleteFile();
        ProjectIO::applyTemplate (mc->st, "Trap"); mc->st.project.file = proj; ProjectIO::save (mc->st, proj);
        mc->st.edit ([] (Project& p) { p.bpm = 99; p.info.notes = "unsaved idea"; }, true);
        check (ProjectIO::save (mc->st, MainComponent::autosaveFile(), true), "autosave writes a copy");
        check (proj.loadFileAsString().contains ("unsaved idea") == false, "without touching your saved file");
        mc.reset();
        auto mc2 = std::make_unique<MainComponent>(); mc2->setSize (1400, 900); pump (100);
        mc2->openFile (MainComponent::autosaveFile()); pump (300);
        check (mc2->st.project.bpm == 99 && mc2->st.project.info.notes == "unsaved idea", "recovering the autosave brings back the unsaved changes");
        check (mc2->st.project.file == proj, "and Save goes back to the original file, not the autosave");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
