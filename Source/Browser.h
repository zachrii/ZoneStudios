// Zone Studios - the Browser (left panel): project contents, sounds, plugins, presets, folders, search
#pragma once
#include "AppState.h"
#include "Art.h"
#include "Presets.h"
#include "SoundIndex.h"

namespace zs
{

inline bool isAudioFile (const File& f)
{
    return f.hasFileExtension ("wav;aif;aiff;mp3;flac;ogg;m4a");
}

class Browser : public Component, public FileDragAndDropTarget, private ChangeListener, private Thread
{
public:
    std::function<void (const File&)> onOpenProject, onAddSample;
    std::function<void (const String&)> onTemplate;
    std::function<void (const PluginDescription&)> onAddPlugin;
    std::function<void (int)> onAddSynth;
    std::function<void (int)> onSelectPattern;
    // .zch channel presets, .zmx effect chains, .zpp plugin presets, FL Studio .flp / .fst files
    std::function<void (const File&)> onPresetFile;
    static bool isPresetFile (const File& f) { return f.hasFileExtension ("zch;zmx;zpp;fst;flp"); }

    explicit Browser (AppState& s) : Thread ("Zone browser index"), st (s)
    {
        addAndMakeVisible (search);
        search.setTextToShowWhenEmpty ("Search sounds...", col::dim);
        search.onTextChange = [this] { rebuild(); };
        setHelp (search, "Search all your sounds. Words narrow it down (\"dark 808\"). Also: key:Cm  bpm:140  bpm:130-150  oneshot");
        addAndMakeVisible (filterBox);
        for (int t = 0; t < (int) SoundTag::NumTags; ++t) filterBox.addItem (tagPlural ((SoundTag) t), t + 1);
        filterBox.setSelectedId (1, dontSendNotification);
        filterBox.onChange = [this] { rebuild(); };
        setHelp (filterBox, "Show only one kind of sound (kicks, 808s, hats, loops...)");
        addAndMakeVisible (importB);
        importB.setButtonText ("+ KIT");
        importB.onClick = [this] { chooseKit(); };
        setHelp (importB, "Import a drum kit: pick its folder or .zip (or drop it on the Browser). Sounds are tagged automatically.");
        addAndMakeVisible (tree);
        tree.setRootItemVisible (false);
        tree.setDefaultOpenness (false);
        tree.setColour (TreeView::backgroundColourId, Colours::transparentBlack);
        tree.setColour (TreeView::linesColourId, col::line);
        tree.setIndentSize (14);
        setHelp (tree, "Click a sound to hear it. Drag it into the Playlist or Channel Rack, or double-click to add it as a new channel.");
        st.addChangeListener (this);
        rebuild();
        startThread (Thread::Priority::low);
    }
    ~Browser() override { stopThread (3000); tree.deleteRootItem(); st.removeChangeListener (this); }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        if (tok::anaconda)
        {
            g.setColour (tok::surface0); g.fillRect (r);
            art::drawSerpent (g, { { r.getX() - 30, r.getBottom() - 40 }, { r.getCentreX(), r.getBottom() - 160 }, { r.getRight() - 20, r.getBottom() - 70 }, { r.getCentreX() + 10, r.getBottom() - 10 } },
                              r.getWidth() * 0.28f, 0.22f, true);
            auto head = getLocalBounds().removeFromTop (28);
            ColourGradient gr (Colour (0xff2e070c), 0, 0, Colour (0xff120305), 0, 28, false);
            g.setGradientFill (gr); g.fillRect (head);
            art::drawIcon (g, art::Browser, head.removeFromLeft (28).toFloat().reduced (3), col::accent);
            g.setColour (col::text); g.setFont (zfont (13.0f, true));
            g.drawText ("Browser", head, Justification::centredLeft);
            auto foot = getLocalBounds().removeFromBottom (70).reduced (14, 8);
            art::drawLogo (g, foot.removeFromTop (34).toFloat(), true);
            g.setColour (col::dim); g.setFont (zfont (9.5f)); g.drawText ("S O U N D   B U I L T   D I F F E R E N T", foot, Justification::centredLeft);
            g.setColour (tok::border); g.drawVerticalLine (getWidth() - 1, 0, (float) getHeight());
            return;
        }
        g.setColour (tok::surface1); g.fillRect (r);
        auto head = getLocalBounds().removeFromTop (28);
        g.setColour (tok::surface2); g.fillRect (head);
        g.setColour (tok::border); g.drawHorizontalLine (27, 0, (float) getWidth());
        art::drawIcon (g, art::Browser, head.removeFromLeft (28).toFloat().reduced (7), tok::textMuted);
        g.setColour (tok::textMuted); g.setFont (tok::font (tok::fsSmall, true));
        g.drawText ("LIBRARY", head, Justification::centredLeft);
    }
    void paintOverChildren (Graphics& g) override
    {
        if (! dropping) return;
        g.setColour (col::accent.withAlpha (0.15f)); g.fillRect (getLocalBounds());
        g.setColour (col::accent); g.drawRect (getLocalBounds(), 2);
        g.setColour (col::text); g.setFont (zfont (14, true)); g.drawText ("Drop to import this kit", getLocalBounds(), Justification::centred);
    }
    void resized() override
    {
        auto r = getLocalBounds().withTrimmedRight (1);
        r.removeFromTop (28);
        auto sr = r.removeFromTop (28).reduced (6, 3);
        importB.setBounds (sr.removeFromRight (52)); sr.removeFromRight (4);
        search.setBounds (sr);
        filterBox.setBounds (r.removeFromTop (26).reduced (6, 2));
        r.removeFromBottom (70);
        tree.setBounds (r);
    }

    void rebuild()
    {
        auto* old = tree.getRootItem();
        auto openness = old != nullptr ? old->getOpennessState() : nullptr;
        tree.setRootItem (nullptr);
        delete old;
        auto* root = new Section (*this, "root", -1);
        const auto q = search.getText().trim();
        const auto filt = (SoundTag) (filterBox.getSelectedId() - 1);
        if (q.isNotEmpty() || filt != SoundTag::Any)
        {
            const auto Q = SoundIndex::Query::parse (q, filt);
            std::vector<SoundInfo> hits; int total = 0;
            {
                const ScopedLock sl (indexLock);
                for (auto& si : lib) if (Q.matches (si)) { if (hits.size() < 500) hits.push_back (si); ++total; }
            }
            String title = (q.isNotEmpty() ? "\"" + q + "\"" : String()) + (filt != SoundTag::Any ? (q.isNotEmpty() ? "  in " : "") + String (tagPlural (filt)) : String());
            auto* res = new Section (*this, String (total) + " sounds: " + title, art::Zoom);
            for (auto& si : hits) res->addSubItem (new FileItem (*this, si.file, &si));
            if (total > (int) hits.size()) res->addSubItem (new Section (*this, "Showing the first 500 - type more words to narrow it down", -1));
            if (hits.empty()) res->addSubItem (new Section (*this, indexReady ? "Nothing found" : "Still indexing your sounds...", -1));
            root->addSubItem (res);
            tree.setRootItem (root);
            res->setOpen (true);
            return;
        }
        // ---- drum kits
        {
            auto* kits = new Section (*this, "Drum kits", art::ChannelRack);
            kits->addSubItem (new ActionItem (*this, "+ Import a drum kit (folder or .zip)...", [this] { chooseKit(); }, "Pick a kit folder or .zip. Its sounds get tagged (kick, snare, 808...) and become searchable."));
            std::map<String, std::vector<SoundInfo>> byKit;
            {
                const ScopedLock sl (indexLock);
                for (auto& si : lib) if (isKitSound (si.file)) byKit[si.kit].push_back (si);
            }
            for (auto& [name, sounds] : byKit) kits->addSubItem (new KitItem (*this, name, std::move (sounds)));
            if (byKit.empty()) kits->addSubItem (new Section (*this, indexReady ? "(no kits yet)" : "Indexing your sounds...", -1));
            root->addSubItem (kits);
        }
        // ---- recent sounds
        {
            auto* rs = new Section (*this, "Recent sounds", art::Logger);
            for (auto& f : st.recentSounds) if (File (f).existsAsFile()) rs->addSubItem (new FileItem (*this, File (f), infoFor (File (f))));
            if (rs->getNumSubItems() == 0) rs->addSubItem (new Section (*this, "(sounds you use show up here)", -1));
            root->addSubItem (rs);
        }
        // ---- current project
        auto* proj = new Section (*this, "Current project", art::Playlist);
        auto* pats = new Section (*this, "Patterns", art::ChannelRack);
        for (int i = 0; i < (int) st.project.patterns.size(); ++i) pats->addSubItem (new ActionItem (*this, st.project.patterns[(size_t) i].name, [this, i] { if (onSelectPattern) onSelectPattern (i); }, "Click to edit this pattern"));
        proj->addSubItem (pats);
        auto* chans = new Section (*this, "Channels", art::Wave);
        for (auto& c : st.project.channels) chans->addSubItem (new Section (*this, c.name, -1));
        proj->addSubItem (chans);
        auto* clips = new Section (*this, "Audio clips", art::Wave);
        for (auto& a : st.project.assets) clips->addSubItem (a->file.existsAsFile() ? (TreeViewItem*) new FileItem (*this, a->file) : (TreeViewItem*) new Section (*this, a->name, -1));
        proj->addSubItem (clips);
        root->addSubItem (proj);
        // ---- favourites
        auto* favs = new Section (*this, "Favorites", art::Plus);
        for (auto& f : st.favorites) favs->addSubItem (new FileItem (*this, File (f), infoFor (File (f))));
        if (st.favorites.isEmpty()) favs->addSubItem (new Section (*this, "Right-click a sound > Add to favorites", -1));
        root->addSubItem (favs);
        // ---- recent
        auto* recent = new Section (*this, "Recent files", art::Logger);
        for (auto& f : st.recentFiles) recent->addSubItem (new FileItem (*this, File (f)));
        root->addSubItem (recent);
        // ---- plugins
        auto* plugs = new Section (*this, "Plugin database", art::Plugins);
        auto* zfx = new Section (*this, "Zone Effects", art::Plugins);
        for (auto& fx : zoneFXList())
        {
            const String id = fx.id;
            zfx->addSubItem (new ActionItem (*this, fx.name, [this, id] { if (onAddPlugin) onAddPlugin (zoneFXDescription (id)); }, String (fx.blurb) + ". Double-click to add it to the selected mixer track.", "zonefx:" + id, true));
        }
        plugs->addSubItem (zfx);
        auto* inst = new Section (*this, "Installed plugins", art::Plugins);
        auto types = st.knownPlugins.getTypes();
        for (int i = 0; i < types.size(); ++i)
        {
            auto d = types[i];
            inst->addSubItem (new ActionItem (*this, d.name + "  (" + d.pluginFormatName + ")", [this, d] { if (onAddPlugin) onAddPlugin (d); },
                                              d.manufacturerName + ". Double-click to add it to the selected mixer track.", "plugin:" + d.createIdentifierString(), true));
        }
        if (types.isEmpty()) inst->addSubItem (new Section (*this, "Use OPTIONS > Scan plugins", -1));
        plugs->addSubItem (inst);
        root->addSubItem (plugs);
        // ---- channel presets
        auto* presets = new Section (*this, "Channel presets", art::PianoRoll);
        std::map<String, Section*> cats;
        for (int i = 0; i < (int) synthPresets().size(); ++i)
        {
            const String cat = synthPresets()[(size_t) i].category;
            if (cats.find (cat) == cats.end()) { cats[cat] = new Section (*this, cat, -1); presets->addSubItem (cats[cat]); }
            cats[cat]->addSubItem (new ActionItem (*this, synthPresets()[(size_t) i].name, [this, i] { if (onAddSynth) onAddSynth (i); }, "Double-click to add this synth", "synth:" + String (i), true));
        }
        root->addSubItem (presets);
        // ---- your own presets
        {
            auto* mine = new Section (*this, "My presets", art::PianoRoll);
            auto addFiles = [this] (Section* sec, const File& dir, const String& pattern)
            {
                auto fs = dir.findChildFiles (File::findFiles, true, pattern); fs.sort();
                for (int i = 0; i < jmin (1000, fs.size()); ++i) sec->addSubItem (new FileItem (*this, fs[i]));
                if (fs.isEmpty()) sec->addSubItem (new Section (*this, "(none yet - right-click a channel / mixer track / effect to save one)", -1));
            };
            auto* ch = new Section (*this, "Channels", -1); addFiles (ch, Presets::channelsDir(), "*.zch"); mine->addSubItem (ch);
            auto* mx = new Section (*this, "Effect chains", -1); addFiles (mx, Presets::mixerDir(), "*.zmx"); mine->addSubItem (mx);
            auto* pl = new Section (*this, "Plugin presets", -1); addFiles (pl, Presets::pluginsDir(), "*.zpp;*.fst"); mine->addSubItem (pl);
            root->addSubItem (mine);
        }
        // ---- folders
        root->addSubItem (new FolderItem (*this, Packs::root(), "Packs"));
        root->addSubItem (new FolderItem (*this, AppState::recordedDir(), "Recorded"));
        root->addSubItem (new FolderItem (*this, AppState::renderedDir(), "Rendered"));
        root->addSubItem (new FolderItem (*this, AppState::backupDir(), "Backup"));
        auto* tmpl = new Section (*this, "Templates", art::LoopStarter);
        for (auto t : { "Trap", "Drill", "Underground", "Pop", "R&B", "Empty" })
            tmpl->addSubItem (new ActionItem (*this, String (t), [this, n = String (t)] { if (onTemplate) onTemplate (n); }, "Double-click to start a new project from this template", {}, true));
        for (auto& f : Presets::templates())
            tmpl->addSubItem (new ActionItem (*this, f.getFileNameWithoutExtension() + "  (mine)", [this, f] { if (onTemplate) onTemplate ("file:" + f.getFullPathName()); }, "Your template - double-click to start a new project from it", {}, true));
        root->addSubItem (tmpl);
        root->addSubItem (new FolderItem (*this, AppState::projectsDir(), "My projects"));
        for (auto& d : spliceDirs()) root->addSubItem (new FolderItem (*this, d, d.getFileName()));
        root->addSubItem (new FolderItem (*this, File::getSpecialLocation (File::userMusicDirectory), "Music"));
        root->addSubItem (new FolderItem (*this, AppState::homeDir ({}), "Zone Studios"));
        tree.setRootItem (root);
        if (openness != nullptr) root->restoreOpennessState (*openness);
    }

    AppState& st;

private:
    static Array<File> spliceDirs()
    {
        Array<File> out;
        for (auto& d : File::getSpecialLocation (File::userHomeDirectory).findChildFiles (File::findDirectories, false, "Splice*"))
            out.add (d);
        return out;
    }

    void changeListenerCallback (ChangeBroadcaster*) override
    {
        const auto sig = String ((int) st.project.patterns.size()) + "/" + String ((int) st.project.channels.size()) + "/" + String ((int) st.project.assets.size())
                         + "/" + String (st.knownPlugins.getNumTypes()) + "/" + String (st.presetsVersion) + "/" + String (st.soundsVersion) + "/" + st.recentFiles.joinIntoString ("|");
        for (auto& p : st.project.patterns) ignoreUnused (p);
        String names; for (auto& p : st.project.patterns) names << p.name; for (auto& c : st.project.channels) names << c.name;
        if (sig + names != lastSig) { lastSig = sig + names; if (search.getText().isEmpty()) rebuild(); }
    }

    // background index of every sound we can search (tags, key, bpm, length; lengths cached on disk)
    void run() override
    {
        Array<File> roots { Packs::root() };
        for (auto& k : st.kitFolders) roots.add (File (k));
        roots.addArray ({ AppState::recordedDir(), AppState::renderedDir() });
        roots.addArray (spliceDirs());
        roots.add (File::getSpecialLocation (File::userMusicDirectory));
        SoundIndex idx;
        idx.loadCache (SoundIndex::cacheFile());
        auto found = idx.scan (roots, [this] { return threadShouldExit(); });
        if (threadShouldExit()) return;
        idx.saveCache (SoundIndex::cacheFile());
        {
            const ScopedLock sl (indexLock);
            lib = std::move (found);
            byPath.clear();
            for (size_t i = 0; i < lib.size(); ++i) byPath[lib[i].file.getFullPathName()] = i;
        }
        indexReady = true;
        MessageManager::callAsync ([sp = Component::SafePointer<Browser> (this)] { if (sp != nullptr) sp->rebuild(); });
    }
    void reindex() { stopThread (4000); indexReady = false; startThread (Thread::Priority::low); }

    bool isKitSound (const File& f) const
    {
        if (f.isAChildOf (Packs::root())) return true;
        for (auto& k : st.kitFolders) if (f.isAChildOf (File (k))) return true;
        return false;
    }
    const SoundInfo* infoFor (const File& f)
    {
        const ScopedLock sl (indexLock);
        auto it = byPath.find (f.getFullPathName());
        return it != byPath.end() ? &lib[it->second] : nullptr;
    }

public:
    // import a kit (folder linked in place, zip unpacked into Packs) and re-index
    void importKit (const File& src)
    {
        String err;
        auto dir = SoundIndex::importKit (src, err);
        if (dir == File()) { if (st.notify) st.notify (err); return; }
        if (! dir.isAChildOf (Packs::root())) { st.kitFolders.addIfNotAlreadyThere (dir.getFullPathName()); }
        st.saveSettings();
        int n = 0; for (const auto& e : RangedDirectoryIterator (dir, true, "*", File::findFiles)) if (SoundIndex::isAudio (e.getFile())) ++n;
        if (st.notify) st.notify ("Imported \"" + dir.getFileName() + "\": " + String (n) + " sounds, tagged and searchable.");
        search.clear(); filterBox.setSelectedId (1, dontSendNotification);
        reindex();
    }
    void chooseKit()
    {
        kitChooser = std::make_unique<FileChooser> ("Choose a drum kit folder or .zip", File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads"), "*.zip");
        kitChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectDirectories,
                                 [this] (const FileChooser& fc) { if (fc.getResult() != File()) importKit (fc.getResult()); });
    }
    bool isInterestedInFileDrag (const StringArray& files) override
    {
        for (auto& f : files) if (File (f).isDirectory() || File (f).hasFileExtension ("zip")) return true;
        return false;
    }
    void fileDragEnter (const StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const StringArray&) override { dropping = false; repaint(); }
    void filesDropped (const StringArray& files, int, int) override
    {
        dropping = false; repaint();
        for (auto& f : files) if (File (f).isDirectory() || File (f).hasFileExtension ("zip")) importKit (File (f));
    }
    void removeKit (const String& kitName)
    {
        for (int i = st.kitFolders.size(); --i >= 0;) if (File (st.kitFolders[i]).getFileName() == kitName) st.kitFolders.remove (i);
        st.saveSettings(); reindex();
    }

private:
    // ------------------------------------------------------------ tree items
    struct Item : public TreeViewItem
    {
        Item (Browser& b, String t, int ic) : owner (b), text (std::move (t)), icon (ic) {}
        Browser& owner; String text; int icon;
        int getItemHeight() const override { return 22; }
        void paintItem (Graphics& g, int w, int h) override
        {
            if (isSelected()) { g.setColour (col::accent.withAlpha (0.25f)); g.fillRoundedRectangle (0, 1, (float) w, (float) h - 2, 3); }
            int x = 2;
            if (icon >= 0) { art::drawIcon (g, icon, Rectangle<float> (0, 0, (float) h, (float) h), col::accent); x = h + 2; }
            g.setColour (textColour()); g.setFont (zfont (13.0f, mightContainSubItems()));
            g.drawText (text, x, 0, w - x, h, Justification::centredLeft, true);
        }
        virtual Colour textColour() const { return col::text; }
        String getUniqueName() const override { return text; }
    };
    struct Section : public Item
    {
        using Item::Item;
        bool mightContainSubItems() override { return getNumSubItems() > 0; }
        void itemClicked (const MouseEvent&) override { if (getNumSubItems() > 0) setOpen (! isOpen()); }
    };
    struct ActionItem : public Item
    {
        ActionItem (Browser& b, String t, std::function<void()> fn, String helpText, String dragDesc = {}, bool dbl = false)
            : Item (b, std::move (t), -1), action (std::move (fn)), help (std::move (helpText)), drag (std::move (dragDesc)), needsDouble (dbl) {}
        std::function<void()> action; String help, drag; bool needsDouble;
        bool mightContainSubItems() override { return false; }
        Colour textColour() const override { return col::bone; }
        void itemClicked (const MouseEvent&) override { if (! needsDouble && action) action(); }
        void itemDoubleClicked (const MouseEvent&) override { if (needsDouble && action) action(); }
        var getDragSourceDescription() override { return drag.isNotEmpty() ? var (drag) : var(); }
        String getTooltip() override { return help; }
    };
    struct FileItem : public Item
    {
        FileItem (Browser& b, const File& f, const SoundInfo* si = nullptr) : Item (b, f.getFileName(), -1), file (f)
        {
            if (si != nullptr) { tag = si->tag; info = (si->tag != SoundTag::Other ? String (tagName (si->tag)) : String()) + (si->key.isNotEmpty() ? "  " + si->key : String()) + (si->bpm > 0 ? "  " + String (si->bpm) : String()); }
        }
        File file; SoundTag tag = SoundTag::Other; String info;
        bool mightContainSubItems() override { return false; }
        Colour textColour() const override { return isAudioFile (file) ? col::bone : (file.hasFileExtension ("zsp") ? col::ember : (isPresetFile (file) ? tok::warn : col::dim)); }
        void paintItem (Graphics& g, int w, int h) override
        {
            const int iw = info.isNotEmpty() ? jmin (w / 2, 18 + (int) GlyphArrangement::getStringWidth (zfont (10.5f), info)) : 0;
            if (iw > 0)
            {
                g.saveState(); g.reduceClipRegion (0, 0, w - iw, h); Item::paintItem (g, w, h); g.restoreState();
                g.setColour (col::dim); g.setFont (zfont (10.5f)); g.drawText (info, w - iw, 0, iw - 14, h, Justification::centredRight, true);
            }
            else Item::paintItem (g, w, h);
            if (isAudioFile (file)) { g.setColour (col::accent.withAlpha (0.6f)); g.fillEllipse ((float) w - 10, h * 0.5f - 2.5f, 5, 5); }
        }
        void itemClicked (const MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                PopupMenu m;
                const bool fav = owner.st.favorites.contains (file.getFullPathName());
                m.addItem (1, fav ? "Remove from favorites" : "Add to favorites");
                m.addItem (2, platformText ("Show in Finder"));
                if (isAudioFile (file)) m.addItem (3, "Add as a new channel");
                if (isAudioFile (file)) m.addItem (4, "Find similar sounds");
                m.showMenuAsync (PopupMenu::Options(), [this, fav] (int r)
                {
                    if (r == 1) { if (fav) owner.st.favorites.removeString (file.getFullPathName()); else owner.st.favorites.addIfNotAlreadyThere (file.getFullPathName()); owner.st.saveSettings(); MessageManager::callAsync ([b = &owner] { b->rebuild(); }); }
                    if (r == 2) file.revealToUser();
                    if (r == 3 && owner.onAddSample) owner.onAddSample (file);
                    if (r == 4) { auto* b = &owner; const auto t = tag; MessageManager::callAsync ([b, t] { b->search.clear(); b->filterBox.setSelectedId ((int) t + 1, sendNotificationAsync); }); }
                });
                return;
            }
            if (! isAudioFile (file)) return;
            owner.st.engine.previewFile (file);
            AudioFormatManager fm; fm.registerBasicFormats();
            if (std::unique_ptr<AudioFormatReader> r { fm.createReaderFor (file) })
                if (owner.st.notify) owner.st.notify (file.getFileName() + "   " + String (r->lengthInSamples / r->sampleRate, 2) + " s   " + String ((int) r->sampleRate) + " Hz   "
                                                      + String ((int) r->bitsPerSample) + "-bit   " + (r->numChannels > 1 ? "stereo" : "mono") + "   " + file.getParentDirectory().getFileName());
        }
        void itemDoubleClicked (const MouseEvent&) override
        {
            if (isAudioFile (file) && owner.onAddSample) owner.onAddSample (file);
            else if (file.hasFileExtension ("zsp") && owner.onOpenProject) owner.onOpenProject (file);
            else if (isPresetFile (file) && owner.onPresetFile) owner.onPresetFile (file);
        }
        var getDragSourceDescription() override { return isAudioFile (file) ? var ("file:" + file.getFullPathName()) : var(); }
    };
    struct FolderItem : public Item
    {
        FolderItem (Browser& b, const File& d, const String& label) : Item (b, label, art::Browser), dir (d) {}
        File dir; bool loaded = false;
        bool mightContainSubItems() override { return true; }
        void itemClicked (const MouseEvent&) override { setOpen (! isOpen()); }
        void itemOpennessChanged (bool open) override
        {
            if (! open || loaded) return;
            loaded = true;
            auto dirs = dir.findChildFiles (File::findDirectories, false);
            dirs.sort();
            for (auto& d : dirs) if (! d.getFileName().startsWith (".")) addSubItem (new FolderItem (owner, d, d.getFileName()));
            auto files = dir.findChildFiles (File::findFiles, false);
            files.sort();
            int n = 0;
            for (auto& f : files) if ((isAudioFile (f) || f.hasFileExtension ("zsp") || isPresetFile (f)) && n++ < 2000) addSubItem (new FileItem (owner, f));
            if (getNumSubItems() == 0) addSubItem (new Section (owner, "(empty)", -1));
        }
    };

    struct KitItem : public Item
    {
        KitItem (Browser& b, const String& name, std::vector<SoundInfo> s) : Item (b, name + "  (" + String ((int) s.size()) + ")", art::Browser), kitName (name), sounds (std::move (s)) {}
        String kitName; std::vector<SoundInfo> sounds; bool loaded = false;
        bool mightContainSubItems() override { return true; }
        String getUniqueName() const override { return "kit:" + kitName; }
        void itemClicked (const MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                PopupMenu m;
                m.addItem (1, platformText ("Show in Finder"));
                const bool linked = ! sounds.empty() && ! sounds.front().file.isAChildOf (Packs::root());
                if (linked) m.addItem (2, "Remove from the library (files stay where they are)");
                m.showMenuAsync (PopupMenu::Options(), [this] (int r)
                {
                    if (r == 1 && ! sounds.empty()) sounds.front().file.revealToUser();
                    if (r == 2) { auto* b = &owner; auto n = kitName; MessageManager::callAsync ([b, n] { b->removeKit (n); }); }
                });
                return;
            }
            setOpen (! isOpen());
        }
        void itemOpennessChanged (bool open) override
        {
            if (! open || loaded) return;
            loaded = true;
            std::map<int, Section*> cats;
            std::sort (sounds.begin(), sounds.end(), [] (const SoundInfo& a, const SoundInfo& b) { return a.name.compareNatural (b.name) < 0; });
            for (auto& si : sounds)
            {
                auto& sec = cats[(int) si.tag];
                if (sec == nullptr) sec = new Section (owner, tagPlural (si.tag), -1);
                if (sec->getNumSubItems() < 2000) sec->addSubItem (new FileItem (owner, si.file, &si));
            }
            for (auto& [t, sec] : cats) addSubItem (sec);
        }
    };

    TextEditor search;
    ComboBox filterBox;
    TextButton importB;
    std::unique_ptr<FileChooser> kitChooser;
    bool dropping = false;
    TreeView tree;
    CriticalSection indexLock;
    std::vector<SoundInfo> lib;
    std::map<String, size_t> byPath;
    std::atomic<bool> indexReady { false };
    String lastSig;
};

} // namespace zs
