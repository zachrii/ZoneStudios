// Zone Studios - Mixer: 32 inserts + master, meters, routing, sends, 8 effect slots per track, plugin windows
#pragma once
#include "AppState.h"
#include "Art.h"
#include "Presets.h"

namespace zs
{

class PluginWindow : public DocumentWindow
{
public:
    PluginWindow (AudioPluginInstance& p, std::function<void (PluginWindow*)> closed)
        : DocumentWindow (p.getName(), col::panel, DocumentWindow::closeButton), onClosed (std::move (closed)), plugin (&p)
    {
        setUsingNativeTitleBar (true);
        if (auto* ed = p.createEditorIfNeeded()) setContentOwned (ed, true);
        else setContentOwned (new GenericAudioProcessorEditor (p), true);
        setResizable (false, false);
        if (Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr) centreWithSize (getWidth(), getHeight());
        setVisible (true);
        setAlwaysOnTop (true);
    }
    // instrument windows keep their plugin alive while open (the channel may be deleted meanwhile)
    PluginWindow (std::shared_ptr<AudioPluginInstance> p, std::function<void (PluginWindow*)> closed) : PluginWindow (*p, std::move (closed)) { keepAlive = std::move (p); }
    ~PluginWindow() override { clearContentComponent(); }      // the editor must go before the plugin
    void closeButtonPressed() override { if (onClosed) onClosed (this); }
    AudioProcessor* getPlugin() const { return plugin; }
    bool isInstrumentWindow() const { return keepAlive != nullptr; }
private:
    std::function<void (PluginWindow*)> onClosed;
    AudioProcessor* plugin;
    std::shared_ptr<AudioPluginInstance> keepAlive;
};

class PluginScanWindow : public DocumentWindow
{
public:
    PluginScanWindow (AppState& s, std::function<void()> closed)
        : DocumentWindow ("Plugin manager - scan your AU / VST3 plugins", col::panel, DocumentWindow::closeButton), st (s), onClosed (std::move (closed))
    {
        setUsingNativeTitleBar (true);
        // Waves can need minutes: an earlier scan that gave up must not keep the whole collection hidden
        for (auto& f : st.knownPlugins.getBlacklistedFiles()) if (f.containsIgnoreCase ("WaveShell")) st.knownPlugins.removeFromBlacklist (f);
        auto* list = new PluginListComponent (st.pluginFormats, st.knownPlugins, AppState::appDataDir().getChildFile ("scan-crash-guard.txt"), nullptr, true);
        setContentOwned (list, true);
        if (Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr) centreWithSize (780, 540); else setSize (780, 540);
        setResizable (true, false);
        setVisible (true);
    }
    void closeButtonPressed() override { st.savePluginList(); st.sendChangeMessage(); if (onClosed) onClosed(); }
private:
    AppState& st; std::function<void()> onClosed;
};

// ------------------------------------------------------------------------------------------------ one strip
class MixerStrip : public Component, private Timer
{
public:
    std::function<void()> onSelect;
    std::function<void (int)> onRouteClick;

    MixerStrip (AppState& s, int t) : st (s), track (t)
    {
        setComponentID ("strip" + String (t));
        addAndMakeVisible (fader); addAndMakeVisible (pan); addAndMakeVisible (mute); addAndMakeVisible (solo);
        addAndMakeVisible (widthK); addAndMakeVisible (inv);
        widthK.setRange (0, 2); widthK.setDoubleClickReturnValue (true, 1.0);
        setHelp (widthK, "Stereo separation: left = extra wide, centre = normal, right = mono (double-click resets)");
        widthK.onDragStart = [this] { st.checkpoint(); };
        widthK.onValueChange = [this] { st.edit ([this] (Project& p) { p.mixer[(size_t) track]->width = (float) (2.0 - widthK.getValue()); }); };
        inv.setButtonText (CharPointer_UTF8 ("\xc3\x98")); inv.setClickingTogglesState (true);
        setHelp (inv, "Polarity (phase) invert - fixes thin-sounding layered kicks or two-mic recordings");
        inv.onClick = [this] { st.edit ([this] (Project& p) { p.mixer[(size_t) track]->invert = inv.getToggleState(); }); };
        fader.setSliderStyle (Slider::LinearVertical); fader.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        fader.setRange (0.0, 2.0); fader.setSkewFactor (0.45); fader.setDoubleClickReturnValue (true, 0.8);
        pan.setRange (-1.0, 1.0); pan.setDoubleClickReturnValue (true, 0.0);
        mute.setButtonText ("M"); solo.setButtonText ("S");
        mute.setClickingTogglesState (true); solo.setClickingTogglesState (true);
        setHelp (fader, "Volume (double-click to reset)"); setHelp (pan, "Pan left / right");
        setHelp (mute, "Mute"); setHelp (solo, "Solo: hear only soloed tracks");
        fader.onDragStart = [this] { st.checkpoint(); select(); }; pan.onDragStart = [this] { st.checkpoint(); select(); };
        fader.onValueChange = [this] { st.edit ([this] (Project& p) { p.mixer[(size_t) track]->volume = (float) fader.getValue(); }); };
        pan.onValueChange = [this] { st.edit ([this] (Project& p) { p.mixer[(size_t) track]->pan = (float) pan.getValue(); }); };
        mute.onClick = [this] { st.edit ([this] (Project& p) { p.mixer[(size_t) track]->mute = mute.getToggleState(); }); };
        solo.onClick = [this] { st.edit ([this] (Project& p) { p.mixer[(size_t) track]->solo = solo.getToggleState(); }); };
        refresh();
        startTimerHz (25);
    }

    void refresh()
    {
        auto& mt = *st.project.mixer[(size_t) track];
        fader.setValue (mt.volume, dontSendNotification); pan.setValue (mt.pan, dontSendNotification);
        mute.setToggleState (mt.mute, dontSendNotification); solo.setToggleState (mt.solo, dontSendNotification);
        widthK.setValue (2.0 - mt.width, dontSendNotification); inv.setToggleState (mt.invert, dontSendNotification);
        repaint();
    }

    void paint (Graphics& g) override
    {
        auto& mt = *st.project.mixer[(size_t) track];
        const bool sel = st.selectedMixer == track;
        auto r = getLocalBounds().toFloat().reduced (1);
        ColourGradient bg (sel ? tok::border : tok::surface2, 0, r.getY(), tok::surface0, 0, r.getBottom(), false);
        g.setGradientFill (bg);
        if (tok::coil) { auto shape = coil::leaf (r, 16.0f, 4.0f); g.fillPath (shape); g.setColour (sel ? col::accent : tok::border); g.strokePath (shape, PathStrokeType (sel ? 1.8f : 1.0f)); }
        else { g.fillRoundedRectangle (r, 3); g.setColour (sel ? col::accent : tok::surface4); g.drawRoundedRectangle (r, 3, sel ? 1.5f : 1.0f); }
        // number + name
        g.setColour (track == 0 ? col::accent : col::dim); g.setFont (zfont (11.0f, true));
        g.drawText (track == 0 ? "M" : String (track), 0, 3, getWidth(), 14, Justification::centred);
        const Colour c = mt.colour.getARGB() != 0 ? mt.colour : col::accent;
        g.setColour (c.withAlpha (sel ? 0.9f : 0.5f)); g.fillRect (4.0f, 18.0f, getWidth() - 8.0f, 2.0f);
        // armed mic
        if (st.engine.armedTrack.load() == track && track > 0)
        { g.setColour (col::ember); g.setFont (zfont (9.0f, true)); g.drawText ("MIC", 0, 22, getWidth(), 12, Justification::centred); }
        // meter
        auto m = meterRect();
        g.setColour (tok::coil ? tok::surface0 : Colours::black); g.fillRect (m);
        auto drawBar = [&] (Rectangle<float> b, float pk)
        {
            const float db = Decibels::gainToDecibels (pk, -60.0f), h = jlimit (0.0f, 1.0f, (db + 60.0f) / 63.0f) * b.getHeight();
            ColourGradient mg (tok::meterHigh, 0, b.getY(), tok::meterLow, 0, b.getBottom(), false);
            mg.addColour (0.08, tok::meterHigh); mg.addColour (0.2, tok::meterMid); mg.addColour (0.35, tok::meterLow);
            g.setGradientFill (mg); g.fillRect (b.withTop (b.getBottom() - h));
            if (tok::coil) { g.setColour (tok::surface0.withAlpha (0.75f)); for (float y = b.getBottom() - 5; y > b.getY(); y -= 5) { Path v; v.startNewSubPath (b.getX(), y); v.lineTo (b.getCentreX(), y + 2); v.lineTo (b.getRight(), y); g.strokePath (v, PathStrokeType (1.0f)); } }      // the level is a ladder of scales
        };
        drawBar (m.withWidth (m.getWidth() * 0.5f - 0.5f), mt.peakL.load());
        drawBar (m.withTrimmedLeft (m.getWidth() * 0.5f + 0.5f), mt.peakR.load());
        {   // RMS (average loudness) line
            const float db = Decibels::gainToDecibels (mt.rms.load(), -60.0f), y = m.getBottom() - jlimit (0.0f, 1.0f, (db + 60.0f) / 63.0f) * m.getHeight();
            g.setColour (col::bone.withAlpha (0.8f)); g.fillRect (m.getX() - 2, y - 1, m.getWidth() + 4, 2.0f);
        }
        if (track == 0)
        {   // clip light
            auto cl = Rectangle<float> (m.getX() - 1, m.getY() - 12, m.getWidth() + 2, 8);
            g.setColour (mt.clips.load() > 0 ? tok::danger : tok::surface3); g.fillRoundedRectangle (cl, 2);
        }
        // fx dots: one per used slot
        int used = 0; for (auto& s : mt.slots) used += s != nullptr;
        for (int i = 0; i < used; ++i) { g.setColour (col::good); g.fillEllipse (6.0f + i * 7.0f, (float) getHeight() - 52, 5, 5); }
        // name at the bottom
        g.setColour (col::text); g.setFont (zfont (11.0f, true));
        g.drawFittedText (mt.name, Rectangle<int> (2, getHeight() - 44, getWidth() - 4, 26), Justification::centred, 2);
        // route arrow (to the selected track's output)
        const int s = st.selectedMixer;
        if (track != s && s > 0)
        {
            auto& sm = *st.project.mixer[(size_t) s];
            bool sendsHere = sm.route == track;
            for (auto& sd : sm.sends) sendsHere |= sd.level > 0 && sd.target == track;
            auto ar = routeRect();
            g.setColour (sendsHere ? col::accent : tok::border);
            Path p; p.addTriangle (ar.getX(), ar.getY(), ar.getRight(), ar.getY(), ar.getCentreX(), ar.getBottom()); g.fillPath (p);
        }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (4);
        r.removeFromTop (34);
        auto ms = r.removeFromTop (20);
        mute.setBounds (ms.removeFromLeft (ms.getWidth() / 2).reduced (1, 0)); solo.setBounds (ms.reduced (1, 0));
        r.removeFromTop (4);
        auto knobs = r.removeFromTop (34);
        pan.setBounds (knobs.removeFromLeft (knobs.getWidth() / 2).withSizeKeepingCentre (30, 30));
        widthK.setBounds (knobs.withSizeKeepingCentre (26, 26));
        inv.setBounds (r.removeFromTop (18).withSizeKeepingCentre (26, 16));
        r.removeFromBottom (58);
        fader.setBounds (r.withTrimmedRight (r.getWidth() / 2 - 6).withTrimmedLeft (0));
    }
    void mouseDown (const MouseEvent& e) override
    {
        if (track == 0 && Rectangle<float> (meterRect().getX() - 1, meterRect().getY() - 12, meterRect().getWidth() + 2, 8).expanded (3).contains (e.position)) { st.project.mixer[0]->clips = 0; repaint(); return; }
        if (routeRect().expanded (4).contains (e.position) && track != st.selectedMixer && onRouteClick) { onRouteClick (track); return; }
        select();
        if (e.mods.isPopupMenu()) stripMenu();
    }
    void mouseDoubleClick (const MouseEvent& e) override { if (e.y > getHeight() - 46) rename(); }

    std::function<void (int track)> onLoadFLPreset;
    std::function<void (AutoTarget, const String&, float)> onAutomate;

private:
    Rectangle<float> meterRect() const { const auto f = fader.getBounds().toFloat(); return { f.getRight() + 2, f.getY(), 10, f.getHeight() }; }
    Rectangle<float> routeRect() const { return { getWidth() * 0.5f - 6, (float) getHeight() - 14, 12, 9 }; }
    void select() { if (st.selectedMixer != track) { st.selectedMixer = track; st.sendChangeMessage(); } if (onSelect) onSelect(); }
    void rename()
    {
        auto* aw = new AlertWindow ("Rename mixer track", {}, MessageBoxIconType::NoIcon);
        aw->addTextEditor ("n", st.project.mixer[(size_t) track]->name);
        aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
        aw->enterModalState (true, ModalCallbackFunction::create ([this, aw] (int r)
        { if (r == 1) { const auto n = aw->getTextEditorContents ("n").trim(); if (n.isNotEmpty()) st.edit ([&] (Project& p) { p.mixer[(size_t) track]->name = n; }); } }), true);
    }
    void stripMenu()
    {
        PopupMenu m, colours;
        m.addItem (1, "Rename...");
        const StringArray cn { "Blood", "Ember", "Gold", "Violet", "Ice", "Venom Green", "Pink", "Bone" };
        for (int i = 0; i < 8; ++i) colours.addColouredItem (100 + i, cn[i], col::channelColour (i));
        m.addSubMenu ("Colour", colours);
        if (track > 0) m.addItem (2, st.engine.armedTrack.load() == track ? "Disarm recording" : "Arm for recording (mic plays here)");
        m.addItem (3, "Create automation clip: volume"); m.addItem (4, "Create automation clip: pan");
        m.addItem (5, "Reset fader & pan");
        m.addItem (6, "Link volume to a MIDI controller (learn)"); m.addItem (7, "Link pan to a MIDI controller (learn)");
        m.addSeparator();
        auto chains = Presets::list (Presets::mixerDir(), "*.zmx");
        bool anyFx = false; for (auto& sl : st.project.mixer[(size_t) track]->slots) anyFx |= sl != nullptr;
        m.addItem (8, "Save effect chain as preset...", anyFx);
        PopupMenu cm; for (int i = 0; i < jmin (400, chains.size()); ++i) cm.addItem (1000 + i, chains[i].getFileNameWithoutExtension());
        if (chains.isEmpty()) cm.addItem (-1, "(none saved yet)", false);
        m.addSubMenu ("Load effect chain (replaces this track's effects)", cm);
        m.addItem (9, "Load FL Studio mixer preset (.fst)...");
        m.showMenuAsync (PopupMenu::Options(), [this, chains] (int r)
        {
            auto& mt = *st.project.mixer[(size_t) track];
            if (r == 8)
            {
                Presets::askName ("Save effect chain", "Saves every effect on this track with its settings, to load on any track later.", mt.name + " chain", [this] (const String& n)
                {
                    Presets::saveWithOverwriteCheck (Presets::uniqueFile (Presets::mixerDir(), n, ".zmx"), [this, n]
                    {
                        const bool ok = Presets::saveMixerChain (*st.project.mixer[(size_t) track], n) != File();
                        ++st.presetsVersion;
                        if (st.notify) st.notify (ok ? "Saved effect chain \"" + n + "\"." : "Couldn't save the chain.");
                        st.sendChangeMessage();
                    });
                });
                return;
            }
            if (r == 9) { if (onLoadFLPreset) onLoadFLPreset (track); return; }
            if (r >= 1000 && r - 1000 < chains.size())
            {
                Presets::Chain ch;
                if (Presets::readMixerChain (chains[r - 1000], ch)) { st.checkpoint(); Presets::applyMixerChain (st, track, ch, false); if (st.notify) st.notify ("Loaded effect chain \"" + chains[r - 1000].getFileNameWithoutExtension() + "\" on " + mt.name + "."); }
                return;
            }
            if (r == 1) rename();
            else if (r == 2) { st.engine.armedTrack = st.engine.armedTrack.load() == track ? -1 : track; repaint(); }
            else if (r == 3 && onAutomate) { AutoTarget t; t.kind = AutoTarget::MixerVolume; t.index = track; onAutomate (t, mt.name + " Volume", mt.volume / 1.25f); }
            else if (r == 4 && onAutomate) { AutoTarget t; t.kind = AutoTarget::MixerPan; t.index = track; onAutomate (t, mt.name + " Pan", (mt.pan + 1) * 0.5f); }
            else if (r == 5) st.edit ([this] (Project& p) { p.mixer[(size_t) track]->volume = 0.8f; p.mixer[(size_t) track]->pan = 0; });
            else if (r == 6 || r == 7) { AutoTarget t; t.kind = r == 6 ? AutoTarget::MixerVolume : AutoTarget::MixerPan; t.index = track; st.startMidiLearn (t, mt.name + (r == 6 ? " volume" : " pan")); }
            else if (r >= 100) st.edit ([&] (Project& p) { p.mixer[(size_t) track]->colour = col::channelColour (r - 100); });
        });
    }
    void timerCallback() override
    {
        auto& mt = *st.project.mixer[(size_t) track];
        if (std::abs (fader.getValue() - mt.volume) > 1e-4 && ! fader.isMouseButtonDown()) fader.setValue (mt.volume, dontSendNotification);
        if (std::abs (pan.getValue() - mt.pan) > 1e-4 && ! pan.isMouseButtonDown()) pan.setValue (mt.pan, dontSendNotification);
        repaint (meterRect().toNearestInt().expanded (4).withTop (meterRect().toNearestInt().getY() - 14));
        if (std::abs (2.0 - widthK.getValue() - mt.width) > 1e-4 && ! widthK.isMouseButtonDown()) widthK.setValue (2.0 - mt.width, dontSendNotification);
        repaint (0, 18, getWidth(), 16);
    }
    AppState& st; int track;
    Slider fader; MiniKnob pan { true }, widthK { true }; TextButton mute, solo, inv;
};

// ------------------------------------------------------------------------------------------------ mixer view
class MixerView : public Component, private ChangeListener, private Timer
{
public:
    std::function<void (AutoTarget, const String&, float)> onAutomate;

    explicit MixerView (AppState& s) : st (s)
    {
        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&strips, false);
        viewport.setScrollBarsShown (false, true);
        for (int t = 0; t < kNumMixerTracks; ++t)
        {
            auto* m = stripComps.add (new MixerStrip (st, t));
            m->onSelect = [this] { refreshSide(); };
            m->onLoadFLPreset = [this] (int tr) { if (onLoadFLInsertPreset) onLoadFLInsertPreset (tr); };
            m->onRouteClick = [this] (int target) { toggleRoute (target); };
            m->onAutomate = [this] (AutoTarget tg, const String& n, float v) { if (onAutomate) onAutomate (tg, n, v); };
            strips.addAndMakeVisible (m);
        }
        // side panel
        addAndMakeVisible (side);
        for (int i = 0; i < kSlotsPerTrack; ++i)
        {
            auto* b = slotBtns.add (new SlotButton());
            b->onClick = [this, i] { slotClicked (i); };
            b->onRightClick = [this, i] { slotMenu (i); };
            side.addAndMakeVisible (b);
        }
        side.addAndMakeVisible (outBox); outBox.onChange = [this] { const int v = outBox.getSelectedId() - 2; st.edit ([&] (Project& p) { p.mixer[(size_t) st.selectedMixer]->route = v; }); };
        setHelp (outBox, "Where this track's sound goes (usually Master). Route several tracks to one insert to make a bus.");
        for (int i = 0; i < kMaxSends; ++i)
        {
            auto* cb = sendBoxes.add (new ComboBox());
            cb->onChange = [this, i] { const int v = sendBoxes[i]->getSelectedId() - 1; st.edit ([&] (Project& p) { auto& sd = p.mixer[(size_t) st.selectedMixer]->sends[(size_t) i]; sd.target = jmax (0, v); if (v <= 0) sd.level = 0; else if (sd.level <= 0) sd.level = 0.5f; }); refreshSide(); };
            side.addAndMakeVisible (cb);
            auto* k = sendKnobs.add (new MiniKnob());
            k->setRange (0, 1); k->onValueChange = [this, i] { st.edit ([&] (Project& p) { p.mixer[(size_t) st.selectedMixer]->sends[(size_t) i].level = (float) sendKnobs[i]->getValue(); }); };
            k->onDragStart = [this] { st.checkpoint(); };
            side.addAndMakeVisible (k);
        }
        for (int i = 0; i < kMaxSends; ++i)
        {
            auto* pb = preBtns.add (new ToggleButton ("PRE"));
            setHelp (*pb, "Pre-fader send: the send level ignores this track's fader (for headphone mixes / parallel tricks)");
            pb->onClick = [this, i] { st.edit ([&] (Project& p) { p.mixer[(size_t) st.selectedMixer]->sends[(size_t) i].pre = preBtns[i]->getToggleState(); }); };
            side.addAndMakeVisible (pb);
        }
        for (int k = 0; k < 3; ++k)
        {
            auto& q = eqKnobs[(size_t) k]; side.addAndMakeVisible (q); q.setRange (-18, 18, 0.1); q.setDoubleClickReturnValue (true, 0); q.setTitle (k == 0 ? "Low" : k == 1 ? "Mid" : "High");
            q.onDragStart = [this] { st.checkpoint(); };
            q.onValueChange = [this, k] { st.edit ([&] (Project& p) { p.mixer[(size_t) st.selectedMixer]->eqGain[(size_t) k] = (float) eqKnobs[(size_t) k].getValue(); }); };
            setHelp (q, String (k == 0 ? "Low" : k == 1 ? "Mid" : "High") + " of this track's EQ (after the effects), -18 to +18 dB. Double-click = off");
        }
        side.addAndMakeVisible (width); width.setRange (0, 2); width.setDoubleClickReturnValue (true, 1.0);
        width.onValueChange = [this] { st.edit ([&] (Project& p) { p.mixer[(size_t) st.selectedMixer]->width = (float) (2.0 - width.getValue()); }); };
        setHelp (width, "Stereo separation: left = extra wide, centre = normal, right = mono");
        st.addChangeListener (this);
        st.onPluginRemoving = [this] (AudioProcessor* p) { closeEditorFor (p); };
        refreshSide();
        startTimerHz (3);
    }
    ~MixerView() override { st.removeChangeListener (this); st.onPluginRemoving = nullptr; windows.clear(); }

    void paint (Graphics& g) override
    {
        g.fillAll (tok::surface0);
        auto sr = side.getBounds();
        g.setColour (tok::surface1); g.fillRect (sr);
        g.setColour (tok::border); g.drawVerticalLine (sr.getX() - 1, 0, (float) getHeight());
    }
    void resized() override
    {
        auto r = getLocalBounds();
        side.setBounds (r.removeFromRight (250));
        viewport.setBounds (r.reduced (4));
        const int w = 66, h = viewport.getHeight() - 12;
        strips.setSize (kNumMixerTracks * (w + 3) + 20, h);
        for (int t = 0; t < kNumMixerTracks; ++t) stripComps[t]->setBounds (t == 0 ? 0 : 12 + t * (w + 3), 0, w, h);
        layoutSide();
    }

    // ---- plugins
    void loadPlugin (int track, int slot, const PluginDescription& d, bool openEditorAfter = true)
    {
        st.createPlugin (d, [this, track, slot, openEditorAfter] (std::unique_ptr<AudioPluginInstance> inst, const String& err)
        {
            if (inst == nullptr) { messageBox (MessageBoxIconType::WarningIcon, "Couldn't load plugin", err); return; }
            st.putPlugin (track, slot, std::move (inst));
            refreshSide();
            if (openEditorAfter) openEditor (track, slot);
        });
    }
    void addToSelected (const PluginDescription& d)
    {
        const int t = st.selectedMixer, s = st.firstEmptySlot (t);
        if (s < 0) { messageBox (MessageBoxIconType::InfoIcon, "No free slot", "All 8 slots on this track are full."); return; }
        loadPlugin (t, s, d);
    }
    void addZoneTuneTo (int track)
    {
        for (auto& d : st.knownPlugins.getTypes())
            if (d.name.containsIgnoreCase ("ZoneTune") && ! d.isInstrument)
            {
                const int slot = st.firstEmptySlot (track);
                if (slot >= 0) loadPlugin (track, slot, d);
                return;
            }
        findZoneTune ([this, track] { addZoneTuneTo (track); });
    }
    void findZoneTune (std::function<void()> then = nullptr)
    {
        int found = 0;
        for (auto* fmt : st.pluginFormats.getFormats())
            for (auto& p : fmt->searchPathsForPlugins (fmt->getDefaultLocationsToSearch(), true, true))
            {
                if (! p.containsIgnoreCase ("ZoneTune")) continue;
                OwnedArray<PluginDescription> types;
                fmt->findAllTypesForFile (types, p);
                for (auto* t : types) { st.knownPlugins.addType (*t); ++found; }
            }
        st.savePluginList();
        st.sendChangeMessage();
        if (found == 0) messageBox (MessageBoxIconType::InfoIcon, "ZoneTune not found", "Install ZoneTune first (run build_mac.sh in the ZoneTune folder), then try again.");
        else if (then) then();
    }
    void openScanner()
    {
        if (scanWindow != nullptr) { scanWindow->toFront (true); return; }
        scanWindow = std::make_unique<PluginScanWindow> (st, [this] { MessageManager::callAsync ([this] { scanWindow.reset(); }); });
    }
    void openEditor (int track, int slot)
    {
        auto* p = st.project.mixer[(size_t) track]->slots[(size_t) slot].get();
        if (p == nullptr) return;
        for (auto* w : windows) if (w->getPlugin() == p) { w->toFront (true); return; }
        windows.add (new PluginWindow (*p, [this] (PluginWindow* w) { MessageManager::callAsync ([this, w] { windows.removeObject (w); }); }));
    }
    void closeAllEditors() { windows.clear(); }
    void openInstrumentEditor (int channel)
    {
        if (! isPositiveAndBelow (channel, (int) st.project.channels.size())) return;
        auto p = st.project.channels[(size_t) channel].plugin;
        if (p == nullptr) return;
        for (auto* w : windows) if (w->getPlugin() == p.get() && w->isOnDesktop()) { w->setVisible (true); w->setMinimised (false); w->toFront (true); return; }
        auto* w = new PluginWindow (p, [this] (PluginWindow* pw) { MessageManager::callAsync ([this, pw] { windows.removeObject (pw); }); });
        w->setName (st.project.channels[(size_t) channel].name + "  -  " + p->getName());
        windows.add (w);
    }
    void closeEditorFor (AudioProcessor* p) { for (int i = windows.size(); --i >= 0;) if (windows[i]->getPlugin() == p) windows.remove (i); }

private:
    struct SlotButton : public Button
    {
        SlotButton() : Button ({}) {}
        String label, info; bool used = false, bypassed = false; int index = 0;
        std::function<void()> onRightClick;
        void mouseDown (const MouseEvent& e) override { if (e.mods.isPopupMenu() && onRightClick) onRightClick(); else Button::mouseDown (e); }
        void paintButton (Graphics& g, bool over, bool) override
        {
            auto r = getLocalBounds().toFloat().reduced (1);
            g.setColour (used ? (bypassed ? tok::surface2 : tok::surface3) : tok::surface1); g.fillRoundedRectangle (r, 3);
            g.setColour (over ? col::accent : tok::border); g.drawRoundedRectangle (r, 3, 1);
            g.setColour (used ? (bypassed ? col::dim : col::good) : tok::border); g.fillEllipse (r.getX() + 6, r.getCentreY() - 3, 6, 6);
            g.setColour (used ? (bypassed ? col::dim : col::text) : col::dim); g.setFont (zfont (12.0f, used));
            g.drawText (used || label.isNotEmpty() ? label : "Slot " + String (index + 1) + "   +", r.withTrimmedLeft (18).withTrimmedRight (used ? 60 : 0).toNearestInt(), Justification::centredLeft, true);
            if (used) { g.setColour (col::dim); g.setFont (zfont (10.0f)); g.drawText (info, r.withTrimmedRight (6).toNearestInt(), Justification::centredRight); }
        }
    };

    void layoutSide()
    {
        auto r = side.getLocalBounds().reduced (10);
        r.removeFromTop (44);
        const int slotH = jlimit (15, 24, (r.getHeight() - 290) / jmax (1, slotBtns.size()) - 2);      // everything below always stays in view
        for (auto* b : slotBtns) { b->setBounds (r.removeFromTop (slotH)); r.removeFromTop (2); }
        r.removeFromTop (22);
        outBox.setBounds (r.removeFromTop (26));
        r.removeFromTop (22);
        for (int i = 0; i < kMaxSends; ++i) { auto row = r.removeFromTop (30); sendKnobs[i]->setBounds (row.removeFromRight (30)); preBtns[i]->setBounds (row.removeFromRight (52).reduced (2, 5)); sendBoxes[i]->setBounds (row.withTrimmedRight (4).reduced (0, 2)); r.removeFromTop (2); }
        r.removeFromTop (20);
        { auto row = r.removeFromTop (40); width.setBounds (row.removeFromLeft (40)); row.removeFromLeft (28); for (auto& q : eqKnobs) { q.setBounds (row.removeFromLeft (40)); row.removeFromLeft (4); } }
        side.repaint();
    }

    struct Side : public Component
    {
        MixerView* owner = nullptr;
        void paint (Graphics& g) override
        {
            auto& st = owner->st;
            const int t = st.selectedMixer;
            g.setColour (col::accent); g.setFont (zfont (15.0f, true));
            g.drawText ((t == 0 ? String ("MASTER") : "INSERT " + String (t)) + "  -  " + st.project.mixer[(size_t) t]->name, 10, 8, getWidth() - 20, 22, Justification::centredLeft, true);
            g.setColour (col::dim); g.setFont (zfont (10.5f, true));
            g.drawText ("EFFECTS  (click a slot to add / open)", 10, 30, getWidth() - 20, 14, Justification::centredLeft);
            auto y = owner->outBox.getY() - 18; g.drawText ("OUTPUT", 10, y, 200, 14, Justification::centredLeft);
            y = owner->sendBoxes[0]->getY() - 18; g.drawText ("SENDS (post-fader)", 10, y, 200, 14, Justification::centredLeft);
            y = owner->width.getY() - 16; g.drawText ("STEREO", 10, y, 66, 14, Justification::centredLeft); g.drawText ("EQ  LOW / MID / HIGH", 78, y, 160, 14, Justification::centredLeft);
            g.setFont (zfont (11.0f)); g.setColour (col::dim);
            g.drawFittedText ("Tip: select a track, then click the little arrow under another track to route or send to it. Put Zone Comp's SIDECHAIN on your kick to make the 808 duck.",
                              Rectangle<int> (10, owner->width.getBottom() + 8, getWidth() - 20, 60), Justification::topLeft, 4);
        }
    };
    Side sideImpl;
    Component& side = sideImpl;

    void refreshSide()
    {
        sideImpl.owner = this;
        const int t = st.selectedMixer;
        auto& mt = *st.project.mixer[(size_t) t];
        for (int i = 0; i < kSlotsPerTrack; ++i)
        {
            auto* b = slotBtns[i];
            b->index = i; b->used = mt.slots[(size_t) i] != nullptr; b->bypassed = mt.bypass[(size_t) i];
            b->label = b->used ? mt.slots[(size_t) i]->getName() : String();
            if (! b->used && st.slotPlaceholder) { auto ph = st.slotPlaceholder (t, i); if (ph.isNotEmpty()) b->label = ph + "  (collaborator's - not on this Mac)"; }
            if (! b->used && mt.missingSlot[(size_t) i].isNotEmpty())
            {
                PluginDescription d; MemoryBlock s0; bool by = false;
                AppState::parseEffectXml (mt.missingSlot[(size_t) i], d, s0, by);
                const auto& why = mt.slotError[(size_t) i];
                b->label = d.name + (why.isEmpty() ? "  (loading...)" : why == "not installed" ? "  (not installed - settings kept)" : "  (didn't start - click to retry)");
            }
            b->info = b->used ? String ((int) std::round (mt.slotCpu[(size_t) i].load() * 100)) + "% cpu" + (mt.slotMix[(size_t) i] < 0.999f ? "  " + String ((int) (mt.slotMix[(size_t) i] * 100)) + "% wet" : String()) : String();
            b->setComponentID ("slot" + String (t) + "_" + String (i));
            setHelp (*b, "Effect slot: click to add an effect (EQ, reverb, ZoneTune...) or open the one that's here. Right-click for bypass / remove.");
            b->repaint();
        }
        outBox.clear (dontSendNotification);
        outBox.addItem ("(nowhere)", 1);
        outBox.addItem ("Master", 2);
        for (int i = 1; i < kNumMixerTracks; ++i) outBox.addItem ("Insert " + String (i) + "  " + st.project.mixer[(size_t) i]->name, i + 2);
        outBox.setSelectedId (mt.route + 2, dontSendNotification);
        outBox.setEnabled (t != 0);
        for (int i = 0; i < kMaxSends; ++i)
        {
            auto* cb = sendBoxes[i];
            cb->clear (dontSendNotification);
            cb->addItem ("Send " + String (i + 1) + ": off", 1);
            for (int k = 1; k < kNumMixerTracks; ++k) if (k != t) cb->addItem ("-> " + String (k) + "  " + st.project.mixer[(size_t) k]->name, k + 1);
            const auto& sd = mt.sends[(size_t) i];
            cb->setSelectedId (sd.level > 0 ? sd.target + 1 : 1, dontSendNotification);
            cb->setEnabled (t != 0);
            sendKnobs[i]->setValue (sd.level, dontSendNotification);
            sendKnobs[i]->setEnabled (t != 0 && sd.level > 0);
            preBtns[i]->setToggleState (sd.pre, dontSendNotification); preBtns[i]->setEnabled (t != 0 && sd.level > 0);
        }
        width.setValue (2.0 - mt.width, dontSendNotification);
        for (size_t k = 0; k < 3; ++k) eqKnobs[k].setValue (mt.eqGain[k], dontSendNotification);
        for (auto* s : stripComps) s->repaint();
        sideImpl.repaint();
    }

    void toggleRoute (int target)
    {
        const int s = st.selectedMixer;
        if (s <= 0) return;
        PopupMenu m;
        auto& mt = *st.project.mixer[(size_t) s];
        m.addSectionHeader ("Insert " + String (s) + " -> Insert " + String (target));
        m.addItem (1, "Route here (replace output)", true, mt.route == target);
        m.addItem (2, "Send here (keep output)");
        m.addItem (3, "Remove route / send");
        m.addItem (4, "Use as sidechain source for a compressor here");
        m.showMenuAsync (PopupMenu::Options(), [this, s, target] (int r)
        {
            if (r == 1) st.edit ([&] (Project& p) { p.mixer[(size_t) s]->route = target; });
            else if (r == 2) st.edit ([&] (Project& p) { for (auto& sd : p.mixer[(size_t) s]->sends) if (sd.level <= 0) { sd.target = target; sd.level = 0.6f; break; } });
            else if (r == 3) st.edit ([&] (Project& p) { auto& mt2 = *p.mixer[(size_t) s]; if (mt2.route == target) mt2.route = 0; for (auto& sd : mt2.sends) if (sd.target == target) sd.level = 0; });
            else if (r == 4)
            {
                // add a compressor to the TARGET track with sidechain = selected
                const int slot = st.firstEmptySlot (target);
                if (slot < 0) return;
                st.createPlugin (zoneFXDescription ("comp"), [this, target, slot, s] (std::unique_ptr<AudioPluginInstance> inst, const String&)
                {
                    if (inst == nullptr) return;
                    for (auto* prm : inst->getParameters())
                        if (auto* c = dynamic_cast<AudioParameterChoice*> (prm)) c->setValueNotifyingHost (c->convertTo0to1 ((float) s));
                    st.putPlugin (target, slot, std::move (inst));
                    if (st.notify) st.notify ("Insert " + String (target) + " now ducks whenever Insert " + String (s) + " plays.");
                });
            }
            refreshSide();
        });
    }

    void slotClicked (int slot)
    {
        const int t = st.selectedMixer;
        if (st.project.mixer[(size_t) t]->slots[(size_t) slot] != nullptr) { openEditor (t, slot); return; }
        if (st.project.mixer[(size_t) t]->missingSlot[(size_t) slot].isNotEmpty())
        {
            // an effect from the project that isn't running: try again (it keeps its saved settings)
            st.project.mixer[(size_t) t]->slotError[(size_t) slot] = {};
            if (st.notify) st.notify ("Starting the effect again...");
            st.loadChannelPlugins ([this, t, slot] (const StringArray&)
            {
                const auto& mt = *st.project.mixer[(size_t) t];
                if (mt.slots[(size_t) slot] == nullptr && st.notify)
                    st.notify (mt.slotError[(size_t) slot] == "not installed" ? "That effect isn't installed on this computer. Its settings stay in the project. Right-click the slot > Remove to clear it."
                                                                             : "That effect still didn't start: " + mt.slotError[(size_t) slot]);
                refreshSide();
            });
            refreshSide();
            return;
        }
        PopupMenu m, zone, others;
        const String ph = st.slotPlaceholder ? st.slotPlaceholder (t, slot) : String();
        if (ph.isNotEmpty())
        {
            m.addSectionHeader (ph + " is used here by a collaborator, but isn't installed on this Mac");
            m.addItem (4, "Remove " + ph + " for everyone");
            m.addSeparator();
        }
        for (int i = 0; i < (int) zoneFXList().size(); ++i) zone.addItem (10 + i, String (zoneFXList()[(size_t) i].name) + "  -  " + zoneFXList()[(size_t) i].blurb);
        m.addSubMenu ("Zone effects (built in)", zone);
        auto types = st.knownPlugins.getTypes();
        bool hasZT = false;
        for (int i = 0; i < types.size(); ++i)
        {
            if (types[i].isInstrument) continue;
            if (types[i].name.containsIgnoreCase ("ZoneTune")) { m.addItem (1000 + i, "ZoneTune  (" + types[i].pluginFormatName + ")"); hasZT = true; }
            else others.addItem (1000 + i, types[i].name + "  (" + types[i].manufacturerName + ")");
        }
        m.addSubMenu ("My plugins", others, others.getNumItems() > 0);
        m.addSeparator();
        if (! hasZT) m.addItem (2, "Find ZoneTune on this Mac");
        m.addItem (3, "Scan all my plugins...");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (slotBtns[slot]), [this, t, slot, types] (int r)
        {
            if (r >= 10 && r < 10 + (int) zoneFXList().size()) loadPlugin (t, slot, zoneFXDescription (zoneFXList()[(size_t) (r - 10)].id));
            else if (r >= 1000) loadPlugin (t, slot, types[r - 1000]);
            else if (r == 2) findZoneTune ([this, t] { addZoneTuneTo (t); });
            else if (r == 3) openScanner();
            else if (r == 4 && st.removeSlotPlaceholder) { st.removeSlotPlaceholder (t, slot); refreshSide(); }
        });
    }
public:
    void savePluginPreset (int t, int slot)
    {
        auto* pl = st.project.mixer[(size_t) t]->slots[(size_t) slot].get();
        if (pl == nullptr) return;
        Presets::askName ("Save " + pl->getName() + " preset", "Saves this effect's settings so you can load them on any track.", "My " + pl->getName(), [this, t, slot] (const String& n)
        {
            auto* p2 = st.project.mixer[(size_t) t]->slots[(size_t) slot].get();
            if (p2 == nullptr) return;
            Presets::saveWithOverwriteCheck (Presets::uniqueFile (Presets::pluginDir (p2->getName()), n, ".zpp"), [this, t, slot, n]
            {
                if (auto* p3 = st.project.mixer[(size_t) t]->slots[(size_t) slot].get())
                {
                    const bool ok = Presets::savePlugin (*p3, n) != File();
                    ++st.presetsVersion; st.sendChangeMessage();
                    if (st.notify) st.notify (ok ? "Saved " + p3->getName() + " preset \"" + n + "\"." : "Couldn't save the preset.");
                }
            });
        });
    }
    void loadPluginPreset (int t, int slot, const File& f)
    {
        auto* pl = st.project.mixer[(size_t) t]->slots[(size_t) slot].get();
        if (pl == nullptr) return;
        String err;
        bool ok = false;
        if (f.hasFileExtension ("fst")) ok = loadFLPreset ? loadFLPreset (*pl, f, err) : false;
        else ok = Presets::loadPlugin (f, *pl, err);
        if (ok) { ++st.changeCounter; st.dirty = true; st.sendChangeMessage(); }
        if (st.notify) st.notify (ok ? "Loaded \"" + f.getFileNameWithoutExtension() + "\" into " + pl->getName() + "." : err);
    }
    void choosePluginPreset (int t, int slot)
    {
        auto* pl = st.project.mixer[(size_t) t]->slots[(size_t) slot].get();
        if (pl == nullptr) return;
        presetChooser = std::make_unique<FileChooser> ("Load a preset into " + pl->getName(), Presets::pluginDir (pl->getName()), "*.zpp;*.fst");
        presetChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, t, slot] (const FileChooser& fc)
        {
            auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            loadPluginPreset (t, slot, f);
            // keep a copy with this plugin's presets so it shows up in the menu next time
            if (auto* p2 = st.project.mixer[(size_t) t]->slots[(size_t) slot].get())
            {
                auto keep = Presets::pluginDir (p2->getName()).getChildFile (f.getFileName());
                if (keep != f && ! keep.existsAsFile()) f.copyFileTo (keep);
            }
        });
    }
    // FL Studio .fst import (set by the FL import module)
    std::function<bool (AudioPluginInstance&, const File&, String&)> loadFLPreset;
    std::function<void (int track)> onLoadFLInsertPreset;
    std::unique_ptr<FileChooser> presetChooser;
private:
    void slotMenu (int slot)
    {
        const int t = st.selectedMixer;
        auto& mt = *st.project.mixer[(size_t) t];
        if (mt.slots[(size_t) slot] == nullptr && mt.missingSlot[(size_t) slot].isNotEmpty())
        {
            PopupMenu m; m.addItem (1, "Try loading it again"); m.addItem (2, "Remove it (forgets its saved settings)");
            m.showMenuAsync (PopupMenu::Options(), [this, t, slot] (int r)
            {
                if (r == 1) slotClicked (slot);
                if (r == 2) { st.edit ([&] (Project& p) { auto& m2 = *p.mixer[(size_t) t]; m2.missingSlot[(size_t) slot] = {}; m2.slotError[(size_t) slot] = {}; m2.keptSlot[(size_t) slot] = {}; }); refreshSide(); }
            });
            return;
        }
        if (mt.slots[(size_t) slot] == nullptr) { slotClicked (slot); return; }
        PopupMenu m;
        m.addItem (1, "Open");
        m.addItem (2, "Bypass", true, mt.bypass[(size_t) slot]);
        m.addItem (3, "Move up", slot > 0); m.addItem (4, "Move down", slot < kSlotsPerTrack - 1);
        PopupMenu mixM; for (int pc : { 100, 75, 50, 35, 25, 10 }) mixM.addItem (200 + pc, String (pc) + "% wet", true, std::abs (mt.slotMix[(size_t) slot] * 100 - pc) < 1);
        m.addSubMenu ("Wet / dry mix", mixM);
        m.addItem (6, "Copy effect settings"); m.addItem (7, "Paste effect settings", copiedState.getSize() > 0);
        m.addSeparator();
        const String plName = mt.slots[(size_t) slot]->getName();
        auto pfiles = Presets::pluginPresets (plName);
        m.addItem (8, "Save preset...");
        PopupMenu pm; for (int i = 0; i < jmin (500, pfiles.size()); ++i) pm.addItem (1000 + i, pfiles[i].getFileNameWithoutExtension() + (pfiles[i].hasFileExtension ("fst") ? "  (FL Studio)" : ""));
        if (pfiles.isEmpty()) pm.addItem (-1, "(none saved yet)", false);
        m.addSubMenu ("Load preset", pm);
        m.addItem (9, "Load preset from a file (.zpp / FL Studio .fst)...");
        m.addSeparator();
        m.addItem (5, "Remove");
        m.showMenuAsync (PopupMenu::Options(), [this, t, slot, pfiles] (int r)
        {
            if (r == 8) { savePluginPreset (t, slot); return; }
            if (r == 9) { choosePluginPreset (t, slot); return; }
            if (r >= 1000 && r - 1000 < pfiles.size()) { loadPluginPreset (t, slot, pfiles[r - 1000]); return; }
            if (r == 1) openEditor (t, slot);
            else if (r == 2) { st.edit ([&] (Project& p) { auto& b = p.mixer[(size_t) t]->bypass[(size_t) slot]; b = ! b; }); st.engine.recalcLatency(); }
            else if (r == 3 || r == 4)
            {
                const int o = slot + (r == 3 ? -1 : 1);
                st.edit ([&] (Project& p) { auto& m2 = *p.mixer[(size_t) t]; std::swap (m2.slots[(size_t) slot], m2.slots[(size_t) o]); std::swap (m2.bypass[(size_t) slot], m2.bypass[(size_t) o]); });
            }
            else if (r == 5) st.putPlugin (t, slot, nullptr);
            else if (r >= 200) st.edit ([&] (Project& p) { p.mixer[(size_t) t]->slotMix[(size_t) slot] = (r - 200) / 100.0f; });
            else if (r == 6) { if (auto* pl = st.project.mixer[(size_t) t]->slots[(size_t) slot].get()) { copiedState.reset(); pl->getStateInformation (copiedState); copiedName = pl->getName(); } }
            else if (r == 7) { if (auto* pl = st.project.mixer[(size_t) t]->slots[(size_t) slot].get()) { if (pl->getName() == copiedName) pl->setStateInformation (copiedState.getData(), (int) copiedState.getSize()); else if (st.notify) st.notify ("Copied settings are for " + copiedName + " - paste them onto the same effect."); } }
            refreshSide();
        });
    }

    void changeListenerCallback (ChangeBroadcaster*) override
    {
        for (auto* s : stripComps) s->refresh();
        refreshSide();
        // close windows of instruments that are no longer in the project
        for (int i = windows.size(); --i >= 0;)
            if (windows[i]->isInstrumentWindow())
            {
                bool used = false;
                for (auto& c : st.project.channels) used |= c.plugin.get() == windows[i]->getPlugin();
                if (! used) windows.remove (i);
            }
    }
    void timerCallback() override
    {
        if (! isShowing()) return;
        auto& mt = *st.project.mixer[(size_t) st.selectedMixer];
        for (int i = 0; i < kSlotsPerTrack; ++i)
        {
            auto* b = slotBtns[i];
            if (! b->used) continue;
            const String info = String ((int) std::round (mt.slotCpu[(size_t) i].load() * 100)) + "% cpu" + (mt.slotMix[(size_t) i] < 0.999f ? "  " + String ((int) (mt.slotMix[(size_t) i] * 100)) + "% wet" : String());
            if (info != b->info) { b->info = info; b->repaint(); }
        }
    }

    AppState& st;
    Viewport viewport;
    Component strips;
    OwnedArray<MixerStrip> stripComps;
    OwnedArray<SlotButton> slotBtns;
    ComboBox outBox;
    OwnedArray<ComboBox> sendBoxes;
    OwnedArray<MiniKnob> sendKnobs;
    MiniKnob width { true }; std::array<MiniKnob, 3> eqKnobs { MiniKnob { true }, MiniKnob { true }, MiniKnob { true } };
    OwnedArray<PluginWindow> windows;
    MemoryBlock copiedState; String copiedName;
    OwnedArray<ToggleButton> preBtns;
    Rectangle<int> sideBoundsCache;
    std::unique_ptr<PluginScanWindow> scanWindow;
};

} // namespace zs
