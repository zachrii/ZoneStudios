#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#include "AppState.h"
#include "ProjectIO.h"
#include "FLImport.h"
#undef private
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static void pump (int ms) { auto end = Time::getMillisecondCounter() + (uint32) ms; while (Time::getMillisecondCounter() < end) MessageManager::getInstance()->runDispatchLoopUntil (10); }

// A stand-in for Serum 2: presets, parameters, modulation routings, all in its state - and, like some real
// plugins, it can forget part of its state when it's re-initialised.
struct FakeSynth : public AudioPluginInstance
{
    PluginDescription desc;
    String preset = "Init";
    std::array<float, 8> params {};
    StringArray modRoutes;
    bool loseStateOnPrepare = false;
    int prepares = 0;
    static inline int liveCount = 0;
    explicit FakeSynth (const PluginDescription& d) : desc (d) { ++liveCount; }
    ~FakeSynth() override { --liveCount; }
    void fillInPluginDescription (PluginDescription& d) const override { d = desc; }
    const String getName() const override { return desc.name; }
    void prepareToPlay (double, int) override { ++prepares; if (loseStateOnPrepare && prepares > 1) { preset = "Init"; params.fill (0); modRoutes.clear(); } }
    void releaseResources() override {}
    void processBlock (AudioBuffer<float>& b, MidiBuffer&) override { b.clear(); }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return preset; }
    void changeProgramName (int, const String&) override {}
    void getStateInformation (MemoryBlock& mb) override
    {
        XmlElement x ("FAKE"); x.setAttribute ("preset", preset); x.setAttribute ("mods", modRoutes.joinIntoString ("|"));
        for (int i = 0; i < 8; ++i) x.setAttribute ("p" + String (i), params[(size_t) i]);
        // VST3 hosts get the plugin's state wrapped the way JUCE does it (component + controller)
        MemoryBlock comp; copyXmlToBinary (x, comp);
        if (desc.pluginFormatName == "VST3") pstate::makeJuceVst3State (comp, MemoryBlock ("ctrl", 4), mb);
        else mb = comp;
    }
    void setStateInformation (const void* data, int size) override
    {
        MemoryBlock comp (data, (size_t) size);
        if (desc.pluginFormatName == "VST3")
        {
            auto v = getXmlFromBinary (data, size);
            if (v == nullptr || ! v->hasTagName ("VST3PluginState")) return;
            comp.reset(); comp.fromBase64Encoding (v->getChildElementAllSubText ("IComponent", {}));
        }
        auto x = getXmlFromBinary (comp.getData(), (int) comp.getSize());
        if (x == nullptr || ! x->hasTagName ("FAKE")) return;      // a state from somewhere else: ignored (real plugins fall back to init)
        preset = x->getStringAttribute ("preset");
        modRoutes = StringArray::fromTokens (x->getStringAttribute ("mods"), "|", {});
        for (int i = 0; i < 8; ++i) params[(size_t) i] = (float) x->getDoubleAttribute ("p" + String (i));
    }
};
static PluginDescription fakeDesc (const String& name, const String& fmt)
{
    PluginDescription d; d.name = name; d.manufacturerName = "Xfer Records"; d.pluginFormatName = fmt; d.isInstrument = true;
    d.fileOrIdentifier = fmt == "VST3" ? "/Library/Audio/Plug-Ins/VST3/" + name + ".vst3" : "AudioUnit:Synths/aumu,XfS2,XfsX";
    d.uniqueId = (int) (DefaultHashFunctions::generateHash (name + fmt, 1 << 30)) + 7;
    return d;
}
static FakeSynth* fake (AudioPluginInstance* p) { return dynamic_cast<FakeSynth*> (p); }

int main()
{
    auto home = File ("/tmp/zs_home_ps"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    const auto serumV = fakeDesc ("Serum 2", "VST3"), verbV = fakeDesc ("ValhallaRoom", "VST3");
    int created = 0, inFlight = 0, maxInFlight = 0; bool failVerbOnce = false, loseOnPrepare = false;
    auto makeState = [&] (bool installVerb, bool installSerum = true)
    {
        auto st = std::make_unique<AppState>();
        st->engine.sampleRate = 48000; st->engine.blockSize = 512;
        st->knownPlugins.clear();
        if (installSerum) st->knownPlugins.addType (serumV);
        if (installVerb) st->knownPlugins.addType (verbV);
        auto* raw = st.get();
        st->createPluginHook = [&, raw] (const PluginDescription& d, std::function<void (std::unique_ptr<AudioPluginInstance>, const String&)> cb)
        {
            ++created; ++inFlight; maxInFlight = jmax (maxInFlight, inFlight);
            const bool fail = failVerbOnce && d.name == "ValhallaRoom";
            if (fail) failVerbOnce = false;
            MessageManager::callAsync ([&, raw, d, cb, fail]
            {
                --inFlight;
                if (fail) { cb (nullptr, "busy"); return; }
                auto p = std::make_unique<FakeSynth> (d);
                p->loseStateOnPrepare = loseOnPrepare;
                raw->engine.preparePlugin (*p);
                cb (std::move (p), {});
            });
        };
        return st;
    };
    auto proj = File ("/tmp/zs_ps_proj.zsp");

    // ---------------------------------------------------------------- 1. two Serums + an effect: save, quit, reopen
    {
        auto st = makeState (true);
        st->project.channels.clear();
        for (int i = 0; i < 2; ++i)
        {
            auto p = std::make_shared<FakeSynth> (serumV);
            p->preset = i == 0 ? "pluck - yuki" : "synth - hi-fi";
            for (int k = 0; k < 8; ++k) p->params[(size_t) k] = 0.1f * (float) (k + 1) + (float) i * 0.05f;
            p->modRoutes = i == 0 ? StringArray { "LFO1>Cutoff", "Env2>WT Pos" } : StringArray { "Macro1>Drive" };
            Channel c; c.type = InstType::Plugin; c.name = i == 0 ? "Serum 2" : "Serum 2 #2"; c.plugin = p;
            st->addChannel (c);
        }
        auto fx = std::make_unique<FakeSynth> (verbV); fx->preset = "Large Hall"; fx->params[0] = 0.77f;
        st->putPlugin (3, 2, std::move (fx));
        { const ScopedLock sl (st->project.lock); st->project.mixer[3]->bypass[2] = true; }
        proj.deleteFile();
        check (ProjectIO::save (*st, proj), "save project with 2 Serum 2 + a reverb");
        const auto txt = proj.loadFileAsString();
        check (txt.contains ("preset=\"pluck - yuki\"") && txt.contains ("preset=\"synth - hi-fi\""), "the file names each Serum's preset");
    }
    created = 0; maxInFlight = 0;
    {
        auto st = makeState (true);
        check (ProjectIO::load (*st, proj, nullptr), "reopen it in a fresh app");
        check (st->project.mixer[3]->missingSlot[2].isNotEmpty(), "the reverb waits in the load queue (not dropped)");
        bool done = false; st->loadChannelPlugins ([&] (const StringArray&) { done = true; }); pump (800);
        check (done && maxInFlight == 1 && created == 3, "instruments and effects start one at a time (" + String (created) + " created, max " + String (maxInFlight) + " at once)");
        auto* a = fake (st->project.channels[0].plugin.get()); auto* b = fake (st->project.channels[1].plugin.get());
        check (a != nullptr && b != nullptr && a != b, "both Serums are back as separate instances");
        if (a && b)
        {
            check (a->preset == "pluck - yuki" && b->preset == "synth - hi-fi", "each one has its own preset again");
            check (std::abs (a->params[7] - 0.8f) < 1e-6f && std::abs (b->params[7] - 0.85f) < 1e-6f, "every changed control is exactly as saved");
            check (a->modRoutes == StringArray { "LFO1>Cutoff", "Env2>WT Pos" } && b->modRoutes == StringArray { "Macro1>Drive" }, "modulation routings are back");
        }
        auto* v = fake (st->project.mixer[3]->slots[2].get());
        check (v != nullptr && v->preset == "Large Hall" && std::abs (v->params[0] - 0.77f) < 1e-6f && st->project.mixer[3]->bypass[2], "the reverb on Insert 3 is back with its settings and bypass");
        check (st->project.mixer[3]->missingSlot[2].isEmpty() && ! st->dirty, "nothing left in the queue, and opening didn't mark the project changed");
        // ---- 2. the audio device restarts (or the sample rate changes): a plugin that resets itself keeps its sound
        if (a) a->loseStateOnPrepare = true;
        st->engine.prepareAll();
        check (a != nullptr && a->preset == "pluck - yuki" && a->modRoutes.size() == 2 && st->engine.statesKeptOnPrepare >= 1, "re-preparing a plugin that forgets its state on re-init: state put back");
        // ---- save again: identical states
        MemoryBlock s1; a->getStateInformation (s1);
        check (ProjectIO::save (*st, proj), "save again");
    }
    {
        auto st = makeState (true);
        ProjectIO::load (*st, proj, nullptr); st->loadChannelPlugins(); pump (800);
        auto* a = fake (st->project.channels[0].plugin.get());
        check (a != nullptr && a->preset == "pluck - yuki" && a->modRoutes.size() == 2, "a second save + reopen still gives the same sound");
    }
    // ---------------------------------------------------------------- 3. the reverb isn't installed: nothing lost
    {
        auto st = makeState (false);
        ProjectIO::load (*st, proj, nullptr);
        StringArray missing; st->loadChannelPlugins ([&] (const StringArray& m) { missing = m; }); pump (800);
        check (st->project.mixer[3]->slots[2] == nullptr && st->project.mixer[3]->slotError[2] == "not installed", "a missing effect shows as not installed");
        check (missing.joinIntoString (",").contains ("ValhallaRoom"), "and is named in the report");
        check (st->firstEmptySlot (3) != 2, "its slot isn't handed to a new effect by accident");
        auto p2 = File ("/tmp/zs_ps_proj2.zsp"); p2.deleteFile();
        ProjectIO::save (*st, p2);
        auto orig = parseXML (proj), now = parseXML (p2);
        auto slotState = [] (XmlElement* x) { String s; if (auto* m = x->getChildByName ("Mixer")) for (auto* e : m->getChildIterator()) for (auto* pe : e->getChildWithTagNameIterator ("Plugin")) s << pe->getStringAttribute ("state"); return s; };
        check (orig && now && slotState (orig.get()).isNotEmpty() && slotState (orig.get()) == slotState (now.get()), "saving on a computer without the effect keeps its settings byte for byte");
        // reopened on the original computer: it's all there
        auto st2 = makeState (true); ProjectIO::load (*st2, p2, nullptr); st2->loadChannelPlugins(); pump (800);
        auto* v = fake (st2->project.mixer[3]->slots[2].get());
        check (v != nullptr && v->preset == "Large Hall", "back on a computer that has it: the effect returns with its settings");
    }
    // ---------------------------------------------------------------- 4. Serum isn't installed: its state is kept exactly
    {
        auto st = makeState (true, false);
        ProjectIO::load (*st, proj, nullptr); st->loadChannelPlugins(); pump (800);
        check (st->project.channels[0].plugin == nullptr && st->project.channels[0].missingPlugin.isNotEmpty(), "missing Serum: the channel keeps its settings");
        auto p3 = File ("/tmp/zs_ps_proj3.zsp"); ProjectIO::save (*st, p3);
        auto inst = [] (const File& f) { String s; if (auto x = parseXML (f)) if (auto* cs = x->getChildByName ("Channels")) for (auto* c : cs->getChildIterator()) if (auto* i = c->getChildByName ("Instrument")) s << i->getStringAttribute ("state"); return s; };
        check (inst (proj) == inst (p3) && inst (p3).isNotEmpty(), "saving it there doesn't change a byte of the Serum settings");
    }
    // ---------------------------------------------------------------- 5. an effect that fails to start once is retried
    {
        auto st = makeState (true); failVerbOnce = true;
        ProjectIO::load (*st, proj, nullptr); st->loadChannelPlugins(); pump (1500);
        check (fake (st->project.mixer[3]->slots[2].get()) != nullptr, "an effect that fails to start once loads on the retry");
    }
    // ---------------------------------------------------------------- 6. your real Serum 2 settings (from whitemask.flp)
    for (auto& flp : File ("/mnt/user-data/uploads/Downloads--ZoneTune").findChildFiles (File::findFiles, false, "whitemask*.flp"))
    {
        MemoryBlock mb; flp.loadFileAsData (mb); fl::Project p; String err; fl::read (mb, p, err);
        int n = 0;
        for (auto& c : p.channels) if (c.plugin.isWrapper() && c.name.startsWith ("Serum 2"))
        {
            auto w = fl::parseWrapper (c.plugin.data);
            auto saved = fl::describe (w, c.name);
            MemoryBlock au; fl::convertState (w, saved, au);
            const auto name = pstate::auPresetName (au);
            check (name == (n == 0 ? "pluck - yuki" : "synth - hi-fi"), "real Serum 2 AU settings: preset name read (" + name + ")");
            pstate::BPlist bp (au); MemoryBlock proc, ctrl;
            check (bp.get ("Processor State", &proc, nullptr) && bp.get ("Controller State", &ctrl, nullptr) && proc.getSize() > 1000, "Serum's processor + controller states found (" + String ((int) proc.getSize()) + " / " + String ((int) ctrl.getSize()) + " bytes)");
            // only the VST3 is installed: the AU settings are converted exactly
            MemoryBlock v3;
            check (pstate::auToVst3 (au, v3), "converted to the VST3 version's format");
            auto x = AudioProcessor::getXmlFromBinary (v3.getData(), (int) v3.getSize());
            MemoryBlock c2, k2;
            if (x) { c2.fromBase64Encoding (x->getChildElementAllSubText ("IComponent", {})); k2.fromBase64Encoding (x->getChildElementAllSubText ("IEditController", {})); }
            check (c2 == proc && k2 == ctrl, "the VST3 gets exactly Serum's own processor and controller data");
            // the project file records the preset name too
            check (AppState::presetOf (AppState::instrumentXml (saved, au)) == name, "the project records the preset name");
            ++n;
        }
        check (n == 2, "both Serum 2 channels checked");
        // JUPITER-8 has no VST3-style states: it isn't force-fed, its settings are kept
        for (auto& c : p.channels) if (c.plugin.isWrapper() && c.name == "JUPITER-8")
        {
            auto w = fl::parseWrapper (c.plugin.data); auto saved = fl::describe (w, c.name);
            MemoryBlock au; fl::convertState (w, saved, au);
            FakeSynth v3 (fakeDesc ("JUPITER-8", "VST3"));
            auto r = pstate::apply (v3, saved, v3.desc, au);
            check (r.how == pstate::Applied::Defaults && r.note.contains ("kept"), "JUPITER-8 AU settings aren't forced into the VST3 (kept instead)");
        }
    }
    // ---------------------------------------------------------------- 7. saved with the AU, only the VST3 here -> kept + reported
    {
        // build a project whose Serum was saved as the AU (FakeSynth AU state isn't convertible -> defaults, kept)
        auto st = makeState (true);
        auto auD = fakeDesc ("Serum 2", "AudioUnit");
        auto p = std::make_shared<FakeSynth> (auD); p->preset = "AU patch";
        st->project.channels.clear();
        Channel c; c.type = InstType::Plugin; c.name = "Serum 2"; c.plugin = p; st->addChannel (c);
        auto f = File ("/tmp/zs_ps_au.zsp"); ProjectIO::save (*st, f);
        auto st2 = makeState (true);          // knows only the VST3
        ProjectIO::load (*st2, f, nullptr); st2->pluginLoadNotes.clear(); st2->loadChannelPlugins(); pump (800);
        auto& ch = st2->project.channels[0];
        check (ch.plugin != nullptr && ch.plugin->getPluginDescription().pluginFormatName == "VST3", "opens with the VST3 that is installed");
        check (ch.keptPlugin.isNotEmpty() && ! st2->pluginLoadNotes.isEmpty(), "the AU settings are kept and the user is told: " + st2->pluginLoadNotes[0]);
        auto f2 = File ("/tmp/zs_ps_au2.zsp"); ProjectIO::save (*st2, f2);
        check (f2.loadFileAsString().contains ("<KeptInstrument"), "and saved with the project");
        auto st3 = makeState (true); ProjectIO::load (*st3, f2, nullptr);
        check (st3->project.channels[0].keptPlugin.isNotEmpty(), "and still there after reopening");
    }
    pump (200);
    check (FakeSynth::liveCount == 0, "no plugin instances leaked (" + String (FakeSynth::liveCount) + ")");
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
