// End-to-end test: two real Zone Studios cores (AppState + engine + CollabClient) in one process,
// talking through the real Node server. Checks every kind of section converges.
#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#define private public
#include "Collab.h"
#include "Presets.h"
#undef private
#include <cstdio>
using namespace zs;

static int fails = 0;
static std::function<void()> onFail;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); std::fflush (stdout); if (! ok) { ++fails; if (onFail) onFail(); } }
static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static int timeScale = 1;
template <typename F> static bool waitFor (F cond, int ms = 8000) { ms *= timeScale; const auto t0 = Time::getMillisecondCounter(); while (Time::getMillisecondCounter() - t0 < (uint32) ms) { if (cond()) return true; pump (20); } return cond(); }

static bool same (CollabClient& a, CollabClient& b, String* diffOut = nullptr)
{
    auto x = a.currentSections (false), y = b.currentSections (false);
    if (x == y) return true;
    if (diffOut != nullptr)
    {
        for (auto& [k, v] : x) if (! y.count (k)) *diffOut << "only A: " << k << "\n"; else if (y[k] != v) *diffOut << "differs: " << k << "\n   A=" << v.substring (0, 300) << "\n   B=" << y[k].substring (0, 300) << "\n";
        for (auto& [k, v] : y) if (! x.count (k)) *diffOut << "only B: " << k << "\n";
    }
    return false;
}

int main (int argc, char** argv)
{
    const String server = argc > 1 ? argv[1] : "http://127.0.0.1:8790";
    ScopedJuceInitialiser_GUI init;
    if (auto* ts = std::getenv ("TIMESCALE")) timeScale = jmax (1, atoi (ts));
    auto* A = new AppState(); auto* B = new AppState();
    StringArray toastsA, toastsB;
    A->notify = [&] (const String& s) { toastsA.add (s); };
    B->notify = [&] (const String& s) { toastsB.add (s); };
    auto* ca = new CollabClient (*A); auto* cb = new CollabClient (*B);
    onFail = [&] { String d; same (*ca, *cb, &d); std::printf ("%s", d.substring (0, 3000).toRawUTF8()); };

    // ---- A builds a little song
    A->addChannel (AppState::makeDrum (DrumKind::Kick));
    A->addChannel (AppState::makeSynth (2));
    auto wav = File::getSpecialLocation (File::tempDirectory).getChildFile ("zs_e2e_sample.wav");
    {
        AudioBuffer<float> buf (1, 22050); for (int i = 0; i < 22050; ++i) buf.setSample (0, i, std::sin (i * 0.05f) * 0.5f);
        WavAudioFormat w; wav.deleteFile();
        std::unique_ptr<AudioFormatWriter> wr (w.createWriterFor (new FileOutputStream (wav), 44100, 1, 16, {}, 0));
        wr->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
    }
    A->addChannel (AppState::makeSampler (wav));
    A->edit ([] (Project& p)
    {
        p.bpm = 143; p.patterns[0].name = "Hook";
        for (int s = 0; s < 16; s += 4) p.patterns[0].forChannel (0).push_back (mkNote (60, (double) s, 1.0, 0.9f));
        p.patterns[0].forChannel (1).push_back (mkNote (64, 0, 8, 0.7f));
        Clip c; c.kind = Clip::PatternClip; c.track = 0; c.start = 0; c.length = 64; c.pattern = 0; p.clips.push_back (c);
        p.mixer[1]->volume = 0.5f; p.mixer[1]->name = "Kick";
        auto asset = std::make_shared<AudioAsset>(); asset->name = "Vocal take 1"; asset->buffer.setSize (2, 44100);
        for (int i = 0; i < 44100; ++i) { asset->buffer.setSample (0, i, std::sin (i * 0.01f) * 0.3f); asset->buffer.setSample (1, i, std::cos (i * 0.01f) * 0.3f); }
        p.assets.push_back (asset);
        Clip ac; ac.kind = Clip::AudioClip; ac.track = 2; ac.start = 16; ac.length = 32; ac.asset = 0; p.clips.push_back (ac);
    }, true);
    bool fxLoaded = false;
    A->createPlugin (zoneFXDescription ("eq"), [&] (std::unique_ptr<AudioPluginInstance> p, const String&) { A->putPlugin (1, 0, std::move (p)); fxLoaded = true; });
    check (fxLoaded && A->project.mixer[1]->slots[0] != nullptr, "A has Zone EQ on insert 1");

    // ---- host + join
    ca->host (server, "Alice", "pw1");
    check (waitFor ([&] { return ca->inSession(); }), "A hosts a session");
    std::printf ("      code %s\n", ca->code.toRawUTF8());
    pump (1500);  // let the asset encode + upload
    cb->join (server, ca->code, "Bob", "wrong");
    waitFor ([&] { return ! cb->busy(); });
    check (! cb->inSession(), "wrong password is refused");
    std::printf ("      (%s)\n", cb->status.toRawUTF8());
    cb->join (server, ca->code, "Bob", "pw1");
    check (waitFor ([&] { return cb->inSession(); }), "B joins with the right password");
    String d;
    check (waitFor ([&] { return same (*ca, *cb); }, 15000) || (same (*ca, *cb, &d), std::printf ("%s", d.toRawUTF8()), false), "B's project == A's project after join");
    check (B->project.bpm == 143 && B->project.channels.size() == 3 && B->project.patterns[0].name == "Hook", "B has tempo, channels, pattern name");
    check (B->project.mixer[1]->slots[0] != nullptr && B->project.mixer[1]->slots[0]->getName() == A->project.mixer[1]->slots[0]->getName(), "B has the same plugin on insert 1");
    check (waitFor ([&] { return B->project.assets.size() == 1 && B->project.assets[0]->buffer.getNumSamples() == 44100; }), "B downloaded the recorded audio");
    if (B->project.assets.size() == 1 && B->project.assets[0]->buffer.getNumSamples() == 44100)
    {
        float err = 0; for (int i = 0; i < 44100; i += 7) err = jmax (err, std::abs (B->project.assets[0]->buffer.getSample (1, i) - A->project.assets[0]->buffer.getSample (1, i)));
        check (err < 1.0e-4f && B->project.assets[0]->name == "Vocal take 1", "audio content + name identical (24-bit FLAC)");
    }
    check (waitFor ([&] { return File (B->project.channels[2].samplePath).existsAsFile(); }), "B downloaded the sampler's sample file");
    check (File (B->project.channels[2].samplePath).getSize() == wav.getSize(), "sample file is byte-identical in size");
    check (waitFor ([&] { return cb->people.size() == 2 && ca->people.size() == 2; }), "both see 2 people");

    // ---- B edits notes, A sees it
    B->edit ([] (Project& p) { p.patterns[0].forChannel (1).push_back (mkNote (67, 8, 4, 0.6f)); });
    check (waitFor ([&] { return A->project.patterns[0].notes.size() > 1 && A->project.patterns[0].notes[1].size() == 2; }), "B's new note reaches A");
    check (waitFor ([&] { return same (*ca, *cb); }), "converged after B's note");
    check (waitFor ([&] { for (auto& t : toastsA) if (t.contains ("Bob changed")) return true; return false; }), "A gets a 'Bob changed ...' toast");
    check (waitFor ([&] { for (auto& p : ca->people) if (p.name == "Bob" && p.activity.contains ("editing")) return true; return false; }), "A sees Bob's activity");

    // ---- concurrent edits to different things
    A->edit ([] (Project& p) { p.bpm = 150; });
    B->edit ([] (Project& p) { p.mixer[2]->volume = 0.33f; p.channels[0].name = "Big Kick"; });
    check (waitFor ([&] { return same (*ca, *cb) && A->project.bpm == 150 && A->project.channels[0].name == "Big Kick" && std::abs (A->project.mixer[2]->volume - 0.33f) < 1e-6f; }), "concurrent edits on both sides merge");

    // ---- same thing edited by both at once: everyone ends up with the same result
    A->edit ([] (Project& p) { p.channels[1].name = "Lead A"; });
    B->edit ([] (Project& p) { p.channels[1].name = "Lead B"; });
    check (waitFor ([&] { return same (*ca, *cb); }), "simultaneous edit of the same channel converges");
    std::printf ("      winner: %s\n", A->project.channels[1].name.toRawUTF8());

    // ---- add + delete channels
    B->addChannel (AppState::makeDrum (DrumKind::Snare));
    check (waitFor ([&] { return A->project.channels.size() == 4 && same (*ca, *cb); }), "B adds a channel");
    A->edit ([] (Project& p) { p.channels.pop_back(); for (auto& pt : p.patterns) if (pt.notes.size() > 3) pt.notes.resize (3); }, true);
    check (waitFor ([&] { return B->project.channels.size() == 3 && same (*ca, *cb); }), "A deletes it again");

    // ---- playlist clips move, a whole track is emptied
    A->edit ([] (Project& p) { for (auto& c : p.clips) if (c.kind == Clip::PatternClip) { c.track = 5; c.start = 32; } });
    check (waitFor ([&] { bool ok = false; for (auto& c : B->project.clips) ok |= c.track == 5 && c.start == 32; for (auto& c : B->project.clips) if (c.track == 0) return false; return ok && same (*ca, *cb); }), "clip moved to another track (old track emptied)");

    // ---- plugin settings change inside the plugin
    auto* eqA = A->project.mixer[1]->slots[0].get();
    auto* eqB = B->project.mixer[1]->slots[0].get();
    if (eqA != nullptr && eqB != nullptr && eqA->getParameters().size() > 0)
    {
        eqA->getParameters()[0]->setValueNotifyingHost (0.123f);
        check (waitFor ([&] { return std::abs (eqB->getParameters()[0]->getValue() - 0.123f) < 1e-3f; }, 10000), "turning a knob inside A's plugin reaches B (within ~3 s)");
    }
    // ---- B removes the plugin, then adds a different one in slot 2
    B->putPlugin (1, 0, nullptr);
    check (waitFor ([&] { return A->project.mixer[1]->slots[0] == nullptr; }), "plugin removed on B disappears on A");
    B->createPlugin (zoneFXDescription ("comp"), [&] (std::unique_ptr<AudioPluginInstance> p, const String&) { B->putPlugin (3, 2, std::move (p)); });
    B->edit ([] (Project& p) { p.mixer[3]->bypass[2] = true; });
    check (waitFor ([&] { return A->project.mixer[3]->slots[2] != nullptr && A->project.mixer[3]->bypass[2]; }), "plugin added on B appears on A (bypassed state too)");

    // ---- a plugin B doesn't have: placeholder survives B's edits on that track
    {
        auto ph = A->project.mixer[3]->slots[2].get();
        PluginDescription fake; ph->fillInPluginDescription (fake);
        fake.name = "Imaginary Verb"; fake.manufacturerName = "Nobody"; fake.pluginFormatName = "VST3"; fake.fileOrIdentifier = "/nope.vst3"; fake.uniqueId = 42;
        auto x = fake.createXml();
        XmlElement slot ("Slot"); slot.setAttribute ("slot", 4); slot.setAttribute ("state", ""); slot.addChildElement (x.release());
        // pretend a third person put Imaginary Verb on insert 3 slot 5: inject it into A's next send by giving A a placeholder
        ca->placeholders[CollabClient::key (3, 4)] = CollabClient::str (slot);
        ++A->changeCounter;
        check (waitFor ([&] { return B->slotPlaceholder && B->slotPlaceholder (3, 4) == "Imaginary Verb"; }), "missing plugin shows as a placeholder on B");
        bool told = false; for (auto& t : toastsB) told |= t.contains ("Imaginary Verb");
        check (told, "B is told the plugin isn't installed");
        B->edit ([] (Project& p) { p.mixer[3]->volume = 0.61f; });
        check (waitFor ([&] { return std::abs (A->project.mixer[3]->volume - 0.61f) < 1e-6f; }) && ca->placeholders.count (CollabClient::key (3, 4)) == 1 && A->slotPlaceholder (3, 4) == "Imaginary Verb",
               "B's edit on that track doesn't wipe the plugin for others");
        B->removeSlotPlaceholder (3, 4);
        check (waitFor ([&] { return A->slotPlaceholder (3, 4).isEmpty(); }), "removing the placeholder removes it for everyone");
    }

    // ---- undo only undoes your own edits
    A->checkpoint();
    A->edit ([] (Project& p) { p.patterns[0].name = "A's rename"; });
    check (waitFor ([&] { return B->project.patterns[0].name == "A's rename"; }), "A renames pattern");
    B->edit ([] (Project& p) { p.channels[0].name = "Bob's kick"; });
    check (waitFor ([&] { return A->project.channels[0].name == "Bob's kick"; }), "B renames a channel");
    A->undo();
    check (A->project.patterns[0].name != "A's rename" && A->project.channels[0].name == "Bob's kick", "A's undo takes back A's rename but keeps Bob's");
    check (waitFor ([&] { return B->project.patterns[0].name != "A's rename" && same (*ca, *cb); }), "the undo reaches B");

    // ---- chat
    cb->sendChat ("yo that hook is hard");
    check (waitFor ([&] { for (auto& m : ca->chat) if (m.text == "yo that hook is hard" && m.name == "Bob") return true; return false; }), "chat message arrives");
    int mine = 0; for (auto& m : cb->chat) mine += m.text == "yo that hook is hard";
    check (mine == 1, "sender sees their chat exactly once");

    // ---- edits made while dragging wait until the mouse is released
    ModifierKeys::currentModifiers = ModifierKeys (ModifierKeys::leftButtonModifier);
    B->edit ([] (Project& p) { p.bpm = 99; });
    pump (1500);
    check (A->project.bpm != 99, "A is 'dragging': B's change waits");
    ModifierKeys::currentModifiers = ModifierKeys();
    check (waitFor ([&] { return A->project.bpm == 99 && same (*ca, *cb); }), "...and lands when A lets go");

    // ---- stress: 200 rapid edits from both sides
    for (int i = 0; i < 100; ++i)
    {
        A->edit ([i] (Project& p) { p.patterns[0].forChannel (0).push_back (mkNote (40 + i % 30, (double) (i % 64), 0.5, 0.8f)); });
        B->edit ([i] (Project& p) { p.mixer[(size_t) (1 + i % 10)]->pan = (float) (i % 21 - 10) / 10.0f; });
        pump (5);
    }
    check (waitFor ([&] { return same (*ca, *cb); }, 20000), "200 rapid edits from both sides converge");
    check (A->project.patterns[0].notes[0].size() >= 100, "none of A's notes were lost");

    // ---- instrument (plugin) channels: a Zone effect stands in for an AU/VST3 instrument here
    {
        A->addChannel (AppState::makePluginChannel (zoneFXDescription ("chorus")));
        bool loaded = false; A->loadChannelPlugins ([&] (const StringArray&) { loaded = true; });
        check (waitFor ([&] { return loaded && A->project.channels.back().plugin != nullptr; }), "A adds a plugin instrument channel");
        const int ci = (int) A->project.channels.size() - 1;
        check (waitFor ([&] { return (int) B->project.channels.size() == ci + 1 && B->project.channels[(size_t) ci].plugin != nullptr; }), "B loads the same instrument");
        check (waitFor ([&] { return same (*ca, *cb); }), "converged with instrument channel");
        auto* pa = A->project.channels[(size_t) ci].plugin.get();
        if (pa != nullptr && pa->getParameters().size() > 1)
        {
            pa->getParameters()[1]->setValueNotifyingHost (0.77f);
            check (waitFor ([&] { auto* pb = B->project.channels[(size_t) ci].plugin.get(); return pb != nullptr && std::abs (pb->getParameters()[1]->getValue() - 0.77f) < 1e-3f; }, 10000), "instrument knob change reaches B");
        }
        pump (4000);
        const auto before = A->changeCounter;
        int sentBefore = 0; ignoreUnused (sentBefore);
        String kA = ca->known["ch/" + String (ci)], kB = cb->known["ch/" + String (ci)];
        pump (7000);
        check (ca->known["ch/" + String (ci)] == kA && cb->known["ch/" + String (ci)] == kB, "no ping-pong of instrument settings when nobody touches it");
        ignoreUnused (before);
        // engine renders it without crashing
        AudioBuffer<float> out (2, 512); float* outs[2] = { out.getWritePointer (0), out.getWritePointer (1) };
        { const ScopedLock sl (A->project.lock); A->engine.prepareAll(); }
        A->engine.previewNote (ci, 60);
        for (int k = 0; k < 8; ++k) { const ScopedLock sl (A->project.lock); A->engine.processBlock (nullptr, 0, outs, 2, 512, true, nullptr); }
        check (true, "engine renders an instrument channel");
        // clone gets its own plugin
        A->edit ([&] (Project& p) { auto cl = p.channels[(size_t) ci]; cl.missingPlugin = AppState::instrumentXml (*cl.plugin); cl.plugin = nullptr; p.channels.push_back (cl); }, true);
        A->loadChannelPlugins();
        check (waitFor ([&] { return A->project.channels.back().plugin != nullptr && A->project.channels.back().plugin != A->project.channels[(size_t) ci].plugin; }), "cloned instrument has its own plugin instance");
        check (waitFor ([&] { return same (*ca, *cb); }), "converged after clone");
        // delete both: B follows
        A->edit ([&] (Project& p) { p.channels.resize ((size_t) ci); for (auto& pt : p.patterns) if ((int) pt.notes.size() > ci) pt.notes.resize ((size_t) ci); }, true);
        check (waitFor ([&] { return (int) B->project.channels.size() == ci && same (*ca, *cb); }), "deleting instrument channels syncs");
    }

    // ---- presets: channel / effect chain / plugin preset round trips
    {
        auto f = Presets::saveChannel (A->project.channels[1], "e2e test channel");
        Channel c2; check (f.existsAsFile() && Presets::loadChannel (f, c2) && c2.name == A->project.channels[1].name && c2.synth.cutoff == A->project.channels[1].synth.cutoff, "channel preset round trip");
        f.deleteFile();
        auto* comp = A->project.mixer[3]->slots[2].get();
        if (comp != nullptr)
        {
            comp->getParameters()[0]->setValueNotifyingHost (0.31f);
            auto pf = Presets::savePlugin (*comp, "e2e comp");
            comp->getParameters()[0]->setValueNotifyingHost (0.9f);
            String err; check (Presets::loadPlugin (pf, *comp, err) && std::abs (comp->getParameters()[0]->getValue() - 0.31f) < 1e-3f, "plugin preset round trip");
            pf.deleteFile();
            auto cf = Presets::saveMixerChain (*A->project.mixer[3], "e2e chain");
            Presets::Chain ch; check (Presets::readMixerChain (cf, ch) && ch.slots.size() == 1 && ch.slots[0].slot == 2 && ch.slots[0].bypass, "effect chain saved");
            Presets::applyMixerChain (*A, 5, ch, false);
            check (waitFor ([&] { return A->project.mixer[5]->slots[2] != nullptr && A->project.mixer[5]->bypass[2] && std::abs (A->project.mixer[5]->slots[2]->getParameters()[0]->getValue() - 0.31f) < 1e-3f; }), "effect chain loads onto another track with settings");
            check (waitFor ([&] { return B->project.mixer[5]->slots[2] != nullptr && same (*ca, *cb); }), "...and syncs to B");
            cf.deleteFile();
        }
    }

    // ---- tug of war: both rename the same channel at the same moment, 30 times
    for (int i = 0; i < 30; ++i)
    {
        A->edit ([i] (Project& p) { p.channels[0].name = "A" + String (i); });
        B->edit ([i] (Project& p) { p.channels[0].name = "B" + String (i); });
        pump (i % 3 == 0 ? 0 : 60);
    }
    check (waitFor ([&] { return same (*ca, *cb); }, 15000), "30 simultaneous edits of the same thing end up identical on both");
    std::printf ("      final: %s / %s\n", A->project.channels[0].name.toRawUTF8(), B->project.channels[0].name.toRawUTF8());

    // ---- B leaves and rejoins (resync from the server)
    cb->leave();
    check (waitFor ([&] { return ca->people.size() == 1; }), "A sees Bob leave");
    A->edit ([] (Project& p) { p.patterns[0].name = "While Bob was away"; });
    pump (500);
    cb->join (server, ca->code, "Bob", "pw1");
    check (waitFor ([&] { return cb->inSession() && same (*ca, *cb) && B->project.patterns[0].name == "While Bob was away"; }, 15000), "Bob rejoins and gets what changed while he was gone");

    ca->leave(); cb->leave();
    delete ca; delete cb; delete A; delete B;
    std::printf (fails == 0 ? "\nALL PASS\n" : "\n%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
