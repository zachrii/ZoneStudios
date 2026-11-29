// Zone Studios - the Browser (left panel): project contents, sounds, plugins, presets, folders, search
#pragma once
#include "AppState.h"
#include "Art.h"
#include "Presets.h"

namespace zs
{

inline bool isAudioFile (const File& f)
{
    return f.hasFileExtension ("wav;aif;aiff;mp3;flac;ogg;m4a");
}

class Browser : public Component, private ChangeListener, private Thread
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
        setHelp (search, "Type to search all your sounds (packs, Splice, recordings)");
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
        g.setColour (Colour (0xff0a0304)); g.fillRect (r);
        art::drawSerpent (g, { { r.getX() - 30, r.getBottom() - 40 }, { r.getCentreX(), r.getBottom() - 160 }, { r.getRight() - 20, r.getBottom() - 70 }, { r.getCentreX() + 10, r.getBottom() - 10 } },
                          r.getWidth() * 0.28f, 0.22f, true);
        auto head = getLocalBounds().removeFromTop (28);
        ColourGradient gr (Colour (0xff2e070c), 0, 0, Colour (0xff120305), 0, 28, false);
        g.setGradientFill (gr); g.fillRect (head);
        art::drawIcon (g, art::Browser, head.removeFromLeft (28).toFloat().reduced (3), col::accent);
        g.setColour (col::text); g.setFont (zfont (13.0f, true));
        g.drawText ("Browser", head, Justification::centredLeft);
        // footer wordmark like the mockup
        auto foot = getLocalBounds().removeFromBottom (70).reduced (14, 8);
        art::drawLogo (g, foot.removeFromTop (34).toFloat(), true);
        g.setColour (col::dim); g.setFont (zfont (9.5f)); g.drawText ("S O U N D   B U I L T   D I F F E R E N T", foot, Justification::centredLeft);
        g.setColour (Colour (0xff3a0e14)); g.drawVerticalLine (getWidth() - 1, 0, (float) getHeight());
    }
    void resized() override
    {
        auto r = getLocalBounds().withTrimmedRight (1);
        r.removeFromTop (28);
        search.setBounds (r.removeFromTop (28).reduced (6, 3));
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
        if (q.isNotEmpty())
        {
            auto* res = new Section (*this, "Search results for \"" + q + "\"", art::Zoom);
            Array<File> hits;
            { const ScopedLock sl (indexLock); for (auto& f : index) if (f.getFileName().containsIgnoreCase (q)) { hits.add (f); if (hits.size() >= 300) break; } }
            for (auto& f : hits) res->addSubItem (new FileItem (*this, f));
            if (hits.isEmpty()) res->addSubItem (new Section (*this, indexReady ? "Nothing found" : "Still indexing your sounds...", -1));
            root->addSubItem (res);
            tree.setRootItem (root);
            res->setOpen (true);
            return;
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
        for (auto& f : st.favorites) favs->addSubItem (new FileItem (*this, File (f)));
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
                         + "/" + String (st.knownPlugins.getNumTypes()) + "/" + String (st.presetsVersion) + "/" + st.recentFiles.joinIntoString ("|");
        for (auto& p : st.project.patterns) ignoreUnused (p);
        String names; for (auto& p : st.project.patterns) names << p.name; for (auto& c : st.project.channels) names << c.name;
        if (sig + names != lastSig) { lastSig = sig + names; if (search.getText().isEmpty()) rebuild(); }
    }

    // background index of every audio file we can search
    void run() override
    {
        Array<File> roots { Packs::root(), AppState::recordedDir(), AppState::renderedDir() };
        roots.addArray (spliceDirs());
        roots.add (File::getSpecialLocation (File::userMusicDirectory));
        Array<File> found;
        for (auto& r : roots)
        {
            for (const auto& e : RangedDirectoryIterator (r, true, "*", File::findFiles))
            {
                if (threadShouldExit() || found.size() > 60000) break;
                if (isAudioFile (e.getFile())) found.addIfNotAlreadyThere (e.getFile());
            }
        }
        { const ScopedLock sl (indexLock); index.swapWith (found); }
        indexReady = true;
    }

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
        FileItem (Browser& b, const File& f) : Item (b, f.getFileName(), -1), file (f) {}
        File file;
        bool mightContainSubItems() override { return false; }
        Colour textColour() const override { return isAudioFile (file) ? col::bone : (file.hasFileExtension ("zsp") ? col::ember : (isPresetFile (file) ? Colour (0xffd8a24a) : col::dim)); }
        void paintItem (Graphics& g, int w, int h) override
        {
            Item::paintItem (g, w, h);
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
                m.showMenuAsync (PopupMenu::Options(), [this, fav] (int r)
                {
                    if (r == 1) { if (fav) owner.st.favorites.removeString (file.getFullPathName()); else owner.st.favorites.addIfNotAlreadyThere (file.getFullPathName()); owner.st.saveSettings(); MessageManager::callAsync ([b = &owner] { b->rebuild(); }); }
                    if (r == 2) file.revealToUser();
                    if (r == 3 && owner.onAddSample) owner.onAddSample (file);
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

    TextEditor search;
    TreeView tree;
    CriticalSection indexLock;
    Array<File> index;
    std::atomic<bool> indexReady { false };
    String lastSig;
};

} // namespace zs
