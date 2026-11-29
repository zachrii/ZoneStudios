// Renders real Zone Studios screenshots for the website and saves the practice projects used by the courses.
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
static const File out ("/home/claude/zonestudios/website/src/assets/img");
static const File practice ("/home/claude/zonestudios/website/src/practice");
static void png (Component& c, const String& name, Rectangle<int> area = {}, float scale = 1.0f)
{
    if (area.isEmpty()) area = c.getLocalBounds();
    auto img = c.createComponentSnapshot (area, true, scale);
    auto f = out.getChildFile (name + ".png"); f.deleteFile();
    FileOutputStream o (f); PNGImageFormat().writeImageToStream (img, o);
    std::printf ("  %s  %dx%d\n", name.toRawUTF8(), img.getWidth(), img.getHeight());
}
static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
int main()
{
    auto home = File ("/tmp/zs_shots"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    LookAndFeel::setDefaultLookAndFeel (nullptr);
    Packs::ensureBuilt();
    auto mc = std::make_unique<MainComponent>();
    mc->setSize (1600, 1000);
    auto& st = mc->st;
    mc->start.setVisible (false);
    mc->closePluginWindows(); ProjectIO::applyTemplate (st, "Trap");
    st.project.name = "Night Shift";
    // arrangement: intro / hook / verse, markers, a vocal take, automation
    st.edit ([] (Project& p)
    {
        p.bpm = 140;
        auto pat = p.patterns[0]; pat.name = "Hook"; p.patterns.push_back (pat);
        Pattern intro = p.patterns[0]; intro.name = "Intro";
        for (size_t c = 0; c < intro.notes.size(); ++c) if (c != 4) intro.notes[c].clear();
        p.patterns.push_back (intro);
        p.clips.clear();
        auto clip = [&] (int track, double start, double len, int pattern) { Clip c; c.kind = Clip::PatternClip; c.track = track; c.start = start; c.length = len; c.pattern = pattern; p.clips.push_back (c); };
        clip (0, 0, 64, 2); for (int b = 0; b < 6; ++b) clip (0, 64 + b * 64, 64, b % 2 ? 1 : 0);
        p.markers = { { 0, "Intro" }, { 64, "Hook" }, { 192, "Verse" }, { 320, "Hook" } };
        auto a = std::make_shared<AudioAsset>(); a->name = "Lead vocal"; a->sampleRate = 44100; a->buffer.setSize (2, 44100 * 14);
        Random r (4); for (int i = 0; i < a->buffer.getNumSamples(); ++i) { const float env = 0.5f + 0.5f * std::sin (i / 9000.0f) * std::sin (i / 2100.0f); const float v = (r.nextFloat() - 0.5f) * 0.6f * std::abs (env); a->buffer.setSample (0, i, v); a->buffer.setSample (1, i, v); }
        p.assets.push_back (a);
        Clip v; v.kind = Clip::AudioClip; v.track = 1; v.start = 64; v.length = 128; v.asset = 0; v.name = "Lead vocal"; p.clips.push_back (v);
        Clip au; au.kind = Clip::AutomationClip; au.track = 2; au.start = 0; au.length = 64; au.name = "Master volume"; au.target.kind = AutoTarget::MixerVolume; au.target.index = 0;
        au.points = { { 0, 0.1f, 0 }, { 48, 0.7f, 0.3f }, { 64, 0.8f, 0 } }; p.clips.push_back (au);
        p.tracks[2].name = "Automation";
    }, true);
    st.engine.songMode = true; st.engine.position = 100;
    mc->playlist.setZoom (3.6f);
    pump (200);
    // effects on the mixer
    st.selectedMixer = 3; mc->mixer.addToSelected (zoneFXDescription ("eq"));
    mc->mixer.addToSelected (zoneFXDescription ("softclip"));
    st.selectedMixer = 2; mc->mixer.addToSelected (zoneFXDescription ("deesser")); mc->mixer.addToSelected (zoneFXDescription ("comp")); mc->mixer.addToSelected (zoneFXDescription ("verb"));
    st.selectedMixer = 6; mc->mixer.addToSelected (zoneFXDescription ("tape"));
    pump (300);
    for (auto* tw : TopLevelWindow::getNumTopLevelWindows() > 0 ? std::vector<TopLevelWindow*> {} : std::vector<TopLevelWindow*> {}) ignoreUnused (tw);
    std::printf ("screenshots:\n");
    png (*mc, "app-playlist");
    mc->rackPanel.showAt (mc->defaultRect (0)); pump (100);
    png (*mc, "app-overview");
    png (mc->rack, "channel-rack");
    mc->rack.graphB.setToggleState (true, sendNotificationSync); mc->rack.graphModeBox.setSelectedId (7, sendNotificationSync); pump (50);
    png (mc->rack, "step-graph");
    mc->rack.graphB.setToggleState (false, sendNotificationSync);
    mc->rackPanel.setVisible (false);
    // piano roll on the lead with a bend lane
    int lead = -1; for (int i = 0; i < (int) st.project.channels.size(); ++i) if (st.project.channels[(size_t) i].type == InstType::Synth) lead = i;
    if (lead >= 0) st.selectChannel (lead);
    st.engine.currentPattern = 0;
    mc->pianoPanel.showAt (mc->defaultRect (1)); pump (100);
    mc->piano.scrollToNotes();
    mc->piano.laneBox.setSelectedId (1, sendNotificationSync); pump (50);
    png (mc->piano, "piano-roll");
    mc->pianoPanel.setVisible (false);
    mc->mixerPanel.showAt (mc->defaultRect (2)); st.selectedMixer = 2; st.sendChangeMessage(); pump (150);
    png (mc->mixer, "mixer");
    mc->mixerPanel.setVisible (false);
    // sampler editor with a starter-kit 808
    auto k808 = Packs::kit().getChildFile ("808s").findChildFiles (File::findFiles, false, "*.wav");
    if (! k808.isEmpty())
    {
        auto ch = AppState::makeSampler (k808[0]); ch.name = "808 Glide"; ch.rootNote = 36;
        ch.sampler.pitchEnv.on = true; ch.sampler.pitchEnv.amount = 12; ch.sampler.pitchEnv.decay = 0.12f;
        ch.sampler.volEnv.decay = 1.2f; ch.sampler.volEnv.sustain = 0.6f; ch.sampler.cutItself = true; ch.sampler.voiceMode = SamplerParams::Legato; ch.sampler.glide = 0.12f;
        st.addChannel (ch);
        SamplerEditor ed (st, (int) st.project.channels.size() - 1);
        ed.setBounds (0, 0, 900, 640);
        ed.tabPitch.setToggleState (true, sendNotificationSync); ed.tabPitch.onClick(); pump (50);
        png (ed, "sampler-808");
    }
    {
        DrumPads pads (st); pads.setBounds (0, 0, 560, 520);
        pads.flash[1] = 0.9f; pads.flash[4] = 0.5f;
        png (pads, "drum-pads");
    }
    {
        Browser b (st); b.setBounds (0, 0, 300, 760);
        for (int i = 0; i < 300 && ! b.indexReady; ++i) pump (20);
        b.rebuild();
        auto* root = b.tree.getRootItem();
        for (int i = 0; i < root->getNumSubItems(); ++i) if (root->getSubItem (i)->getUniqueName() == "Drum kits")
        {
            root->getSubItem (i)->setOpen (true);
            for (int j = 0; j < root->getSubItem (i)->getNumSubItems(); ++j) if (auto* k = dynamic_cast<Browser::KitItem*> (root->getSubItem (i)->getSubItem (j))) { k->setOpen (true); if (k->getNumSubItems() > 5) k->getSubItem (5)->setOpen (true); }
        }
        pump (50);
        png (b, "browser-kits");
    }
    mc->openPalette(); mc->palette.input.setText ("add", true); pump (60);
    png (*mc, "command-search", mc->palette.getBounds().expanded (30));
    mc->palette.close();
    {
        ShortcutEditor se (mc->keymap, [&] { return mc->allCommands(); }); se.setBounds (0, 0, 720, 560);
        png (se, "shortcuts");
    }
    {
        auto fx = createZoneFX ("vocoder"); fx->prepareToPlay (48000, 512);
        std::unique_ptr<AudioProcessorEditor> ed (fx->createEditor()); if (ed) { ed->setSize (jmax (ed->getWidth(), 520), jmax (ed->getHeight(), 260)); png (*ed, "fx-vocoder"); }
    }

    // ---------------- practice projects
    std::printf ("practice projects:\n");
    practice.getChildFile ("Samples").createDirectory();
    if (! k808.isEmpty()) k808[0].copyFileTo (practice.getChildFile ("Samples").getChildFile (k808[0].getFileName()));
    auto save = [&] (const String& name)
    {
        auto f = practice.getChildFile (name + ".zsp"); f.deleteFile();
        st.project.name = name;
        std::printf ("  %s  %s\n", name.toRawUTF8(), ProjectIO::save (st, f) ? "ok" : "FAILED");
    };
    // 1: a finished trap beat to explore
    mc->closePluginWindows(); ProjectIO::applyTemplate (st, "Trap"); save ("01 Getting Started - Trap Beat");
    // 2: drums only, empty bars to fill in
    mc->closePluginWindows(); ProjectIO::applyTemplate (st, "Drill");
    st.edit ([] (Project& p) { for (size_t c = 3; c < p.patterns[0].notes.size(); ++c) p.patterns[0].notes[c].clear(); p.patterns[0].lengthSteps = 32; });
    save ("02 Drum Patterns - Practice");
    // 3: an 808 on the sampler, with glide notes
    mc->closePluginWindows(); ProjectIO::applyTemplate (st, "Empty");
    if (! k808.isEmpty())
    {
        auto ch = AppState::makeSampler (practice.getChildFile ("Samples").getChildFile (k808[0].getFileName()));
        ch.name = "808"; ch.rootNote = 36; ch.sampler.pitchEnv.on = true; ch.sampler.pitchEnv.amount = 12; ch.sampler.pitchEnv.decay = 0.1f;
        ch.sampler.voiceMode = SamplerParams::Legato; ch.sampler.glide = 0.1f; ch.sampler.cutItself = true;
        st.addChannel (AppState::makeDrum (DrumKind::Kick)); st.addChannel (ch);
        st.edit ([] (Project& p)
        {
            p.bpm = 140; p.key = 1; p.scale = 1;
            auto& pt = p.patterns[0]; pt.lengthSteps = 32;
            for (int s : { 0, 10, 16, 26 }) pt.forChannel (0).push_back (mkNote (60, s, 1, 0.9f));
            Note a = mkNote (37, 0, 8, 0.9f), b = mkNote (44, 8, 2, 0.85f), c = mkNote (37, 10, 6, 0.9f), d = mkNote (32, 16, 16, 0.9f);
            b.slide = true; d.slide = true;
            for (auto n : { a, b, c, d }) pt.forChannel (1).push_back (n);
        });
    }
    save ("03 808s and Envelopes - Practice");
    // 4: chords in C minor on a pad + a melody to finish
    mc->closePluginWindows(); ProjectIO::applyTemplate (st, "Empty");
    {
        int pad = 0, keys = 0;
        for (int i = 0; i < (int) synthPresets().size(); ++i) { if (String (synthPresets()[(size_t) i].name) == "Warm Pad") pad = i; if (String (synthPresets()[(size_t) i].name) == "FM E-Piano") keys = i; }
        st.addChannel (AppState::makeSynth (pad)); st.addChannel (AppState::makeSynth (keys));
        st.edit ([] (Project& p)
        {
            p.bpm = 90; p.key = 0; p.scale = 1;
            auto& pt = p.patterns[0]; pt.lengthSteps = 64;
            const int chords[4][3] = { { 60, 63, 67 }, { 56, 60, 63 }, { 63, 67, 70 }, { 58, 62, 65 } };     // Cm  Ab  Eb  Bb
            for (int c = 0; c < 4; ++c) for (int n : chords[c]) pt.forChannel (0).push_back (mkNote (n, c * 16, 16, 0.7f));
            for (int s : { 0, 3, 6, 8 }) pt.forChannel (1).push_back (mkNote (72, s, 2, 0.8f));
        });
    }
    save ("04 Melodies and Chords - Practice");
    // 5: arrangement: three patterns ready to place
    mc->closePluginWindows(); ProjectIO::applyTemplate (st, "Underground");
    st.edit ([] (Project& p)
    {
        Pattern drop = p.patterns[0]; drop.name = "Drop";
        Pattern intro = p.patterns[0]; intro.name = "Intro"; for (size_t c = 0; c + 1 < intro.notes.size(); ++c) intro.notes[c].clear();
        p.patterns[0].name = "Verse"; p.patterns.push_back (drop); p.patterns.push_back (intro);
        p.clips.clear(); p.markers = { { 0, "Intro" }, { 64, "Verse" }, { 192, "Drop" } };
        Clip c; c.kind = Clip::PatternClip; c.track = 0; c.start = 0; c.length = 64; c.pattern = 2; p.clips.push_back (c);
    });
    save ("05 Arranging - Practice");
    // 6: mixing: a full beat with effects already on the mixer
    mc->closePluginWindows(); ProjectIO::applyTemplate (st, "Trap");
    st.selectedMixer = 3; mc->mixer.addToSelected (zoneFXDescription ("eq")); mc->mixer.addToSelected (zoneFXDescription ("softclip"));
    st.selectedMixer = 6; mc->mixer.addToSelected (zoneFXDescription ("comp"));
    st.selectedMixer = 0; mc->mixer.addToSelected (zoneFXDescription ("limiter"));
    pump (200);
    save ("06 Mixing - Practice");
    // verify they all load back
    std::printf ("reload check:\n");
    for (auto& f : practice.findChildFiles (File::findFiles, false, "*.zsp"))
    {
        AppState s2; const bool ok = ProjectIO::load (s2, f, nullptr);
        int missing = 0; for (auto& c : s2.project.channels) if (c.type == InstType::Sampler && ! File (c.samplePath).existsAsFile()) ++missing;
        std::printf ("  %-45s %s, %d channels, %d missing samples\n", f.getFileName().toRawUTF8(), ok ? "loads" : "FAILS", (int) s2.project.channels.size(), missing);
    }
    return 0;
}
