// Zone Studios - shared application state (project, engine, devices, plugins, undo, settings)
#pragma once
#include "Model.h"
#include "Engine.h"
#include "PluginState.h"
#include "Theme.h"
#include "Packs.h"
#include "Scanner.h"

namespace zs
{

struct AppState : public ChangeBroadcaster, private MidiInputCallback, private Timer
{
    Project project;
    Engine engine { project };
    AudioDeviceManager deviceManager;
    AudioPluginFormatManager pluginFormats;
    KnownPluginList knownPlugins;
    int selectedChannel = 0;
    int selectedMixer = 1;
    bool dirty = false;
    std::function<void (const String&)> notify;        // small toast messages in the hint bar
    std::function<String()> captureWorkspace;          // the window layout, stored with each saved project
    std::function<void (AudioProcessor*)> onPluginRemoving;   // close its editor window first

    // settings
    int recordBits = 24, countInBars = 0, theme = 0;
    float metroVol = 1.0f, uiScale = 1.0f;
    bool followPlayback = true;
    bool typingKeyboard = false, typingSnapToScale = false; int typingOctave = 3, typingVelocity = 100;
    int look = tok::CoilLook;
    bool checkUpdates = true; String skippedVersion;
    bool smoothScroll = true, windowAnimations = true, reduceMotion = false, projectLayouts = true;
    String bgImage;
    StringArray recentFiles, favorites, kitFolders, recentSounds;
    std::unique_ptr<XmlElement> layouts { new XmlElement ("Layouts") };

    AppState()
    {
        pluginFormats.addDefaultFormats();
        loadPluginList();
        knownPlugins.setCustomScanner (std::make_unique<SafePluginScanner>());
        loadSettings();
        col::applyLook (look);
        startTimer (1500);           // watch for MIDI controllers
    }
    ~AppState() override { saveSettings(); }

    // ------------------------------------------------------------ folders
    static File appDataDir()
    {
        auto d = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Application Support").getChildFile ("Zone Studios");
       #if ! JUCE_MAC
        d = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Zone Studios");
       #endif
        d.createDirectory();
        return d;
    }
    static File homeDir (const String& sub)
    {
        auto d = File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Zone Studios").getChildFile (sub);
        d.createDirectory();
        return d;
    }
    static File projectsDir()  { return homeDir ("Projects"); }
    static File recordedDir()  { return homeDir ("Recorded"); }
    static File renderedDir()  { return homeDir ("Rendered"); }
    static File backupDir()    { return homeDir ("Backup"); }
    static File keyLabelDir()  { return homeDir ("Key Labels"); }

    // ------------------------------------------------------------ settings
    void loadSettings()
    {
        if (auto x = XmlDocument::parse (appDataDir().getChildFile ("settings.xml")))
        {
            recordBits = x->getIntAttribute ("recordBits", 24);
            countInBars = x->getIntAttribute ("countIn", 0); theme = x->getIntAttribute ("theme", 0);
            metroVol = (float) x->getDoubleAttribute ("metroVol", 1.0); uiScale = (float) x->getDoubleAttribute ("uiScale", 1.0);
            smoothScroll = x->getBoolAttribute ("smooth", true); Glide::enabled = smoothScroll;
            windowAnimations = x->getBoolAttribute ("winAnim", true); reduceMotion = x->getBoolAttribute ("reduceMotion", false); projectLayouts = x->getBoolAttribute ("projectLayouts", true);
            tok::reducedMotion = reduceMotion; if (reduceMotion) Glide::enabled = false;
            bgImage = x->getStringAttribute ("bgImage");
            collabServer = x->getStringAttribute ("collabServer"); collabName = x->getStringAttribute ("collabName");
            recentFiles.clear(); favorites.clear();
            for (auto* r : x->getChildWithTagNameIterator ("Recent")) if (File (r->getStringAttribute ("path")).existsAsFile()) recentFiles.add (r->getStringAttribute ("path"));
            for (auto* r : x->getChildWithTagNameIterator ("Fav")) favorites.add (r->getStringAttribute ("path"));
            kitFolders.clear(); recentSounds.clear();
            for (auto* r : x->getChildWithTagNameIterator ("Kit")) kitFolders.add (r->getStringAttribute ("path"));
            for (auto* r : x->getChildWithTagNameIterator ("RecentSound")) recentSounds.add (r->getStringAttribute ("path"));
            if (auto* l = x->getChildByName ("Layouts")) layouts = std::make_unique<XmlElement> (*l);
            look = jlimit (0, 2, x->getIntAttribute ("look", tok::CoilLook));      // settings from before 3.2 have no look: they get the new one once
            checkUpdates = x->getBoolAttribute ("updates", true); skippedVersion = x->getStringAttribute ("skipVersion");
            followPlayback = x->getBoolAttribute ("follow", true);
            typingKeyboard = x->getBoolAttribute ("typing", false); typingSnapToScale = x->getBoolAttribute ("typingScale", false);
            typingOctave = jlimit (0, 8, x->getIntAttribute ("typingOct", 3)); typingVelocity = jlimit (1, 127, x->getIntAttribute ("typingVel", 100));

            col::applyTheme (theme);
            engine.metroVolume = metroVol;
        }
    }
    void saveSettings()
    {
        XmlElement x ("ZoneStudiosSettings");
        x.setAttribute ("recordBits", recordBits);
        x.setAttribute ("countIn", countInBars); x.setAttribute ("theme", theme); x.setAttribute ("look", look); x.setAttribute ("updates", checkUpdates); x.setAttribute ("skipVersion", skippedVersion);
        x.setAttribute ("follow", followPlayback); x.setAttribute ("typing", typingKeyboard); x.setAttribute ("typingScale", typingSnapToScale); x.setAttribute ("typingOct", typingOctave); x.setAttribute ("typingVel", typingVelocity); x.setAttribute ("metroVol", metroVol);
        x.setAttribute ("uiScale", uiScale); x.setAttribute ("bgImage", bgImage); x.setAttribute ("smooth", smoothScroll); x.setAttribute ("winAnim", windowAnimations); x.setAttribute ("reduceMotion", reduceMotion); x.setAttribute ("projectLayouts", projectLayouts);
        x.setAttribute ("collabServer", collabServer); x.setAttribute ("collabName", collabName);
        for (auto& r : recentFiles) x.createNewChildElement ("Recent")->setAttribute ("path", r);
        for (auto& r : favorites) x.createNewChildElement ("Fav")->setAttribute ("path", r);
        for (auto& r : kitFolders) x.createNewChildElement ("Kit")->setAttribute ("path", r);
        for (auto& r : recentSounds) x.createNewChildElement ("RecentSound")->setAttribute ("path", r);
        if (layouts != nullptr) x.addChildElement (new XmlElement (*layouts));
        x.writeTo (appDataDir().getChildFile ("settings.xml"));
    }
    void addRecent (const File& f)
    {
        recentFiles.removeString (f.getFullPathName());
        recentFiles.insert (0, f.getFullPathName());
        while (recentFiles.size() > 12) recentFiles.remove (recentFiles.size() - 1);
        saveSettings();
    }

    int soundsVersion = 0;                          // bumps when kits / recent sounds change (browser refresh)
    void useSound (const File& f)
    {
        recentSounds.removeString (f.getFullPathName());
        recentSounds.insert (0, f.getFullPathName());
        while (recentSounds.size() > 30) recentSounds.remove (recentSounds.size() - 1);
        ++soundsVersion; sendChangeMessage();
    }

    void loadPluginList()
    {
        if (auto xml = XmlDocument::parse (appDataDir().getChildFile ("plugins.xml"))) knownPlugins.recreateFromXml (*xml);
    }
    void savePluginList()
    {
        if (auto xml = knownPlugins.createXml()) xml->writeTo (appDataDir().getChildFile ("plugins.xml"));
    }

    // ------------------------------------------------------------ editing + undo
    // edits to the project go through this so the audio thread never sees a half-made change.
    // Rapid edits (dragging) are merged into one undo step.
    template <typename Fn> void edit (Fn&& fn, bool rebuildInstruments = false)
    {
        const auto now = Time::getMillisecondCounter();
        if (now - lastSnap > 600 || undoStack.empty()) pushUndo();
        lastSnap = now;
        {
            const ScopedLock sl (project.lock);
            fn (project);
        }
        if (rebuildInstruments) engine.rebuildInstruments();
        dirty = true;
        ++changeCounter;
        sendChangeMessage();
    }
    // changes that arrive from collaborators: no undo step, no re-broadcast
    template <typename Fn> void applyRemote (Fn&& fn, bool rebuildInstruments)
    {
        {
            const ScopedLock sl (project.lock);
            fn (project);
        }
        if (rebuildInstruments) engine.rebuildInstruments();
        dirty = true;
        ++remoteEpoch;
        sendChangeMessage();
    }
    uint32 changeCounter = 0, remoteEpoch = 0;
    // live sessions: text for an empty mixer slot that holds a collaborator's plugin you don't have
    std::function<String (int, int)> slotPlaceholder;
    std::function<bool (int, int)> removeSlotPlaceholder;
    std::function<void (uint32)> onHistoryRestored;
    String collabServer, collabName;
    int presetsVersion = 0;     // bumped when a preset / template is saved (the Browser lists them)
    void checkpoint() { lastSnap = 0; }      // next edit starts a fresh undo step

    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void undo() { swapHistory (undoStack, redoStack); }
    void redo() { swapHistory (redoStack, undoStack); }
    void clearHistory() { undoStack.clear(); redoStack.clear(); }

    // ------------------------------------------------------------ helpers
    Pattern& currentPattern()
    {
        const int p = jlimit (0, (int) project.patterns.size() - 1, engine.currentPattern.load());
        return project.patterns[(size_t) p];
    }
    int firstFreeInsert() const
    {
        for (int t = 1; t < kNumMixerTracks; ++t)
        {
            bool used = false;
            for (auto& ch : project.channels) used |= ch.mixerTrack == t;
            if (! used && project.mixer[(size_t) t]->name.startsWith ("Insert ")) return t;
        }
        return 0;
    }

    void addChannel (Channel c)
    {
        edit ([&] (Project& p)
        {
            int used = 0; for (auto& ch : p.channels) used = jmax (used, ch.mixerTrack);
            c.mixerTrack = jlimit (1, kNumMixerTracks - 1, used + 1);
            if (c.colour == Colour (0xffd0142f)) c.colour = col::channelColour ((int) p.channels.size());
            p.mixer[(size_t) c.mixerTrack]->name = c.name;
            p.channels.push_back (c);
        }, true);
        selectedChannel = (int) project.channels.size() - 1;
        engine.liveChannel = selectedChannel;
        sendChangeMessage();
    }
    void selectChannel (int c)
    {
        selectedChannel = c;
        engine.liveChannel = c;
        sendChangeMessage();
    }

    static Channel makeDrum (DrumKind k)
    {
        Channel c; c.type = InstType::Drum; c.drum = k; c.name = drumName (k);
        c.rootNote = k == DrumKind::Bass808 ? 36 : (k == DrumKind::Perc ? 55 : 60);
        return c;
    }
    static Channel makeSynth (int preset)
    {
        Channel c; c.type = InstType::Synth; c.synthPreset = preset;
        c.synth = synthPresets()[(size_t) preset].p; c.name = synthPresets()[(size_t) preset].name;
        c.rootNote = 60;
        return c;
    }
    // ------------------------------------------------------------ AU / VST3 instrument channels
    // a channel that will hold an instrument plugin; the plugin itself is loaded by loadChannelPlugins()
    static Channel makePluginChannel (const PluginDescription& d, const MemoryBlock& state = {})
    {
        Channel c; c.type = InstType::Plugin; c.name = d.name; c.rootNote = 60;
        c.missingPlugin = instrumentXml (d, state);
        return c;
    }
    static String instrumentXml (const PluginDescription& d, const MemoryBlock& state, const String& preset = {})
    {
        XmlElement e ("Instrument");
        auto pd = d.createXml();
        pd->removeAttribute ("lastFileModTime"); pd->removeAttribute ("lastInfoUpdateTime");
        e.addChildElement (pd.release());
        e.setAttribute ("state", state.toBase64Encoding());
        const String name = preset.isNotEmpty() ? preset : (pstate::isAU (d) ? pstate::auPresetName (state) : String());
        if (name.isNotEmpty()) e.setAttribute ("preset", name);     // shown in reports; the full state above is what restores the sound
        return e.toString (XmlElement::TextFormat().singleLine().withoutHeader());
    }
    static String instrumentXml (AudioPluginInstance& p)
    {
        PluginDescription d; p.fillInPluginDescription (d);
        MemoryBlock mb; p.getStateInformation (mb);
        return instrumentXml (d, mb, pstate::isAU (d) ? String() : pstate::presetName (p));
    }
    static String presetOf (const String& xml) { auto x = parseXML (xml); return x != nullptr ? x->getStringAttribute ("preset") : String(); }
    // a mixer effect as saved in a project: <Plugin slot bypass state><PLUGIN .../></Plugin>
    static String effectXml (const PluginDescription& d, const MemoryBlock& state, int slot, bool bypass)
    {
        XmlElement e ("Plugin");
        e.setAttribute ("slot", slot); e.setAttribute ("bypass", bypass);
        auto pd = d.createXml(); pd->removeAttribute ("lastFileModTime"); pd->removeAttribute ("lastInfoUpdateTime");
        e.addChildElement (pd.release());
        e.setAttribute ("state", state.toBase64Encoding());
        return e.toString (XmlElement::TextFormat().singleLine().withoutHeader());
    }
    static bool parseEffectXml (const String& xml, PluginDescription& d, MemoryBlock& state, bool& bypass)
    {
        auto x = parseXML (xml);
        auto* pd = x != nullptr ? x->getFirstChildElement() : nullptr;
        if (pd == nullptr || ! d.loadFromXml (*pd)) return false;
        state.reset(); state.fromBase64Encoding (x->getStringAttribute ("state"));
        bypass = x->getBoolAttribute ("bypass");
        return true;
    }
    static bool parseInstrumentXml (const String& xml, PluginDescription& d, MemoryBlock& state)
    {
        auto x = parseXML (xml);
        auto* pd = x != nullptr ? x->getChildByName ("PLUGIN") : nullptr;
        if (pd == nullptr || ! d.loadFromXml (*pd)) return false;
        state.reset(); state.fromBase64Encoding (x->getStringAttribute ("state"));
        return true;
    }
    // find a plugin from a saved description on this Mac (exact, then same name + maker, then the same plugin in another format)
    bool findPlugin (const PluginDescription& want, PluginDescription& found) const
    {
        if (want.pluginFormatName == "Zone") { found = want; return true; }
        auto types = knownPlugins.getTypes();
        for (auto& d : types) if (d.createIdentifierString() == want.createIdentifierString()) { found = d; return true; }
        for (auto& d : types) if (want.uniqueId != 0 && d.pluginFormatName == want.pluginFormatName && (d.uniqueId == want.uniqueId || (want.deprecatedUid != 0 && d.deprecatedUid == want.deprecatedUid))) { found = d; return true; }
        for (auto& d : types) if (d.name == want.name && d.manufacturerName == want.manufacturerName && d.pluginFormatName == want.pluginFormatName) { found = d; return true; }
        for (auto& d : types) if (d.name.equalsIgnoreCase (want.name) && d.pluginFormatName == want.pluginFormatName && (d.manufacturerName == want.manufacturerName || want.manufacturerName.isEmpty())) { found = d; return true; }
        for (auto& d : types) if (d.name == want.name && (d.manufacturerName == want.manufacturerName || want.manufacturerName.isEmpty())) { found = d; return true; }
        for (auto& d : types) if (d.name.equalsIgnoreCase (want.name)) { found = d; return true; }
        return false;
    }
    // loads every instrument channel whose plugin isn't loaded yet, ONE AT A TIME (several copies of the same
    // plugin starting at once - e.g. two Serums in an FL project - could leave the first one dead), retrying a
    // plugin that fails to start once. Reports the ones not installed and the ones that didn't start.
    // A call made while a load is running is folded into it (it runs again afterwards).
    void loadChannelPlugins (std::function<void (const StringArray& missing)> done = nullptr)
    {
        if (done) pluginLoadWaiters.push_back (std::move (done));
        if (pluginLoadBusy) { pluginLoadAgain = true; return; }
        pluginLoadBusy = true;
        auto run = std::make_shared<PluginLoadRun>();
        loadNextChannelPlugin (run);
    }
    bool isLoadingPlugins() const { return pluginLoadBusy; }
    static String failedPluginText (const String& name, const String& why) { return name + " - installed, but it didn't start" + (why.isNotEmpty() ? " (" + why + ")" : String()) + ". Double-click its channel to try again."; }
    // tests replace this to fake a plugin that fails to start
    std::function<void (const PluginDescription&, std::function<void (std::unique_ptr<AudioPluginInstance>, const String&)>)> createPluginHook;
    // plugins must be destroyed on the message thread, never inside a callback that might still use them
    void releaseLater (std::shared_ptr<AudioPluginInstance> p) { MessageManager::callAsync ([p] {}); }

    struct PluginLoadRun { StringArray missing, done, doneFx; };
    // what happened to plugin settings during the last load (format changes...) - shown in the load report
    StringArray pluginLoadNotes;
    bool pluginLoadBusy = false, pluginLoadAgain = false;
    std::vector<std::function<void (const StringArray&)>> pluginLoadWaiters;
    std::shared_ptr<int> lifeToken = std::make_shared<int> (0);
    void finishPluginLoad (std::shared_ptr<PluginLoadRun> run)
    {
        if (pluginLoadAgain) { pluginLoadAgain = false; run->done.clear(); run->doneFx.clear(); loadNextChannelPlugin (run); return; }   // keep what's missing so far
        pluginLoadBusy = false;
        auto waiters = std::move (pluginLoadWaiters); pluginLoadWaiters.clear();
        for (auto& w : waiters) if (w) w (run->missing);
    }
    void loadNextChannelPlugin (std::shared_ptr<PluginLoadRun> run)
    {
        for (auto& c : project.channels)
        {
            if (c.type != InstType::Plugin || c.plugin != nullptr || c.missingPlugin.isEmpty() || run->done.contains (c.missingPlugin)) continue;
            const String key = c.missingPlugin;
            run->done.add (key);
            PluginDescription want, use; MemoryBlock state;
            if (! parseInstrumentXml (key, want, state)) continue;
            if (! findPlugin (want, use)) { c.pluginError = "not installed"; run->missing.addIfNotAlreadyThere (want.name + (want.manufacturerName.isNotEmpty() ? " (" + want.manufacturerName + ")" : String())); continue; }
            c.pluginError = {};
            startChannelPlugin (run, key, want, use, state, c.name, 0);
            return;
        }
        // then the mixer's effects, also one at a time
        for (int t = 0; t < (int) project.mixer.size(); ++t)
            for (int s = 0; s < kSlotsPerTrack; ++s)
            {
                auto& mt = *project.mixer[(size_t) t];
                const String key = mt.missingSlot[(size_t) s];
                if (key.isEmpty() || mt.slots[(size_t) s] != nullptr || run->doneFx.contains (String (t) + ":" + String (s))) continue;
                run->doneFx.add (String (t) + ":" + String (s));
                PluginDescription want, use; MemoryBlock state; bool bypass = false;
                if (! parseEffectXml (key, want, state, bypass)) continue;
                if (! findPlugin (want, use))
                {
                    mt.slotError[(size_t) s] = "not installed";
                    run->missing.addIfNotAlreadyThere (want.name + (want.manufacturerName.isNotEmpty() ? " (" + want.manufacturerName + ")" : String()));
                    continue;
                }
                mt.slotError[(size_t) s] = {};
                startEffectPlugin (run, t, s, key, want, use, state, bypass, 0);
                return;
            }
        finishPluginLoad (run);
    }
    void startEffectPlugin (std::shared_ptr<PluginLoadRun> run, int t, int s, const String& key, const PluginDescription& want, const PluginDescription& use,
                            const MemoryBlock& state, bool bypass, int attempt)
    {
        std::weak_ptr<int> alive = lifeToken;
        auto cb = [this, alive, run, t, s, key, want, use, state, bypass, attempt] (std::unique_ptr<AudioPluginInstance> inst, const String& err)
        {
            if (alive.expired()) return;
            if (inst == nullptr && attempt == 0)
            {
                Timer::callAfterDelay (400, [this, alive, run, t, s, key, want, use, state, bypass]
                { if (! alive.expired()) startEffectPlugin (run, t, s, key, want, use, state, bypass, 1); });
                return;
            }
            auto& mt = *project.mixer[(size_t) t];
            if (inst != nullptr && mt.missingSlot[(size_t) s] == key && mt.slots[(size_t) s] == nullptr)
            {
                const auto res = pstate::apply (*inst, want, use, state);
                if (res.note.isNotEmpty()) pluginLoadNotes.add (inst->getName() + " on " + mt.name + ": " + res.note);
                std::unique_ptr<AudioPluginInstance> old;
                {
                    const ScopedLock sl (project.lock);
                    mt.slots[(size_t) s] = std::move (inst);
                    mt.bypass[(size_t) s] = bypass;
                    // keep the original settings in the project if they couldn't be applied here
                    if (res.how == pstate::Applied::Defaults) mt.keptSlot[(size_t) s] = key;
                    mt.missingSlot[(size_t) s] = {};
                    mt.slotError[(size_t) s] = {};
                }
                engine.recalcLatency();
                ++changeCounter; sendChangeMessage();
            }
            else if (inst == nullptr)
            {
                const String why = err.trim().isNotEmpty() ? err.trim() : String ("the plugin returned nothing");
                mt.slotError[(size_t) s] = why;
                run->missing.addIfNotAlreadyThere (failedPluginText (want.name + " on " + mt.name, why));
                sendChangeMessage();
            }
            loadNextChannelPlugin (run);
        };
        if (createPluginHook) createPluginHook (use, cb); else createPlugin (use, cb);
    }
    void startChannelPlugin (std::shared_ptr<PluginLoadRun> run, const String& key, const PluginDescription& want, const PluginDescription& use, const MemoryBlock& state, const String& chanName, int attempt)
    {
        std::weak_ptr<int> alive = lifeToken;
        auto cb = [this, alive, run, key, want, use, state, chanName, attempt] (std::unique_ptr<AudioPluginInstance> inst, const String& err)
        {
            if (alive.expired()) return;
            if (inst == nullptr && attempt == 0)
            {
                // the first start sometimes fails while the plugin's files are still loading: wait a moment, try again
                Timer::callAfterDelay (400, [this, alive, run, key, want, use, state, chanName]
                {
                    if (! alive.expired()) startChannelPlugin (run, key, want, use, state, chanName, 1);
                });
                return;
            }
            if (inst != nullptr)
            {
                // the plugin was created and prepared; now its saved settings go in (same format only - see PluginState.h)
                const auto res = pstate::apply (*inst, want, use, state);
                const String note = res.note.isNotEmpty() ? chanName + ": " + res.note : String();
                if (note.isNotEmpty()) pluginLoadNotes.add (note);
                std::shared_ptr<AudioPluginInstance> shared (inst.release());
                bool used = false;
                {
                    const ScopedLock sl (project.lock);
                    for (auto& ch : project.channels)
                        if (ch.type == InstType::Plugin && ch.plugin == nullptr && ch.missingPlugin == key)
                        {
                            ch.plugin = shared; ch.missingPlugin = {}; ch.pluginError = {}; ch.pluginNote = res.note;
                            if (res.how == pstate::Applied::Defaults) ch.keptPlugin = key;
                            used = true; break;
                        }
                }
                if (used) { engine.rebuildInstruments(); ++changeCounter; sendChangeMessage(); }
                else releaseLater (std::move (shared));
                // another channel with the very same plugin + settings gets its own instance
                for (auto& ch : project.channels) if (ch.type == InstType::Plugin && ch.plugin == nullptr && ch.missingPlugin == key) { run->done.removeString (key); break; }
            }
            else
            {
                const String why = err.trim().isNotEmpty() ? err.trim() : String ("the plugin returned nothing");
                for (auto& ch : project.channels) if (ch.missingPlugin == key) ch.pluginError = why;
                run->missing.addIfNotAlreadyThere (failedPluginText (chanName, why));
                sendChangeMessage();
            }
            loadNextChannelPlugin (run);
        };
        if (createPluginHook) createPluginHook (use, cb); else createPlugin (use, cb);
    }
    static Channel makeSampler (const File& f)
    {
        Channel c; c.type = InstType::Sampler; c.samplePath = f.getFullPathName();
        c.name = f.getFileNameWithoutExtension().upToFirstOccurrenceOf (" (", false, false);
        if (c.name.startsWith ("ZS ")) c.name = c.name.substring (3);
        c.rootNote = f.getFileName().containsIgnoreCase ("808") ? 36 : 60;
        c.sampler.setFollowNoteLength (false);
        if (f.getFileName().containsIgnoreCase ("808"))
        {
            // 808s: stop where the note stops, and a new 808 cuts the last one (no overlapping)
            c.sampler.setFollowNoteLength (true);
            c.sampler.volEnv.attack = 0.001f; c.sampler.volEnv.hold = 0; c.sampler.volEnv.decay = 0.3f; c.sampler.volEnv.sustain = 1.0f; c.sampler.volEnv.release = 0.06f;
            c.sampler.cutItself = true;
        }
        return c;
    }

    // create any plugin: built-in Zone effects or AU/VST3 (async)
    void createPlugin (const PluginDescription& d, std::function<void (std::unique_ptr<AudioPluginInstance>, const String&)> done)
    {
        if (d.pluginFormatName == "Zone")
        {
            auto fx = createZoneFX (d.fileOrIdentifier.fromFirstOccurrenceOf ("zone:", false, false));
            if (fx != nullptr) engine.preparePlugin (*fx);
            done (std::unique_ptr<AudioPluginInstance> (fx.release()), {});
            return;
        }
        pluginFormats.createPluginInstanceAsync (d, engine.getSampleRate(), engine.getBlockSize(),
            [this, done] (std::unique_ptr<AudioPluginInstance> p, const String& err)
            {
                if (p != nullptr) engine.preparePlugin (*p);
                done (std::move (p), err);
            });
    }
    // put a prepared plugin into a mixer slot (old one is destroyed outside the audio lock)
    void putPlugin (int track, int slot, std::unique_ptr<AudioPluginInstance> p)
    {
        if (! isPositiveAndBelow (track, kNumMixerTracks) || ! isPositiveAndBelow (slot, kSlotsPerTrack)) return;
        {
            const ScopedLock sl (project.lock);
            auto& mt = *project.mixer[(size_t) track];
            std::swap (mt.slots[(size_t) slot], p);
            mt.bypass[(size_t) slot] = false;
            mt.missingSlot[(size_t) slot] = {}; mt.slotError[(size_t) slot] = {}; mt.keptSlot[(size_t) slot] = {};   // replaced by the user
        }
        engine.recalcLatency();
        if (p != nullptr && onPluginRemoving) onPluginRemoving (p.get());
        p.reset();
        dirty = true;
        ++changeCounter;
        sendChangeMessage();
    }
    int firstEmptySlot (int track) const
    {
        for (int s = 0; s < kSlotsPerTrack; ++s)
            if (project.mixer[(size_t) track]->slots[(size_t) s] == nullptr && project.mixer[(size_t) track]->missingSlot[(size_t) s].isEmpty()) return s;
        return -1;
    }

    // name lookup used by the assistant: mixer track or channel by (fuzzy) name
    int findMixerTrack (const String& q) const
    {
        const auto s = q.trim().toLowerCase();
        if (s.isEmpty()) return -1;
        if (s == "master") return 0;
        if (s.startsWith ("insert ")) return s.fromFirstOccurrenceOf ("insert ", false, false).getIntValue();
        for (int t = 0; t < kNumMixerTracks; ++t) if (project.mixer[(size_t) t]->name.toLowerCase() == s) return t;
        for (auto& c : project.channels) if (c.name.toLowerCase() == s) return c.mixerTrack;
        for (int t = 0; t < kNumMixerTracks; ++t) if (project.mixer[(size_t) t]->name.toLowerCase().contains (s) || s.contains (project.mixer[(size_t) t]->name.toLowerCase())) return t;
        for (auto& c : project.channels) if (c.name.toLowerCase().contains (s) || s.contains (c.name.toLowerCase())) return c.mixerTrack;
        return -1;
    }

    // ------------------------------------------------------------ MIDI learn
    bool midiLearning = false; AutoTarget learnTarget; String learnName;
    void startMidiLearn (AutoTarget t, const String& name)
    {
        learnTarget = t; learnName = name; midiLearning = true; engine.lastCC = -1;
        if (notify) notify ("MIDI learn: move a knob or fader on your controller to link it to " + name + ".");
    }
    // called by the UI timer
    void pollMidiLearn()
    {
        if (! midiLearning || engine.lastCC.load() < 0) return;
        const int cc = engine.lastCC.load();
        midiLearning = false;
        edit ([&] (Project& p)
        {
            p.midiLinks.erase (std::remove_if (p.midiLinks.begin(), p.midiLinks.end(), [&] (const Project::MidiLink& l) { return l.target == learnTarget; }), p.midiLinks.end());
            p.midiLinks.push_back ({ cc, learnTarget, learnName });
        });
        if (notify) notify ("Linked controller CC " + String (cc) + " to " + learnName + ".");
    }

    // ------------------------------------------------------------ MIDI keyboards
    StringArray openMidiNames;
private:
    void timerCallback() override
    {
        auto devs = MidiInput::getAvailableDevices();
        for (auto& d : devs)
        {
            if (! deviceManager.isMidiInputDeviceEnabled (d.identifier))
            {
                deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
                deviceManager.addMidiInputDeviceCallback (d.identifier, this);
                if (! openMidiNames.contains (d.name))
                {
                    openMidiNames.add (d.name);
                    if (notify) notify ("MIDI controller connected: " + d.name + " - play it to hear the selected channel.");
                }
            }
        }
    }
    void handleIncomingMidiMessage (MidiInput*, const MidiMessage& m) override { engine.midiCollector.addMessageToQueue (m); }

    void pushUndo()
    {
        const ScopedLock sl (project.lock);
        undoStack.push_back (Snapshot::take (project));
        undoStack.back().remoteEpoch = remoteEpoch;
        if (undoStack.size() > 80) undoStack.erase (undoStack.begin());
        redoStack.clear();
    }
    void swapHistory (std::vector<Snapshot>& from, std::vector<Snapshot>& to)
    {
        if (from.empty()) return;
        const uint32 restoredEpoch = from.back().remoteEpoch;
        {
            const ScopedLock sl (project.lock);
            to.push_back (Snapshot::take (project));
            to.back().remoteEpoch = remoteEpoch;
            from.back().restore (project);
        }
        from.pop_back();
        // in a live session, undo only takes back YOUR edits: collaborators' later changes are put back on top
        if (onHistoryRestored) onHistoryRestored (restoredEpoch);
        lastSnap = 0;
        ++changeCounter;
        engine.rebuildInstruments();
        selectedChannel = jlimit (0, jmax (0, (int) project.channels.size() - 1), selectedChannel);
        dirty = true;
        sendChangeMessage();
    }

    std::vector<Snapshot> undoStack, redoStack;
    uint32 lastSnap = 0;
};

} // namespace zs
