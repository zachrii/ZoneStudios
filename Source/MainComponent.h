// Zone Studios - main window: menu bar, transport, displays, browser, playlist workspace with floating windows,
// hint bar, start screen, recording, files, export, tools and tutorials
#pragma once
#include "AppState.h"
#include "Art.h"
#include "Windows.h"
#include "Browser.h"
#include "Playlist.h"
#include "ChannelRack.h"
#include "Pads.h"
#include "PianoRoll.h"
#include "Mixer.h"
#include "Tools.h"
#include "VoiceCloner.h"
#include "ProjectIO.h"
#include "Tutorial.h"
#include "AudioEditor.h"
#include "Collab.h"
#include "FLImport.h"
#include "Takes.h"
#include "Commands.h"
#include "TypingKeyboard.h"
#include "Updates.h"
#if JUCE_MAC
 #include <mach/mach.h>
#elif JUCE_WINDOWS
int zsProcessMemoryMB();     // PlatformWin.cpp (keeps <windows.h> out of the JUCE headers)
#endif

namespace zs
{

// ------------------------------------------------------------------------------------------------ top-bar widgets
struct TempoDisplay : public Component
{
    explicit TempoDisplay (AppState& s) : st (s) { setComponentID ("bpm"); setHelp (*this, "Tempo (BPM). Drag up/down to change, double-click to type. Trap ~140, Drill ~142, Pop ~105, R&B ~90."); setMouseCursor (MouseCursor::UpDownResizeCursor); }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (tok::surface0); g.fillRoundedRectangle (r, 4);
        g.setColour (tok::border); g.drawRoundedRectangle (r.reduced (0.5f), 4, 1);
        g.setColour (tok::anaconda ? Colour (0xffff3a3a) : tok::text); g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 17.0f, Font::bold)));
        g.drawText (String (st.project.bpm, 3), r.toNearestInt().withTrimmedRight (6), Justification::centredRight);
        g.setColour (col::dim); g.setFont (zfont (9.0f, true)); g.drawText ("BPM", r.toNearestInt().withTrimmedLeft (5), Justification::centredLeft);
    }
    void mouseDown (const MouseEvent& e) override
    {
        startBpm = st.project.bpm; st.checkpoint();
        if (e.mods.isAltDown()) { tap(); return; }
        if (e.mods.isPopupMenu())
        {
            PopupMenu m;
            m.addItem (1, "Tap tempo (Alt-click this display to the beat)");
            m.addSeparator();
            for (int b : { 70, 80, 85, 90, 100, 110, 120, 128, 130, 140, 145, 150, 160, 170 }) m.addItem (100 + b, String (b) + " BPM", true, std::abs (st.project.bpm - b) < 0.01);
            m.showMenuAsync (PopupMenu::Options(), [this] (int r)
            {
                if (r == 1 && st.notify) st.notify ("Tap tempo: hold Alt and click the BPM display on every beat (4+ taps).");
                if (r >= 100) { const double v = r - 100; st.edit ([v] (Project& p) { p.bpm = v; }); repaint(); }
            });
        }
    }
    void tap()
    {
        const double now = Time::getMillisecondCounterHiRes();
        if (! taps.empty() && now - taps.back() > 2000) taps.clear();
        taps.push_back (now);
        if (taps.size() > 8) taps.erase (taps.begin());
        if (taps.size() >= 3)
        {
            const double avg = (taps.back() - taps.front()) / (double) (taps.size() - 1);
            const double v = jlimit (40.0, 300.0, std::round (60000.0 / avg * 10) / 10);
            st.edit ([v] (Project& p) { p.bpm = v; }); repaint();
        }
    }
    std::vector<double> taps;
    void mouseDrag (const MouseEvent& e) override
    {
        if (e.mods.isAltDown() || e.mods.isPopupMenu()) return;
        const double v = jlimit (40.0, 300.0, std::round (startBpm - e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.05 : 0.5)));
        st.edit ([v] (Project& p) { p.bpm = v; }); repaint();
    }
    void mouseDoubleClick (const MouseEvent&) override
    {
        auto* aw = new AlertWindow ("Tempo", "Beats per minute (40 - 300)", MessageBoxIconType::NoIcon);
        aw->addTextEditor ("b", String (st.project.bpm, 1));
        aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
        aw->enterModalState (true, ModalCallbackFunction::create ([this, aw] (int r) { if (r == 1) { const double v = jlimit (40.0, 300.0, aw->getTextEditorContents ("b").getDoubleValue()); st.edit ([v] (Project& p) { p.bpm = v; }); repaint(); } }), true);
    }
    AppState& st; double startBpm = 140;
};

struct TimeDisplay : public Component
{
    explicit TimeDisplay (AppState& s) : st (s) { setHelp (*this, "Song position (bar : beat : step). Click to switch to minutes:seconds."); }
    void paint (Graphics& g) override
    {
        const double pos = st.engine.position.load();
        String t;
        if (showTime)
        {
            const double secs = pos / (st.project.bpm / 60.0 * kStepsPerBeat);
            t = String ((int) secs / 60) + ":" + String ((int) secs % 60).paddedLeft ('0', 2) + ":" + String ((int) (std::fmod (secs, 1.0) * 100)).paddedLeft ('0', 2);
        }
        else t = String ((int) (pos / kStepsPerBar) + 1) + ":" + String ((int) std::fmod (pos / kStepsPerBeat, 4.0) + 1).paddedLeft ('0', 2) + ":" + String ((int) std::fmod (pos, 4.0) + 1).paddedLeft ('0', 2);
        g.setColour (Colours::white.withAlpha (0.94f));
        g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), (float) getHeight() * 0.78f, Font::bold)));
        g.drawText (t, getLocalBounds(), Justification::centred);
        g.setColour (col::dim); g.setFont (zfont (8.5f, true));
        g.drawText (showTime ? "M:S:CS" : "B:ST:T", getLocalBounds().removeFromRight (40).removeFromBottom (12), Justification::centredRight);
    }
    void mouseDown (const MouseEvent&) override { showTime = ! showTime; repaint(); }
    AppState& st; bool showTime = false;
};

struct Scope : public Component
{
    explicit Scope (AppState& s) : st (s) { setHelp (*this, "Master output waveform"); }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (tok::surface0); g.fillRoundedRectangle (r, 3);
        st.engine.readScope (data);
        Path p; const float mid = r.getCentreY();
        for (size_t i = 0; i < data.size(); i += 4)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) data.size();
            const float y = mid - jlimit (-1.0f, 1.0f, data[i] * 2.5f) * r.getHeight() * 0.45f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (col::accent); g.strokePath (p, PathStrokeType (1.2f));
        g.setColour (tok::border); g.drawRoundedRectangle (r.reduced (0.5f), 3, 1);
    }
    AppState& st; std::vector<float> data;
};

struct CpuRam : public Component
{
    explicit CpuRam (AppState& s) : st (s) { setHelp (*this, "CPU load of the audio engine and memory used by Zone Studios"); }
    static int processMB()
    {
       #if JUCE_MAC
        mach_task_basic_info info; mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
        if (task_info (mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t) &info, &count) == KERN_SUCCESS) return (int) (info.resident_size / (1024 * 1024));
       #elif JUCE_WINDOWS
        return zsProcessMemoryMB();      // PlatformWin.cpp
       #endif
        return 0;
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const float cpu = (float) jlimit (0.0, 1.0, st.deviceManager.getCpuUsage());
        auto bar = [&] (Rectangle<float> b, float v, const String& label)
        {
            g.setColour (tok::surface0); g.fillRect (b);
            g.setColour (v > 0.75f ? col::ember : col::accent); g.fillRect (b.withWidth (b.getWidth() * v));
            g.setColour (col::text); g.setFont (zfont (9.5f, true)); g.drawText (label, b.toNearestInt().translated (b.getWidth() + 4, 0).withWidth (70), Justification::centredLeft);
        };
        bar (r.removeFromTop (r.getHeight() * 0.5f).reduced (0, 2).withWidth (60), cpu, String ((int) (cpu * 100)) + "% CPU");
        const int mb = memMB;
        bar (r.reduced (0, 2).withWidth (60), jlimit (0.0f, 1.0f, mb / 8000.0f), String (mb) + " MB");
        if (xruns > 0) { g.setColour (col::ember); g.setFont (zfont (9.0f, true)); g.drawText (String (xruns) + " glitches", getLocalBounds().removeFromRight (56), Justification::centredRight); }
    }
    AppState& st; int memMB = 0, xruns = 0;
};

struct PatSongSwitch : public Component
{
    explicit PatSongSwitch (AppState& s) : st (s) { setComponentID ("songMode"); setHelp (*this, "PAT = loop the pattern you're editing.  SONG = play the whole Playlist."); }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1);
        const bool song = st.engine.songMode.load();
        g.setColour (tok::surface0); g.fillRoundedRectangle (r, 4);
        g.setColour (song ? col::accent : tok::border); g.drawRoundedRectangle (r, 4, 1.2f);
        auto top = r.removeFromTop (r.getHeight() * 0.5f);
        g.setFont (zfont (10.5f, true));
        g.setColour (song ? col::dim : col::accent); g.drawText ("PAT", top.toNearestInt(), Justification::centred);
        g.setColour (song ? col::accent : col::dim); g.drawText ("SONG", r.toNearestInt(), Justification::centred);
        g.setColour (col::accent); g.fillEllipse (r.getRight() - 9, (song ? r.getCentreY() : top.getCentreY()) - 3, 6, 6);
    }
    void mouseDown (const MouseEvent&) override { st.engine.songMode = ! st.engine.songMode; st.engine.rewind(); repaint(); if (onChange) onChange(); }
    AppState& st; std::function<void()> onChange;
};

// ------------------------------------------------------------------------------------------------ on-screen / computer-keyboard piano
class KeyboardPanel : public Component, private MidiKeyboardState::Listener
{
public:
    explicit KeyboardPanel (AppState& s) : st (s), kb (state, MidiKeyboardComponent::horizontalKeyboard)
    {
        addAndMakeVisible (kb);
        kb.setAvailableRange (24, 108);
        kb.setLowestVisibleKey (48);
        kb.setKeyPressBaseOctave (5);
        kb.setColour (MidiKeyboardComponent::keyDownOverlayColourId, col::accent);
        kb.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, col::accent.withAlpha (0.3f));
        kb.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xffd9dde2));
        kb.setColour (MidiKeyboardComponent::blackNoteColourId, tok::surface2);
        kb.setColour (MidiKeyboardComponent::keySeparatorLineColourId, tok::border);
        kb.setColour (MidiKeyboardComponent::shadowColourId, Colour (0x44000000));
        setHelp (kb, "Click the keys to play the selected channel. To play with your computer keys, turn on the typing keyboard (the keys button in the toolbar): Z-M and Q-P rows, [ ] = octave.");
        kb.clearKeyMappings();          // the typing keyboard (toolbar) does computer-key playing for every window
        state.addListener (this);
    }
    // light a key that the typing keyboard is playing (without sending it to the engine twice)
    void showNote (int pitch, bool on) { const ScopedValueSetter<bool> svs (displayOnly, true); if (on) state.noteOn (1, pitch, 0.8f); else state.noteOff (1, pitch, 0.0f); }
    ~KeyboardPanel() override { state.removeListener (this); }
    void resized() override { kb.setBounds (getLocalBounds().reduced (4)); }
    void paint (Graphics& g) override { g.fillAll (tok::surface0); }
    void focusKeys() { kb.grabKeyboardFocus(); }
private:
    bool displayOnly = false;
    void handleNoteOn (MidiKeyboardState*, int ch, int note, float vel) override
    { if (displayOnly) return; auto m = MidiMessage::noteOn (ch, note, vel); m.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001); st.engine.midiCollector.addMessageToQueue (m); }
    void handleNoteOff (MidiKeyboardState*, int ch, int note, float) override
    { if (displayOnly) return; auto m = MidiMessage::noteOff (ch, note); m.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001); st.engine.midiCollector.addMessageToQueue (m); }
    AppState& st;
    MidiKeyboardState state;
    MidiKeyboardComponent kb;
};

// ------------------------------------------------------------------------------------------------ start screen
class StartScreen : public Component
{
public:
    std::function<void (const String&)> onTemplate;
    std::function<void()> onOpen, onTutorial, onLoopStarter;
    std::function<void (const File&)> onRecent;
    std::function<void()> onLiveSession;

    explicit StartScreen (AppState& s) : st (s)
    {
        for (auto* b : { &mine, &live }) addAndMakeVisible (b);
        mine.setButtonText ("MY TEMPLATES...");
        live.setButtonText ("JOIN / HOST A LIVE SESSION");
        setHelp (mine, "Start from one of your own templates (FILE > Save as template)");
        setHelp (live, "Make music online together with another producer, in real time");
        live.onClick = [this] { if (onLiveSession) onLiveSession(); };
        mine.onClick = [this]
        {
            PopupMenu m; auto ts = Presets::templates();
            for (int i = 0; i < ts.size(); ++i) m.addItem (1 + i, ts[i].getFileNameWithoutExtension());
            if (ts.isEmpty()) m.addItem (-1, "No templates yet: open a project and use FILE > Save as template", false);
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (&mine), [this, ts] (int r) { if (r > 0 && onTemplate) onTemplate ("file:" + ts[r - 1].getFullPathName()); });
        };
        const StringArray names { "Trap", "Drill", "Underground", "Pop", "R&B", "Empty" };
        const StringArray blurbs { "140 BPM - hard 808s, rolling hats", "142 BPM - sliding 808s, bouncy hats", "150 BPM - dark, heavy",
                                   "105 BPM - bright and catchy", "90 BPM - smooth, laid back", "Start from nothing" };
        for (int i = 0; i < names.size(); ++i)
        {
            auto* b = buttons.add (new TextButton (names[i]));
            b->setComponentID ("template" + names[i]);
            setHelp (*b, blurbs[i]);
            b->onClick = [this, n = names[i]] { if (onTemplate) onTemplate (n); };
            addAndMakeVisible (b);
            blurbLabels.add (blurbs[i]);
        }
        for (auto* b : { &open, &tutorial, &loop }) addAndMakeVisible (b);
        open.setButtonText ("OPEN A PROJECT...");
        tutorial.setButtonText ("NEW HERE? START THE TUTORIAL");
        loop.setButtonText ("LOOP STARTER - ROLL A BEAT");
        tutorial.setComponentID ("startTutorial");
        open.onClick = [this] { if (onOpen) onOpen(); };
        tutorial.onClick = [this] { if (onTutorial) onTutorial(); };
        loop.onClick = [this] { if (onLoopStarter) onLoopStarter(); };
        for (int i = 0; i < jmin (5, st.recentFiles.size()); ++i)
        {
            auto* b = recents.add (new TextButton (File (st.recentFiles[i]).getFileNameWithoutExtension()));
            b->onClick = [this, f = File (st.recentFiles[i])] { if (onRecent) onRecent (f); };
            addAndMakeVisible (b);
        }
    }
    void paint (Graphics& g) override
    {
        auto card = cardRect();
        if (tok::anaconda)
        {
            g.fillAll (Colours::black.withAlpha (0.85f));
            g.setColour (tok::surface1); g.fillRoundedRectangle (card.toFloat(), 14.0f);
            g.saveState(); g.reduceClipRegion (card); art::paintBackdrop (g, card.toFloat(), 1.2f); g.restoreState();
            g.setColour (col::accent); g.drawRoundedRectangle (card.toFloat().reduced (0.5f), 14.0f, 2.0f);
            auto r = card.reduced (36, 22);
            art::drawEmblem (g, r.removeFromTop (70).removeFromLeft (70).toFloat());
            art::drawLogo (g, Rectangle<float> ((float) card.getX() + 116, (float) card.getY() + 26, 420, 60));
            art::drawEye (g, Rectangle<float> ((float) card.getRight() - 150, (float) card.getY() + 30, 110, 46));
            paintStartText (g, card);
            return;
        }
        g.fillAll (Colours::black.withAlpha (0.72f));
        tok::popupShadow().drawForRectangle (g, card);
        if (tok::coil)
        {
            auto shape = coil::leaf (card.toFloat(), 44.0f, 12.0f);
            { Graphics::ScopedSaveState ss (g); g.reduceClipRegion (shape); g.setColour (tok::surface1); g.fillRect (card); g.setOpacity (1.0f); art::paintBackdrop (g, card.toFloat(), 1.5f); }
            ColourGradient eg (col::accent, (float) card.getX(), (float) card.getY(), col::ember.withAlpha (0.15f), (float) card.getRight(), (float) card.getBottom(), false); g.setGradientFill (eg); g.strokePath (shape, PathStrokeType (1.8f));
        }
        else { g.setColour (tok::surface1); g.fillRoundedRectangle (card.toFloat(), tok::radiusLg); g.setColour (tok::border); g.drawRoundedRectangle (card.toFloat().reduced (0.5f), tok::radiusLg, 1.0f); }
        auto r = card.reduced (36, 22);
        art::drawEmblem (g, r.removeFromTop (70).removeFromLeft (54).withSizeKeepingCentre (44, 44).toFloat());
        art::drawLogo (g, Rectangle<float> ((float) card.getX() + 100, (float) card.getY() + 30, 420, 56));
        paintStartText (g, card);
    }
    void paintStartText (Graphics& g, Rectangle<int> card)
    {
        g.setColour (tok::anaconda ? col::bone : tok::textMuted); g.setFont (tok::font (14.0f));
        g.drawText ("Make your first beat in minutes. Pick a starting point:", card.getX() + 36, card.getY() + 100, 600, 22, Justification::centredLeft);
        for (int i = 0; i < buttons.size(); ++i)
        {
            auto b = buttons[i]->getBounds();
            g.setColour (col::dim); g.setFont (zfont (11.5f));
            g.drawText (blurbLabels[i], b.getX(), b.getBottom() + 3, b.getWidth(), 16, Justification::centred);
        }
        if (! recents.isEmpty()) { g.setColour (col::dim); g.setFont (zfont (11.0f, true)); g.drawText ("RECENT", recents[0]->getX(), recents[0]->getY() - 18, 200, 16, Justification::centredLeft); }
    }
    void resized() override
    {
        auto card = cardRect();
        const int bw = 210, bh = 64, gap = 18;
        const int x0 = card.getX() + 36, y0 = card.getY() + 134;
        for (int i = 0; i < buttons.size(); ++i) buttons[i]->setBounds (x0 + (i % 3) * (bw + gap), y0 + (i / 3) * (bh + 30), bw, bh);
        const int w = 3 * bw + 2 * gap;
        tutorial.setBounds (x0, card.getBottom() - 132, w, 42);
        loop.setBounds (x0, card.getBottom() - 84, w / 2 - 4, 32);
        open.setBounds (x0 + w / 2 + 4, card.getBottom() - 84, w / 2 - 4, 32);
        for (int i = 0; i < recents.size(); ++i) recents[i]->setBounds (card.getRight() - 230, y0 + 4 + i * 34, 190, 28);
        mine.setBounds (card.getRight() - 230, card.getBottom() - 132, 190, 42);
        live.setBounds (card.getRight() - 230, card.getBottom() - 84, 190, 32);
    }
private:
    Rectangle<int> cardRect() const { return getLocalBounds().withSizeKeepingCentre (980, 580); }
    AppState& st;
    OwnedArray<TextButton> buttons, recents;
    StringArray blurbLabels;
    TextButton open, tutorial, loop, mine, live;
};

// ------------------------------------------------------------------------------------------------ export
class ExportJob : public ThreadWithProgressWindow
{
public:
    ExportJob (Engine& e, File m, File stems, Engine::ExportOptions o, int b)
        : ThreadWithProgressWindow ("Rendering your song...", true, false), engine (e), master (std::move (m)), stemDir (std::move (stems)), opt (o), bits (b) {}
    void run() override { ok = engine.exportAudio (master, stemDir, opt, bits, [this] (float p) { setProgress (p); }); }
    bool ok = false;
private:
    Engine& engine; File master, stemDir; Engine::ExportOptions opt; int bits;
};

// ------------------------------------------------------------------------------------------------ the workspace behind the floating windows
struct Workspace : public Component
{
    void paint (Graphics& g) override
    {
        if (custom.isValid())
        {
            g.drawImage (custom, getLocalBounds().toFloat(), RectanglePlacement::fillDestination);
            g.fillAll (Colours::black.withAlpha (0.55f));
        }
        else cache.draw (g, getLocalBounds());
    }
    void setBackground (const String& path) { custom = path.isNotEmpty() ? ImageFileFormat::loadFrom (File (path)) : Image(); repaint(); }
    void resized() override { wm.layout(); }
    art::BackdropCache cache;
    Image custom;
    WindowManager wm { *this };
};

// ------------------------------------------------------------------------------------------------ main component
class MainComponent : public Component, public DragAndDropContainer, public MenuBarModel, private Timer, private ChangeListener, public KeyListener
{
public:
    MainComponent()
        : browser (st), playlist (st), rack (st), piano (st), mixer (st), loopStarter (st), assistant (st), keyboard (st), editor (st),
          tempo (st), timeDisp (st), scope (st), cpu (st), patSong (st), tutorial (*this), start (st)
    {
        setLookAndFeel (&laf);
        LookAndFeel::setDefaultLookAndFeel (&laf);
        Packs::ensureBuilt();

        // ---- menu + top bar
        menuBar.setModel (this);
        addAndMakeVisible (menuBar);
        for (auto* b : { &playB, &stopB, &recB, &metroB, &undoB, &redoB, &saveB, &exportB,
                         &winPlaylist, &winRack, &winPiano, &winMixer, &winBrowser, &winPlugins, &winLoop, &winAssistant, &winLogger, &winLive, &micB, &tutorialsB, &settingsB })
            addAndMakeVisible (b);
        winLive.setComponentID ("winLive");
        winLive.onClick = [this] { livePanel.toggleVisible (defaultRect (7)); };
        addAndMakeVisible (peopleDots);
        peopleDots.onClick = [this] { livePanel.showAt (defaultRect (7)); };
        collab.onBeforeReplace = [this] { closePluginWindows(); editPanel.setVisible (false); };
        collab.onJoined = [this] { start.setVisible (false); refreshTop(); playlist.toFront (false); };
        playB.setComponentID ("playButton"); recB.setComponentID ("recordButton"); exportB.setComponentID ("exportButton");
        settingsB.setComponentID ("settingsButton"); tutorialsB.setComponentID ("tutorialsButton");
        winPlaylist.setComponentID ("winPlaylist"); winRack.setComponentID ("winRack"); winPiano.setComponentID ("winPiano"); winMixer.setComponentID ("winMixer");
        winLoop.setComponentID ("winLoop"); winAssistant.setComponentID ("winAssistant"); winLogger.setComponentID ("winLogger");
        playB.onClick = [this] { st.engine.togglePlay(); };
        stopB.onClick = [this] { stopTransport(); };
        recB.onClick = [this] { toggleRecord(); };
        metroB.onClick = [this] { st.engine.metronome = ! st.engine.metronome; };
        undoB.onClick = [this] { st.undo(); }; redoB.onClick = [this] { st.redo(); };
        saveB.onClick = [this] { saveProject (false); };
        exportB.onClick = [this] { exportDialog(); };
        winPlaylist.onClick = [this] { playlist.toFront (false); playlistFront(); };
        winRack.onClick = [this] { rackPanel.toggleVisible (defaultRect (0)); };
        winPiano.onClick = [this] { pianoPanel.toggleVisible (defaultRect (1)); };
        winMixer.onClick = [this] { mixerPanel.toggleVisible (defaultRect (2)); };
        winBrowser.onClick = [this] { browserPanel.toggleVisible (defaultRectForId ("browser")); };
        winPlugins.onClick = [this] { mixer.openScanner(); };
        winLoop.onClick = [this] { loopPanel.toggleVisible (defaultRect (3)); };
        winAssistant.onClick = [this] { assistantPanel.toggleVisible (defaultRect (4)); assistant.focusInput(); };
        winLogger.onClick = [this] { saveLogger(); };
        micB.onClick = [this] { st.engine.monitorInput = ! st.engine.monitorInput; if (st.notify) st.notify (st.engine.monitorInput ? "Input monitoring ON: you hear your mic through the armed track." : "Input monitoring OFF."); };
        tutorialsB.onClick = [this] { showTutorialMenu(); };
        settingsB.onClick = [this] { showAudioSettings(); };
        addAndMakeVisible (tempo); addAndMakeVisible (timeDisp); addAndMakeVisible (scope); addAndMakeVisible (cpu); addAndMakeVisible (patSong);
        patSong.onChange = [this] { repaint(); };

        addAndMakeVisible (masterVol); masterVol.setRange (0, 1.25); masterVol.setValue (0.8, dontSendNotification);
        masterVol.setSliderStyle (Slider::LinearHorizontal); masterVol.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        masterVol.onValueChange = [this] { st.edit ([this] (Project& p) { p.mixer[0]->volume = (float) masterVol.getValue(); }); };
        setHelp (masterVol, "Master volume");
        addAndMakeVisible (masterPitch); masterPitch.setRange (-12, 12, 1); masterPitch.setDoubleClickReturnValue (true, 0);
        masterPitch.onValueChange = [this] { st.engine.masterPitch = (float) masterPitch.getValue(); };
        setHelp (masterPitch, "Master pitch: transposes every instrument (semitones). Double-click to reset.");

        addAndMakeVisible (patternBox);
        patternBox.onChange = [this] { const int i = patternBox.getSelectedId() - 1; if (i >= 0) { st.engine.currentPattern = i; playlist.brush.kind = Clip::PatternClip; st.sendChangeMessage(); } };
        setHelp (patternBox, "The pattern you're editing in the Channel Rack and Piano Roll (and the one the Playlist places)");
        addAndMakeVisible (newPatB); newPatB.setComponentID ("newPattern");
        newPatB.onClick = [this] { newPattern(); };

        // ---- browser + workspace
        browser.onOpenProject = [this] (const File& f) { openFile (f); };
        browser.onAddSample = [this] (const File& f) { st.useSound (f); st.addChannel (AppState::makeSampler (f)); rackPanel.showAt (defaultRect (0)); };
        browser.onTemplate = [this] (const String& n) { newFromTemplate (n); };
        browser.onAddPlugin = [this] (const PluginDescription& d)
        {
            if (d.isInstrument) { rackPanel.showAt (defaultRect (0)); rack.addInstrument (d); return; }
            mixerPanel.showAt (defaultRect (2)); mixer.addToSelected (d);
        };
        browser.onAddSynth = [this] (int i) { st.addChannel (AppState::makeSynth (i)); rackPanel.showAt (defaultRect (0)); };
        browser.onSelectPattern = [this] (int i) { st.engine.currentPattern = i; st.sendChangeMessage(); rackPanel.showAt (defaultRect (0)); };
        addAndMakeVisible (workspace);
        workspace.addAndMakeVisible (playlist);
        playlist.onOpenPattern = [this] (int p) { st.engine.currentPattern = p; st.sendChangeMessage(); rackPanel.showAt (defaultRect (0)); };
        playlist.onImportAudio = [this] (const File& f, int t, double s) { importAudio (f, t, s); };
        playlist.onStateChanged = [this] { refreshTop(); };
        auto automate = [this] (AutoTarget t, const String& n, float v) { playlist.addAutomationClip (t, n, v); };
        rack.onOpenPianoRoll = [this] (int c) { st.selectChannel (c); piano.scrollToNotes(); pianoPanel.showAt (defaultRect (1)); };
        rack.onAutomate = automate;
        rack.onOpenInstrument = [this] (int c) { mixer.openInstrumentEditor (c); };
        rack.onOpenSampler = [this] (int c) { openSamplerWindow (c); };
        mixer.loadFLPreset = [] (AudioPluginInstance& pl, const File& f, String& err) { return fl::loadPluginPreset (pl, f, err); };
        mixer.onLoadFLInsertPreset = [this] (int t) 
        {
            chooser = std::make_unique<FileChooser> ("Load an FL Studio mixer preset onto this track", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Image-Line"), "*.fst");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, t] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) importFLPreset (fc.getResult(), t); });
        };
        mixer.onAutomate = automate;
        rack.setComponentID ("channelRack"); piano.setComponentID ("pianoRoll");
        // ---- windows: every panel is registered with the window manager (dock, tab, snap, minimise, presets...)
        {
            auto& wm = workspace.wm;
            const std::pair<FloatingPanel*, const char*> reg[] = { { &browserPanel, "browser" }, { &rackPanel, "rack" }, { &pianoPanel, "piano" }, { &mixerPanel, "mixer" },
                { &loopPanel, "loop" }, { &assistantPanel, "assistant" }, { &keysPanel, "keys" }, { &editPanel, "edit" }, { &livePanel, "live" }, { &padsPanel, "pads" }, { &samplerPanel, "sampler" }, { &voicePanel, "voice" } };
            for (auto& r : reg) wm.add (*r.first, r.second);
            wm.centre = &playlist;
            wm.defaultRectFor = [this] (const String& id) { return defaultRectForId (id); };
            wm.onChanged = [this] { menuItemsChanged(); winBrowser.repaint(); };
            wm.notify = [this] (const String& m) { if (st.notify) st.notify (m); };
            browserPanel.setContent (&browser);
            wm.dock (browserPanel, DockSide::Left);
            wm.setDockSize (DockSide::Left, 240);
            Component::SafePointer<MainComponent> self (this);
            samplerPanel.onClose = [self] { MessageManager::callAsync ([self] { if (self != nullptr && ! self->samplerPanel.isOpen()) { self->samplerPanel.setContent (nullptr); self->samplerEditor.reset(); } }); };
        }
        padsPanel.setContent (&pads);
        livePanel.setContent (&collabPanel);
        keysPanel.setContent (&keyboard);
        addAndMakeVisible (typingBar);
        typing.onNote = [this] (int pitch, bool on) { keyboard.showNote (pitch, on); };
        editPanel.setContent (&editor);
        playlist.onEditAudio = [this] (int a) { editor.open (a); editPanel.showAt (defaultRect (6)); };
        rackPanel.setContent (&rack); pianoPanel.setContent (&piano); mixerPanel.setContent (&mixer);
        loopPanel.setContent (&loopStarter); assistantPanel.setContent (&assistant);
        voicePanel.setContent (&voiceCloner);
        voiceCloner.onConverted = [this] (const File& vocal, const File& beat) { addVoiceResult (vocal, beat); };
        assistant.addPlugin = [this] (int t, const PluginDescription& d) { const int s = st.firstEmptySlot (t); if (s >= 0) mixer.loadPlugin (t, s, d, false); };
        assistant.rollLoop = [this] (const String& g) { loopPanel.showAt (defaultRect (3)); loopStarter.rollGenre (g); };
        assistant.organizeMixer = [this] { organizeMixer(); };
        assistant.addZoneTune = [this] (int t) { mixer.addZoneTuneTo (t); };

        // ---- overlays
        addChildComponent (tutorial);
        tutorial.onFinished = [this] { hint = {}; };
        addChildComponent (start);
        start.onTemplate = [this] (const String& n) { newFromTemplate (n); };
        start.onOpen = [this] { start.setVisible (false); openProject(); };
        start.onTutorial = [this] { newFromTemplate ("Empty", [this] { startLesson (0); }); };
        start.onLoopStarter = [this] { newFromTemplate ("Empty", [this] { loopPanel.showAt (defaultRect (3)); loopStarter.roll(); }); };
        start.onRecent = [this] (const File& f) { openFile (f); };
        start.onLiveSession = [this] { start.setVisible (false); livePanel.showAt (defaultRect (7)); };
        browser.onPresetFile = [this] (const File& f) { openPresetFile (f); };
        st.notify = [this] (const String& m) { hint = m; hintTime = Time::getMillisecondCounter(); repaint (hintArea()); };
        st.captureWorkspace = [this] { return workspace.wm.toXml()->toString (XmlElement::TextFormat().singleLine().withoutHeader()); };
        WindowMotion::enabled = st.windowAnimations;
        Desktop::getInstance().addGlobalMouseListener (this);

        // ---- audio
        st.deviceManager.initialise (2, 2, loadDeviceState().get(), true);
        st.deviceManager.addAudioCallback (&st.engine);
        if (st.deviceManager.getCurrentAudioDevice() == nullptr) st.engine.prepareOffline (44100.0, 512);
        st.addChangeListener (this);

        ProjectIO::applyTemplate (st, "Trap");
        start.setVisible (true);
        laf.setupColours();
        workspace.setBackground (st.bgImage);
        if (std::abs (st.uiScale - 1.0f) > 0.01f) Desktop::getInstance().setGlobalScaleFactor (st.uiScale);
        MessageManager::callAsync ([sp = Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->loadLayout ("auto", false); });
        // crash recovery: if last session didn't close cleanly and there's an autosave, offer it
        {
            const bool crashed = runningFlag().existsAsFile();
            runningFlag().replaceWithText ("running");
            if (crashed && autosaveFile().existsAsFile())
                MessageManager::callAsync ([this]
                {
                    AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Recover your work?",
                        "Zone Studios didn't close properly last time. Do you want to open the autosave from " + autosaveFile().getLastModificationTime().toString (true, true) + "?",
                        "Recover", "No thanks", nullptr, ModalCallbackFunction::create ([this] (int r) { if (r == 1) { const ScopedValueSetter<bool> svs (replaceConfirmed, true); openFile (autosaveFile()); st.dirty = true; } }));
                });
        }
        addKeyListener (this);
        addChildComponent (palette);
        addChildComponent (updateCard);
        updateCard.onSkip = [this] { st.skippedVersion = updateCard.release.version; st.saveSettings(); };
        if (JUCEApplicationBase::getInstance() != nullptr && st.checkUpdates) checkForUpdates (false);
        palette.source = [this] { return allCommands(); };
        palette.keyText = [this] (const CommandInfo& c) { return KeyMap::describe (keymap.keyFor (c.id, c.defaultKey)); };
        setWantsKeyboardFocus (true);
        setSize (1600, 980);
        startTimerHz (24);
        refreshTop();
    }

    ~MainComponent() override
    {
        runningFlag().deleteFile();
        saveLayout ("auto");
        st.saveSettings();
        Desktop::getInstance().removeGlobalMouseListener (this);
        saveDeviceState();
        mixer.closeAllEditors();
        st.deviceManager.removeAudioCallback (&st.engine);
        st.removeChangeListener (this);
        st.notify = nullptr;
        menuBar.setModel (nullptr);
        setLookAndFeel (nullptr);
        LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    std::function<void (const String&)> onTitleChanged;
    bool hasUnsavedChanges() const { return st.dirty; }
    void saveAndThen (std::function<void (bool)> then) { saveProject (false, std::move (then)); }

    // ------------------------------------------------------------ painting
    void paint (Graphics& g) override
    {
        // top bar with scale texture
        if (tok::coil) { paintCoilFrame (g); return; }
        if (tok::anaconda) { paintAnacondaBars (g); return; }
        auto top = getLocalBounds().removeFromTop (topH).toFloat();
        g.setColour (tok::surface2); g.fillRect (top);
        g.setColour (tok::surface1); g.fillRect (top.withTrimmedTop ((float) rowH));
        g.setColour (tok::border); g.drawHorizontalLine (topH - 1, 0, (float) getWidth());
        g.setColour (tok::border.withAlpha (0.6f)); g.drawHorizontalLine (rowH, 0, (float) getWidth());
        art::drawEmblem (g, Rectangle<float> (14, 7, 22, 22));
        art::drawLogo (g, Rectangle<float> (44, 4, 200, 28), true);
        // project name (row 2, left)
        g.setColour (tok::text); g.setFont (tok::font (tok::fsBody, true));
        g.drawText (st.project.name, 16, rowH + 6, 200, 18, Justification::centredLeft, true);
        g.setColour (st.dirty ? col::accent : tok::textFaint); g.setFont (tok::font (tok::fsCaption));
        g.drawText (st.dirty ? "Unsaved changes" : "Saved", 16, rowH + 24, 200, 14, Justification::centredLeft);
        // hint panel (like FL's hint bar)
        auto hr = hintArea().toFloat();
        g.setColour (tok::surface0); g.fillRoundedRectangle (hr, tok::radiusSm);
        g.setColour (tok::border); g.drawRoundedRectangle (hr.reduced (0.5f), tok::radiusSm, 1);
        const String text = platformText (hoverHelp.isNotEmpty() ? hoverHelp : (hint.isNotEmpty() ? hint : String ("Hover anything to see what it does.  Space = play   F5-F9 = windows   Cmd+` = next window")));
        g.setColour (hoverHelp.isNotEmpty() || hint.isNotEmpty() ? tok::text : tok::textFaint); g.setFont (tok::font (tok::fsSmall));
        g.drawFittedText (text, hr.reduced (8, 2).toNearestInt(), Justification::centredLeft, 2);
        // bottom status bar
        auto bot = getLocalBounds().removeFromBottom (botH);
        g.setColour (tok::surface2); g.fillRect (bot);
        g.setColour (tok::border); g.drawHorizontalLine (bot.getY(), 0, (float) getWidth());
        g.setColour (tok::textFaint); g.setFont (tok::font (tok::fsCaption));
        const String ws = currentWorkspace.isNotEmpty() ? "Workspace: " + currentWorkspace : String ("Workspace: custom");
        g.drawText (ws + "     " + String (st.engine.getSampleRate() / 1000.0, 1) + " kHz  |  " + String (st.engine.getBlockSize()) + " samples", bot.reduced (12, 0), Justification::centredLeft);
        g.drawText ("Zone Studios", bot.reduced (12, 0), Justification::centredRight);
        // metronome / monitoring state
        metroB.setToggleState (st.engine.metronome, dontSendNotification);
        micB.setToggleState (st.engine.monitorInput, dontSendNotification);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        updateCard.setBounds (getWidth() - 416, (tok::coil ? coilTop : topH) + 6, 408, 246);
        if (tok::coil) { layoutCoil (r); return; }
        auto top = r.removeFromTop (topH);
        auto row1 = top.removeFromTop (rowH).withTrimmedLeft (tok::anaconda ? 296 : 236).withTrimmedRight (tok::anaconda ? 130 : 16);
        int menuW = 4; for (auto& n : getMenuBarNames()) menuW += laf.getMenuBarItemWidth (menuBar, 0, n);   // fits every menu (the snake look uses wider caps)
        menuBar.setBounds (row1.removeFromLeft (menuW).reduced (0, 6));
        row1.removeFromLeft (8);
        patSong.setBounds (row1.removeFromLeft (44).reduced (0, 3));
        row1.removeFromLeft (6);
        for (auto* b : { &playB, &stopB, &recB }) { b->setBounds (row1.removeFromLeft (30).reduced (0, 4)); row1.removeFromLeft (3); }
        row1.removeFromLeft (8);
        tempo.setBounds (row1.removeFromLeft (98).reduced (0, 5));
        row1.removeFromLeft (8);
        timeDisp.setBounds (row1.removeFromLeft (170));
        row1.removeFromLeft (8);
        scope.setBounds (row1.removeFromLeft (120).reduced (0, 5));
        row1.removeFromLeft (8);
        cpu.setBounds (row1.removeFromLeft (140).reduced (0, 4));

        auto row2 = top.withTrimmedLeft (296).withTrimmedRight (8);
        masterVol.setBounds (row2.removeFromLeft (90).reduced (0, 8)); row2.removeFromLeft (4);
        masterPitch.setBounds (row2.removeFromLeft (30).reduced (0, 3)); row2.removeFromLeft (10);
        for (auto* b : { &metroB, &micB, &undoB, &redoB, &saveB, &exportB }) { b->setBounds (row2.removeFromLeft (32).reduced (1, 4)); }
        row2.removeFromLeft (10);
        typingBar.setBounds (row2.removeFromLeft (200).reduced (0, 4));
        row2.removeFromLeft (10);
        patternBox.setBounds (row2.removeFromLeft (170).reduced (0, 6)); newPatB.setBounds (row2.removeFromLeft (28).reduced (2, 7));
        row2.removeFromLeft (10);
        {
            const int bw = jlimit (24, 34, (row2.getWidth() - 40) / 12);     // the window buttons shrink a little on small screens
            for (auto* b : { &winPlaylist, &winRack, &winPiano, &winMixer, &winBrowser, &winPlugins, &winLoop, &winAssistant, &winLogger, &winLive, &tutorialsB, &settingsB })
                b->setBounds (row2.removeFromLeft (bw).reduced (1, 3));
        }
        if (collab.inSession()) { row2.removeFromLeft (6); peopleDots.setBounds (row2.removeFromLeft (jmin (200, 19 * (int) collab.people.size() + 46))); }
        else peopleDots.setBounds ({});
        hintX = row2.getX() + 10;

        r.removeFromBottom (botH);
        workspace.setBounds (r);
        tutorial.setBounds (getLocalBounds());
        start.setBounds (getLocalBounds());
    }

    // ------------------------------------------------------------ MenuBarModel
    StringArray getMenuBarNames() override { return { "FILE", "EDIT", "ADD", "PATTERNS", "VIEW", "WINDOW", "OPTIONS", "TOOLS", "HELP" }; }
    PopupMenu getMenuForIndex (int, const String& name) override
    {
        PopupMenu m;
        auto item = [&] (int id, const String& text, const String& key = {}, bool enabled = true, bool ticked = false)
        {
            ignoreUnused (key);         // shortcuts come from the key map (users can change them)
            PopupMenu::Item it (text); it.itemID = id; it.isEnabled = enabled; it.isTicked = ticked;
            it.shortcutKeyDescription = KeyMap::describe (keymap.keyFor ("menu:" + String (id), defaultMenuKey (id)));
            m.addItem (it);
        };
        if (name == "FILE")
        {
            PopupMenu tm; for (auto t : { "Trap", "Drill", "Underground", "Pop", "R&B", "Empty" }) tm.addItem (100 + StringArray { "Trap", "Drill", "Underground", "Pop", "R&B", "Empty" }.indexOf (t), t);
            userTemplates = Presets::templates();
            if (! userTemplates.isEmpty()) tm.addSeparator();
            for (int i = 0; i < jmin (80, userTemplates.size()); ++i) tm.addItem (120 + i, userTemplates[i].getFileNameWithoutExtension() + "  (mine)");
            m.addSubMenu ("New from template", tm);
            item (1, "Open...", "Cmd+O");
            PopupMenu rm; for (int i = 0; i < st.recentFiles.size(); ++i) rm.addItem (200 + i, File (st.recentFiles[i]).getFileNameWithoutExtension());
            m.addSubMenu ("Open recent", rm, ! st.recentFiles.isEmpty());
            item (2, "Save", "Cmd+S"); item (3, "Save as...", "Shift+Cmd+S");
            item (17, "Save as template...");
            m.addSeparator();
            item (4, "Export song / stems...", "Cmd+E");
            item (5, "Import audio file...");
            item (9000, "Import FL Studio project (.flp)...");
            item (9001, "Load FL Studio preset (.fst) - channel or mixer insert...");
            m.addSeparator();
            item (6, "Show backups folder"); item (7, "Show recordings folder");
            m.addSeparator();
            item (8, "Project info (title, artist, notes)...");
            item (9, "Collect all samples into the project folder");
            item (18, "Export project as a zip (with all samples)...");
            item (19, "Export whole song as MIDI...");
        }
        else if (name == "EDIT")
        {
            item (10, "Undo", "Cmd+Z", st.canUndo()); item (11, "Redo", "Shift+Cmd+Z", st.canRedo());
        }
        else if (name == "ADD")
        {
            PopupMenu dm; for (int k = 0; k < (int) DrumKind::NumKinds; ++k) dm.addItem (300 + k, drumName ((DrumKind) k));
            PopupMenu sm; for (int i = 0; i < (int) synthPresets().size(); ++i) sm.addItem (320 + i, synthPresets()[(size_t) i].name);
            m.addSubMenu ("Drum", dm); m.addSubMenu ("Synth", sm);
            item (12, "Sample from a file...");
            m.addSeparator();
            item (13, "Automation clip: master volume"); item (14, "Automation clip: tempo");
            item (15, "Automation clip: selected mixer track volume"); item (16, "Automation clip: selected channel brightness");
            PopupMenu pm;
            for (int t = 0; t < kNumMixerTracks; ++t)
                for (int s = 0; s < kSlotsPerTrack; ++s)
                    if (auto* pl = st.project.mixer[(size_t) t]->slots[(size_t) s].get())
                    {
                        PopupMenu params; auto ps = pl->getParameters();
                        for (int k = 0; k < jmin (40, ps.size()); ++k) params.addItem (10000 + t * 1000 + s * 100 + k, ps[k]->getName (40));
                        pm.addSubMenu ((t == 0 ? String ("Master") : "Insert " + String (t)) + ": " + pl->getName(), params);
                    }
            m.addSubMenu ("Automation clip: plugin parameter", pm, pm.getNumItems() > 0);
        }
        else if (name == "PATTERNS")
        {
            item (20, "New pattern", "F4"); item (21, "Clone pattern"); item (22, "Rename pattern..."); item (23, "Delete pattern", {}, st.project.patterns.size() > 1);
            m.addSeparator();
            for (int i = 0; i < (int) st.project.patterns.size(); ++i) item (400 + i, st.project.patterns[(size_t) i].name, {}, true, i == st.engine.currentPattern.load());
        }
        else if (name == "VIEW")
        {
            item (30, "Playlist", "F5"); item (31, "Channel Rack", "F6"); item (32, "Piano Roll", "F7"); item (33, "Mixer", "F9");
            item (34, "Browser", "Alt+F8", true, browserPanel.isOpen()); item (35, "Loop Starter"); item (36, "Zone Assistant");
            item (38, "Piano keyboard (play with mouse or computer keys)", "F3");
            item (29, "Drum pads (play and record drums)", "F2");
            item (39, "Live Session (make music together online)", {}, true, collab.inSession());
            m.addSeparator();
            item (1780, "Follow the playhead while playing", {}, true, st.followPlayback);
            item (1781, "Fit the whole song in the Playlist", "Cmd+0");
            item (1782, "Jump to the playhead", "Home");
            item (1783, "Fit the notes in the Piano Roll", "Shift+Cmd+0");
            m.addSeparator(); item (37, "Reset window layout");
        }
        else if (name == "WINDOW")
        {
            auto& wm = workspace.wm;
            for (int i = 0; i < (int) wm.all().size(); ++i)
            {
                auto* p = wm.all()[(size_t) i];
                String state = p->isPoppedOut() ? "   (own window)" : p->isMinimised() ? "   (minimised)" : p->isDocked() ? "   (docked " + dockName (p->getDock()) + ")" : String();
                item (1700 + i, p->title + (p->isOpen() ? state : String()), {}, true, p->isOpen());
            }
            m.addSeparator();
            item (1730, "Next window", "Cmd+`"); item (1731, "Previous window", "Shift+Cmd+`");
            auto* f = frontPanel();
            m.addSeparator();
            m.addSectionHeader (f != nullptr ? "Front window: " + f->title : "Front window");
            item (1732, "Minimise", {}, f != nullptr); item (1733, f != nullptr && f->isMaximised() ? "Restore size" : "Maximise", {}, f != nullptr);
            item (1735, "Always on top", {}, f != nullptr && ! f->isDocked(), f != nullptr && f->isPinned());
            PopupMenu d;
            d.addItem (1740, "Float", f != nullptr, f != nullptr && ! f->isDocked());
            for (int s = 1; s <= 4; ++s) d.addItem (1740 + s, "Dock " + dockName ((DockSide) s), f != nullptr, f != nullptr && (int) f->getDock() == s);
            m.addSubMenu ("Dock", d, f != nullptr);
            item (1736, f != nullptr && f->isPoppedOut() ? "Put back in the main window" : "Pop out to its own window (move it to another screen)", {}, f != nullptr && Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr);
            item (1734, "Close", {}, f != nullptr);
            item (1745, "Restore all minimised windows", {}, wm.trayShowing());
            m.addSeparator();
            PopupMenu w;
            const auto built = WindowManager::builtInPresets();
            for (int i = 0; i < built.size(); ++i) { PopupMenu::Item it (built[i]); it.itemID = 1500 + i; it.isTicked = currentWorkspace == built[i]; w.addItem (it); }
            const auto customs = customWorkspaceNames();
            if (! customs.isEmpty()) { w.addSeparator(); for (int i = 0; i < customs.size() && i < 20; ++i) w.addItem (1520 + i, customs[i], true, currentWorkspace == customs[i]); }
            w.addSeparator();
            w.addItem (1550, "Save current layout as a workspace...");
            w.addItem (1551, "Import a workspace file...");
            if (! customs.isEmpty())
            {
                PopupMenu rn, du, de, ex;
                for (int i = 0; i < customs.size() && i < 20; ++i) { rn.addItem (1560 + i, customs[i]); du.addItem (1580 + i, customs[i]); de.addItem (1600 + i, customs[i]); ex.addItem (1620 + i, customs[i]); }
                w.addSubMenu ("Rename", rn); w.addSubMenu ("Duplicate", du); w.addSubMenu ("Export", ex); w.addSubMenu ("Delete", de);
            }
            m.addSubMenu ("Workspace", w);
            m.addSeparator();
            item (1750, "Window animations", {}, ! st.reduceMotion, st.windowAnimations && ! st.reduceMotion);
            item (1752, "Open projects with their own window layout", {}, true, st.projectLayouts);
        }
        else if (name == "OPTIONS")
        {
            item (40, "Audio settings (input / output)...");
            PopupMenu bits; bits.addItem (41, "16-bit", true, st.recordBits == 16); bits.addItem (42, "24-bit", true, st.recordBits == 24); bits.addItem (43, "32-bit float", true, st.recordBits == 32);
            m.addSubMenu ("Recording format", bits);
            item (44, "Metronome", {}, true, st.engine.metronome); item (45, "Hear mic while recording (monitoring)", {}, true, st.engine.monitorInput);
            PopupMenu ci; ci.addItem (800, "Off", true, st.countInBars == 0); ci.addItem (801, "1 bar", true, st.countInBars == 1); ci.addItem (802, "2 bars", true, st.countInBars == 2);
            m.addSubMenu ("Count-in before recording", ci);
            PopupMenu mv; for (int v : { 25, 50, 75, 100, 150 }) mv.addItem (810 + v, String (v) + "%", true, std::abs (st.metroVol * 100 - v) < 1);
            m.addSubMenu ("Metronome volume", mv);
            m.addSeparator();
            PopupMenu th; for (int i = 0; i < (int) col::themes().size(); ++i) th.addItem (1000 + i, col::themes()[(size_t) i].name, true, st.theme == i);
            PopupMenu lk;
            lk.addItem (1762, "Coil (petrol, bone and coral)", true, st.look == tok::CoilLook);
            lk.addItem (1760, "Anaconda (snake textures, red)", true, st.look == tok::AnacondaLook);
            lk.addItem (1761, "Studio (clean charcoal)", true, st.look == tok::StudioLook);
            m.addSubMenu ("Look", lk);
            m.addSubMenu ("Colour theme", th);
            PopupMenu sc; for (int v : { 75, 85, 100, 115, 125, 150 }) sc.addItem (1100 + v, String (v) + "%", true, std::abs (st.uiScale * 100 - v) < 1);
            m.addSubMenu ("Interface size", sc);
            PopupMenu bg; bg.addItem (1300, "Choose an image..."); bg.addItem (1301, "Use the serpent artwork", st.bgImage.isNotEmpty());
            m.addSubMenu ("Background", bg);
            PopupMenu lay;
            for (int i = 1; i <= 3; ++i) { lay.addItem (1400 + i, "Save layout " + String (i)); }
            lay.addSeparator();
            for (int i = 1; i <= 3; ++i) lay.addItem (1410 + i, "Load layout " + String (i), st.layouts->getChildByName ("L" + String (i)) != nullptr);
            m.addSubMenu ("Window layouts", lay);
            item (46, "Record MIDI keyboard notes", {}, true, st.engine.midiRecord);
            item (57, "Smooth scrolling and zooming", {}, ! st.reduceMotion, st.smoothScroll && ! st.reduceMotion);
            item (1751, "Reduce motion (no animations)", {}, true, st.reduceMotion);
            m.addSeparator();
            item (1770, "Typing keyboard to piano", "Cmd+T", true, st.typingKeyboard);
            item (1771, "Typing keyboard: keep notes in the song's key", {}, true, st.typingSnapToScale);
            m.addSeparator();
            item (47, "Plugin manager (scan plugins)..."); item (48, "Find ZoneTune");
            PopupMenu links;
            for (int i = 0; i < (int) st.project.midiLinks.size(); ++i) links.addItem (700 + i, "CC " + String (st.project.midiLinks[(size_t) i].cc) + "  ->  " + st.project.midiLinks[(size_t) i].name + "   (click to remove)");
            if (! st.project.midiLinks.empty()) { links.addSeparator(); links.addItem (49, "Remove all MIDI links"); }
            m.addSubMenu ("MIDI controller links", links, ! st.project.midiLinks.empty());
        }
        else if (name == "TOOLS")
        {
            item (50, "Audio Logger: save the last 60 seconds", "Cmd+L"); item (51, "Loop Starter"); item (52, "Zone Assistant", "Cmd+K");
            item (53, "Organize mixer (one named insert per sound)"); item (54, "Arm vocals + add ZoneTune");
            m.addSeparator();
            item (55, "Remix a song (import, find BPM, split into rough stems)...");
            item (56, "Open an audio file in Zone Edit...");
            m.addSeparator();
            item (58, "Voice Cloner: sing any song in a voice you train...");
        }
        else if (name == "HELP")
        {
            PopupMenu tm; auto ls = makeLessons();
            for (int i = 0; i < (int) ls.size(); ++i) tm.addItem (600 + i, String (i + 1) + ". " + ls[(size_t) i].name);
            m.addSubMenu ("Tutorials", tm);
            item (62, "Search all commands..."); item (60, "Keyboard shortcuts (customize)..."); item (61, "About Zone Studios");
            m.addSeparator(); item (63, "Check for a new version now"); item (64, "Tell me when there's a new version", {}, true, st.checkUpdates);
        }
        return m;
    }
    void menuItemSelected (int id, int) override
    {
        if (id >= 100 && id < 106) newFromTemplate (StringArray { "Trap", "Drill", "Underground", "Pop", "R&B", "Empty" }[id - 100]);
        else if (id >= 120 && id < 200 && isPositiveAndBelow (id - 120, userTemplates.size())) newFromTemplate ("file:" + userTemplates[id - 120].getFullPathName());
        else if (id >= 200 && id < 220 && isPositiveAndBelow (id - 200, st.recentFiles.size())) openFile (File (st.recentFiles[id - 200]));
        else if (id >= 300 && id < 300 + (int) DrumKind::NumKinds) { st.addChannel (AppState::makeDrum ((DrumKind) (id - 300))); rackPanel.showAt (defaultRect (0)); }
        else if (id >= 320 && id < 320 + (int) synthPresets().size()) { st.addChannel (AppState::makeSynth (id - 320)); rackPanel.showAt (defaultRect (0)); }
        else if (id >= 400 && id < 600) { st.engine.currentPattern = id - 400; st.sendChangeMessage(); }
        else if (id >= 1500 && id < 1700) workspaceAction (id);
        else if (id >= 1700 && id < 1720 && isPositiveAndBelow (id - 1700, (int) workspace.wm.all().size()))
        {
            auto* p = workspace.wm.all()[(size_t) (id - 1700)];
            if (p == &samplerPanel && samplerEditor == nullptr) { if (st.notify) st.notify ("Click a sample channel's name in the Channel Rack to open its Sampler."); return; }
            p->toggleVisible (defaultRectForId (p->id));
        }
        else if (id >= 1740 && id <= 1744) { if (auto* f = frontPanel()) { if (id == 1740) workspace.wm.floatPanel (*f, f->floatingBounds().isEmpty() ? defaultRectForId (f->id) : f->floatingBounds()); else workspace.wm.dock (*f, (DockSide) (id - 1740)); } }
        else if (id >= 600 && id < 700) startLesson (id - 600);
        else if (id >= 800 && id <= 802) { st.countInBars = id - 800; st.saveSettings(); }
        else if (id >= 810 && id <= 960) { st.metroVol = (id - 810) / 100.0f; st.engine.metroVolume = st.metroVol; st.saveSettings(); }
        else if (id >= 1000 && id < 1100) { st.theme = id - 1000; col::applyTheme (st.theme); laf.setupColours(); sendLookAndFeelChange(); repaintAll (this); st.saveSettings(); }
        else if (id >= 1100 && id < 1300) { st.uiScale = (id - 1100) / 100.0f; Desktop::getInstance().setGlobalScaleFactor (st.uiScale); st.saveSettings(); }
        else if (id == 1300)
        {
            chooser = std::make_unique<FileChooser> ("Choose a background image", File::getSpecialLocation (File::userPicturesDirectory), "*.png;*.jpg;*.jpeg");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
            { if (fc.getResult().existsAsFile()) { st.bgImage = fc.getResult().getFullPathName(); workspace.setBackground (st.bgImage); st.saveSettings(); } });
        }
        else if (id == 1301) { st.bgImage = {}; workspace.setBackground ({}); st.saveSettings(); }
        else if (id > 1400 && id <= 1403) { saveLayout ("L" + String (id - 1400)); if (st.notify) st.notify ("Window layout " + String (id - 1400) + " saved."); }
        else if (id > 1410 && id <= 1413) loadLayout ("L" + String (id - 1410), true);
        else if (id >= 700 && id < 800) { const int k = id - 700; st.edit ([k] (Project& p) { if (isPositiveAndBelow (k, (int) p.midiLinks.size())) p.midiLinks.erase (p.midiLinks.begin() + k); }); }
        else if (id >= 10000)
        {
            const int t = (id - 10000) / 1000, s = ((id - 10000) % 1000) / 100, k = (id - 10000) % 100;
            if (auto* pl = st.project.mixer[(size_t) t]->slots[(size_t) s].get())
            {
                AutoTarget tg; tg.kind = AutoTarget::PluginParam; tg.index = t; tg.slot = s; tg.param = k;
                playlist.addAutomationClip (tg, pl->getName() + " " + pl->getParameters()[k]->getName (24), pl->getParameters()[k]->getValue());
            }
        }
        switch (id)
        {
            case 1: openProject(); break;
            case 2: saveProject (false); break;
            case 3: saveProject (true); break;
            case 4: exportDialog(); break;
            case 5: importDialog(); break;
            case 6: AppState::backupDir().revealToUser(); break;
            case 8: projectInfo(); break;
            case 9: collectSamples(); break;
            case 18: zipProject(); break;
            case 17: saveAsTemplate(); break;
            case 9000:
                chooser = std::make_unique<FileChooser> ("Import an FL Studio project", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Image-Line"), "*.flp");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) importFLProject (fc.getResult()); });
                break;
            case 9001:
                chooser = std::make_unique<FileChooser> ("Load an FL Studio preset", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Image-Line"), "*.fst");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) importFLPreset (fc.getResult(), st.selectedMixer); });
                break;
            case 19: exportSongMidi(); break;
            case 7: AppState::recordedDir().revealToUser(); break;
            case 10: st.undo(); break;
            case 11: st.redo(); break;
            case 12:
                chooser = std::make_unique<FileChooser> ("Choose a sample", Packs::root(), "*.wav;*.aif;*.aiff;*.mp3;*.flac");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) st.addChannel (AppState::makeSampler (fc.getResult())); });
                break;
            case 13: { AutoTarget t; t.kind = AutoTarget::MixerVolume; t.index = 0; playlist.addAutomationClip (t, "Master Volume", st.project.mixer[0]->volume / 1.25f); break; }
            case 14: { AutoTarget t; t.kind = AutoTarget::Tempo; playlist.addAutomationClip (t, "Tempo", (float) ((st.project.bpm - 60.0) / 140.0)); break; }
            case 15: { AutoTarget t; t.kind = AutoTarget::MixerVolume; t.index = st.selectedMixer; playlist.addAutomationClip (t, st.project.mixer[(size_t) st.selectedMixer]->name + " Volume", st.project.mixer[(size_t) st.selectedMixer]->volume / 1.25f); break; }
            case 16:
                if (isPositiveAndBelow (st.selectedChannel, (int) st.project.channels.size()))
                { AutoTarget t; t.kind = AutoTarget::SynthCutoff; t.index = st.selectedChannel; auto& c = st.project.channels[(size_t) st.selectedChannel];
                  playlist.addAutomationClip (t, c.name + " Brightness", (float) (std::log (c.synth.cutoff / 40.0) / std::log (500.0))); }
                break;
            case 20: newPattern(); break;
            case 21: st.edit ([this] (Project& p) { auto np = st.currentPattern(); np.name << " (clone)"; p.patterns.push_back (np); }); st.engine.currentPattern = (int) st.project.patterns.size() - 1; st.sendChangeMessage(); break;
            case 22: renamePattern(); break;
            case 23: deletePattern(); break;
            case 30: playlist.toFront (false); break;
            case 31: rackPanel.showAt (defaultRect (0)); break;
            case 32: pianoPanel.showAt (defaultRect (1)); break;
            case 33: mixerPanel.showAt (defaultRect (2)); break;
            case 34: browserPanel.toggleVisible (defaultRectForId ("browser")); break;
            case 35: loopPanel.showAt (defaultRect (3)); break;
            case 36: assistantPanel.showAt (defaultRect (4)); assistant.focusInput(); break;
            case 37: workspace.wm.applyPreset ("Production"); if (st.notify) st.notify ("Window layout reset (Production workspace)."); break;
            case 38: keysPanel.showAt (defaultRect (5)); keyboard.focusKeys(); break;
            case 29: padsPanel.showAt (defaultRect (8)); pads.grabKeyboardFocus(); break;
            case 39: livePanel.showAt (defaultRect (7)); break;
            case 49: st.edit ([] (Project& p) { p.midiLinks.clear(); }); break;
            case 40: showAudioSettings(); break;
            case 41: st.recordBits = 16; st.saveSettings(); break;
            case 42: st.recordBits = 24; st.saveSettings(); break;
            case 43: st.recordBits = 32; st.saveSettings(); break;
            case 44: st.engine.metronome = ! st.engine.metronome; break;
            case 45: st.engine.monitorInput = ! st.engine.monitorInput; break;
            case 46: st.engine.midiRecord = ! st.engine.midiRecord; break;
            case 57: st.smoothScroll = ! st.smoothScroll; Glide::enabled = st.smoothScroll && ! st.reduceMotion; st.saveSettings(); break;
            case 1730: workspace.wm.cycle (1); break;
            case 1731: workspace.wm.cycle (-1); break;
            case 1732: if (auto* f = frontPanel()) f->minimise(); break;
            case 1733: if (auto* f = frontPanel()) f->toggleMaximise(); break;
            case 1734: if (auto* f = frontPanel()) f->requestClose(); break;
            case 1735: if (auto* f = frontPanel()) f->setPinned (! f->isPinned()); break;
            case 1736: if (auto* f = frontPanel()) { if (f->isPoppedOut()) f->popIn(); else f->popOut(); } break;
            case 1745: for (auto* p : workspace.wm.all()) if (p->isMinimised()) p->restore(); break;
            case 1750: st.windowAnimations = ! st.windowAnimations; WindowMotion::enabled = st.windowAnimations; st.saveSettings(); break;
            case 1751: st.reduceMotion = ! st.reduceMotion; tok::reducedMotion = st.reduceMotion; Glide::enabled = st.smoothScroll && ! st.reduceMotion; st.saveSettings(); break;
            case 1760: setLook (tok::AnacondaLook); break;
            case 1761: setLook (tok::StudioLook); break;
            case 1762: setLook (tok::CoilLook); break;
            case 1780: st.followPlayback = ! st.followPlayback; st.saveSettings(); break;
            case 1781: playlist.fitSong(); break;
            case 1782: playlist.jumpToPlayhead(); piano.scrollToPlayhead(); break;
            case 1783: piano.fitNotes(); break;
            case 1770: typing.setEnabled (! st.typingKeyboard); break;
            case 1771: st.typingSnapToScale = ! st.typingSnapToScale; st.saveSettings(); break;
            case 1752: st.projectLayouts = ! st.projectLayouts; st.saveSettings(); break;
            case 47: mixer.openScanner(); break;
            case 48: mixer.findZoneTune ([this] { if (st.notify) st.notify ("ZoneTune found - it's in every mixer slot menu now."); }); break;
            case 50: saveLogger(); break;
            case 51: loopPanel.showAt (defaultRect (3)); break;
            case 52: assistantPanel.showAt (defaultRect (4)); assistant.focusInput(); break;
            case 53: organizeMixer(); break;
            case 54: st.engine.armedTrack = 2; st.selectedMixer = 2; mixerPanel.showAt (defaultRect (2)); mixer.addZoneTuneTo (2); break;
            case 55: remixSong(); break;
            case 58: voicePanel.showAt (defaultRectForId ("voice")); voiceCloner.refresh(); break;
            case 56:
                chooser = std::make_unique<FileChooser> ("Open audio in Zone Edit", File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
                {
                    if (! fc.getResult().existsAsFile()) return;
                    int t = 0; for (auto& c : st.project.clips) t = jmax (t, c.track + 1);
                    importAudio (fc.getResult(), jmin (t, kNumPlaylistTracks - 1), 0);
                    editor.open ((int) st.project.assets.size() - 1); editPanel.showAt (defaultRect (6));
                });
                break;
            case 60: showShortcuts(); break;
            case 62: openPalette(); break;
            case 63: checkForUpdates (true); break;
            case 64: st.checkUpdates = ! st.checkUpdates; st.saveSettings(); break;
            case 61: messageBox (MessageBoxIconType::InfoIcon, "Zone Studios " + appVersion(), "Your own DAW. Beats, melodies, vocals with ZoneTune, mixing and tutorials.\nAll sounds in the Zone Starter Kit are generated by Zone Studios and are yours to use."); break;
            default: break;
        }
        refreshTop();
    }

    // ------------------------------------------------------------ keys
    bool keyStateChanged (bool down, Component* c) override { typing.keyStateChanged (down, c); return false; }
    bool keyPressed (const KeyPress& k, Component* c) override
    {
        if (dynamic_cast<TextEditor*> (getCurrentlyFocusedComponent()) != nullptr) return false;
        if (typing.keyPressed (k, c)) return true;           // typing keyboard first (when it's on)
        if (runShortcut (k)) return true;
        return false;
    }
    // ------------------------------------------------------------ commands + shortcuts
    // default shortcut of a menu item ("command" = Cmd on Mac, Ctrl on Windows)
    static KeyPress defaultMenuKey (int id)
    {
        const auto cmd = ModifierKeys::commandModifier, shift = ModifierKeys::shiftModifier;
        switch (id)
        {
            case 1:  return KeyPress ('o', cmd, 0);
            case 2:  return KeyPress ('s', cmd, 0);
            case 3:  return KeyPress ('s', cmd | shift, 0);
            case 4:  return KeyPress ('e', cmd, 0);
            case 10: return KeyPress ('z', cmd, 0);
            case 11: return KeyPress ('z', cmd | shift, 0);
            case 20: return KeyPress (KeyPress::F4Key);
            case 29: return KeyPress (KeyPress::F2Key);
            case 30: return KeyPress (KeyPress::F5Key);
            case 31: return KeyPress (KeyPress::F6Key);
            case 32: return KeyPress (KeyPress::F7Key);
            case 33: return KeyPress (KeyPress::F9Key);
            case 34: return KeyPress (KeyPress::F8Key);
            case 38: return KeyPress (KeyPress::F3Key);
            case 50: return KeyPress ('l', cmd, 0);
            case 52: return KeyPress ('k', cmd, 0);
            case 62: return KeyPress ('/', cmd, 0);
            case 1730: return KeyPress ('`', cmd, 0);
            case 1770: return KeyPress ('t', cmd, 0);
            case 1781: return KeyPress ('0', cmd, 0);
            case 1782: return KeyPress (KeyPress::homeKey);
            case 1783: return KeyPress ('0', cmd | shift, 0);
            case 1731: return KeyPress ('`', cmd | shift, 0);
            default: return {};
        }
    }
    // menu items whose meaning changes (recent files, patterns, MIDI links...) can be searched but not given a key
    static bool bindableMenuId (int id)
    {
        return ! ((id >= 120 && id < 220) || (id >= 400 && id < 600) || (id >= 700 && id < 800) || (id >= 1520 && id < 1700) || id >= 10000);
    }
    struct Action { String id, name, path; KeyPress key; std::function<void()> run; };
    std::vector<Action> actions()
    {
        return {
            { "act:play", "Play / stop", "TRANSPORT", KeyPress (KeyPress::spaceKey), [this] { st.engine.togglePlay(); } },
            { "act:record", "Record", "TRANSPORT", KeyPress ('r'), [this] { toggleRecord(); } },
            { "act:songmode", "Switch pattern / song mode", "TRANSPORT", KeyPress ('l'), [this] { st.engine.songMode = ! st.engine.songMode; st.engine.rewind(); refreshTop(); } },
            { "act:stop", "Stop and go back to the start", "TRANSPORT", {}, [this] { stopTransport(); } },
            { "act:metronome", "Metronome on / off", "TRANSPORT", {}, [this] { st.engine.metronome = ! st.engine.metronome; } },
        };
    }
    // every command: the transport actions plus every item in every menu (walked live, so nothing is ever missing)
    std::vector<CommandInfo> allCommands()
    {
        std::vector<CommandInfo> out;
        for (auto& a : actions()) { CommandInfo c; c.id = a.id; c.name = a.name; c.path = a.path; c.defaultKey = a.key; c.run = a.run; out.push_back (c); }
        for (auto& fx : zoneFXList())
        {
            CommandInfo c; c.id = "act:fx:" + String (fx.id); c.name = "Add " + String (fx.name) + " to the selected mixer track"; c.path = "MIXER > " + String (fx.blurb);
            c.run = [this, id = String (fx.id)] { mixerPanel.showAt (defaultRect (2)); mixer.addToSelected (zoneFXDescription (id)); };
            out.push_back (c);
        }
        const auto names = getMenuBarNames();
        std::set<int> seen;
        std::function<void (const PopupMenu&, const String&)> walk = [&] (const PopupMenu& m, const String& path)
        {
            for (PopupMenu::MenuItemIterator it (m); it.next();)
            {
                auto& item = it.getItem();
                if (item.subMenu != nullptr) { walk (*item.subMenu, path + " > " + item.text); continue; }
                if (item.itemID == 0 || item.isSectionHeader || item.text.isEmpty() || ! seen.insert (item.itemID).second) continue;
                CommandInfo c; c.id = "menu:" + String (item.itemID); c.name = item.text; c.path = path;
                c.defaultKey = defaultMenuKey (item.itemID); c.enabled = item.isEnabled; c.bindable = bindableMenuId (item.itemID);
                c.run = [this, id = item.itemID] { menuItemSelected (id, 0); };
                out.push_back (c);
            }
        };
        for (int i = 0; i < names.size(); ++i) walk (getMenuForIndex (i, names[i]), names[i]);
        return out;
    }
    // run the command bound to this key (keys are looked up in the key map; defaults where the user changed nothing)
    bool runShortcut (const KeyPress& k)
    {
        for (auto& a : actions())
            if (keymap.keyFor (a.id, a.key) == k) { a.run(); return true; }
        for (int id : shortcutMenuIds())
            if (keymap.keyFor ("menu:" + String (id), defaultMenuKey (id)) == k) { menuItemSelected (id, 0); return true; }
        for (auto& fx : zoneFXList())
            if (const String id = "act:fx:" + String (fx.id); keymap.isCustom (id) && keymap.keyFor (id, {}) == k)
            { mixerPanel.showAt (defaultRect (2)); mixer.addToSelected (zoneFXDescription (fx.id)); return true; }
        return false;
    }
    // menu ids that have (or can have) a key; refreshed when the key map changes
    const std::vector<int>& shortcutMenuIds()
    {
        if (shortcutIdsVersion != keymap.version || shortcutIds.empty())
        {
            shortcutIds.clear();
            for (int id = 1; id < 2000; ++id) if (bindableMenuId (id) && (defaultMenuKey (id).isValid() || keymap.isCustom ("menu:" + String (id)))) shortcutIds.push_back (id);
            shortcutIdsVersion = keymap.version;
        }
        return shortcutIds;
    }
    void openPalette()
    {
        auto w = jmin (680, getWidth() - 80);
        palette.setBounds ((getWidth() - w) / 2, 90, w, jmin (460, getHeight() - 140));
        palette.open();
    }

    // hover help (global mouse listener)
    void mouseMove (const MouseEvent& e) override { hovered = e.eventComponent; }
    void mouseDown (const MouseEvent& e) override
    {
        // a click anywhere outside the command search closes it
        if (palette.isVisible() && ! palette.getScreenBounds().contains (e.getScreenPosition())) palette.close();
    }

private:
    // ------------------------------------------------------------ layout helpers
    static constexpr int topH = 92, rowH = 46, botH = 20;
    // Coil: a strip along the top, the spine of tools down the left, the console along the bottom
    static constexpr int coilTop = 40, coilSpine = 58, coilConsole = 70;
    Rectangle<int> hintArea() const { if (tok::coil) return { hintX, 6, jmax (60, getWidth() - hintX - 10), coilTop - 12 }; return { hintX, rowH + 4, jmax (60, getWidth() - hintX - 10), topH - rowH - 8 }; }
    Rectangle<int> defaultRect (int which) const
    {
        auto w = workspace.getLocalBounds();
        switch (which)
        {
            case 0: return { w.getX() + 40, w.getY() + 40, jmin (1020, w.getWidth() - 80), jmin (430, w.getHeight() - 80) };
            case 1: return { w.getX() + 70, w.getY() + 70, jmin (1150, w.getWidth() - 100), jmin (600, w.getHeight() - 100) };
            case 2: return { w.getX() + 20, w.getBottom() - jmin (520, w.getHeight() - 40) - 10, w.getWidth() - 40, jmin (520, w.getHeight() - 40) };
            case 3: return { w.getRight() - 600, w.getY() + 30, 580, 280 };
            case 5: return { w.getX() + 60, w.getBottom() - 170, jmin (1100, w.getWidth() - 120), 150 };
            case 6: return { w.getX() + 50, w.getY() + 60, jmin (1150, w.getWidth() - 100), jmin (460, w.getHeight() - 100) };
            case 7: return { w.getRight() - 500, w.getY() + 20, 480, jmin (560, w.getHeight() - 40) };
            case 8: return { w.getX() + 80, w.getY() + 50, 560, jmin (560, w.getHeight() - 70) };
            default: return { w.getRight() - 560, w.getBottom() - 440, 540, 420 };
        }
    }
    void setLook (int look)
    {
        st.look = look;
        col::applyLook (look);
        laf.setupColours(); sendLookAndFeelChange();
        resized(); repaintAll (this);
        st.saveSettings();
        if (st.notify) st.notify (look == tok::CoilLook ? "Look: Coil" : look == tok::AnacondaLook ? "Look: Anaconda" : "Look: Studio");
    }
    void layoutCoil (Rectangle<int> r)
    {
        auto top = r.removeFromTop (coilTop), con = r.removeFromBottom (coilConsole), spine = r.removeFromLeft (coilSpine);
        // top: logo, menus, project, edit buttons, people, help text
        top.removeFromLeft (coilSpine + 172);
        int menuW = 4; for (auto& n : getMenuBarNames()) menuW += laf.getMenuBarItemWidth (menuBar, 0, n);
        menuBar.setBounds (top.removeFromLeft (jmin (menuW, top.getWidth())).reduced (0, 5)); top.removeFromLeft (10);
        for (auto* b : { &undoB, &redoB, &saveB, &exportB }) { b->setBounds (top.removeFromLeft (32).reduced (1, 4)); }
        coilNameX = top.getX() + 10; top.removeFromLeft (jlimit (90, 220, top.getWidth() / 4));
        if (collab.inSession()) peopleDots.setBounds (top.removeFromLeft (jmin (200, 19 * (int) collab.people.size() + 46)).reduced (0, 4)); else peopleDots.setBounds ({});
        hintX = top.getX() + 6;
        // spine
        auto tail = spine.removeFromBottom (92);
        spine.removeFromTop (8);
        const int bh = jlimit (28, 60, spine.getHeight() / 10);
        for (auto* b : { &winPlaylist, &winRack, &winPiano, &winMixer, &winBrowser, &winPlugins, &winLoop, &winAssistant, &winLogger, &winLive })
            { auto cell = spine.removeFromTop (bh); if (bh >= 46) cell.removeFromBottom (14); b->setBounds (cell.withSizeKeepingCentre (jmin (38, cell.getHeight()), jmin (38, cell.getHeight())).reduced (1)); }
        for (auto* b : { &tutorialsB, &settingsB }) b->setBounds (tail.removeFromTop (42).withSizeKeepingCentre (38, 38));
        // console: the transport sits in the middle hump, everything else flows out from it
        const int cx = getWidth() / 2; auto mid = Rectangle<int> (cx - 250, con.getY() + 6, 500, coilConsole - 12);
        patSong.setBounds (mid.removeFromLeft (52).reduced (0, 6)); mid.removeFromLeft (8);
        playB.setBounds (mid.removeFromLeft (56).withSizeKeepingCentre (54, 54));
        for (auto* b : { &stopB, &recB }) { mid.removeFromLeft (4); b->setBounds (mid.removeFromLeft (42).withSizeKeepingCentre (40, 40)); }
        mid.removeFromLeft (10); timeDisp.setBounds (mid.removeFromLeft (164).reduced (0, 8)); mid.removeFromLeft (8); tempo.setBounds (mid.reduced (0, 11));
        auto left = con.withRight (cx - 268).withTrimmedLeft (coilSpine + 8).reduced (0, 12), right = con.withLeft (cx + 268).withTrimmedRight (14).reduced (0, 12);
        patternBox.setBounds (left.removeFromLeft (jlimit (90, 190, left.getWidth() / 2 - 30)).reduced (0, 7)); newPatB.setBounds (left.removeFromLeft (34).reduced (3, 7)); left.removeFromLeft (8);
        typingBar.setBounds (left.removeFromLeft (jmin (200, left.getWidth())).reduced (0, 3));
        masterPitch.setBounds (right.removeFromRight (36).withSizeKeepingCentre (34, 34)); right.removeFromRight (4);
        masterVol.setBounds (right.removeFromRight (jlimit (60, 110, right.getWidth() / 3)).reduced (0, 10)); right.removeFromRight (8);
        for (auto* b : { &metroB, &micB }) { b->setBounds (right.removeFromLeft (36).withSizeKeepingCentre (34, 34)); right.removeFromLeft (2); }
        right.removeFromLeft (4);
        cpu.setBounds (right.removeFromRight (jmin (128, right.getWidth())).reduced (0, 5));
        scope.setBounds (right.getWidth() > 50 ? right.reduced (4, 5) : Rectangle<int>());
        workspace.setBounds (r);
        tutorial.setBounds (getLocalBounds());
        start.setBounds (getLocalBounds());
    }
    void paintCoilFrame (Graphics& g)
    {
        const auto all = getLocalBounds().toFloat(); const float w = all.getWidth(), h = all.getHeight();
        g.setColour (tok::surface1); g.fillRect (all.withHeight ((float) coilTop)); g.fillRect (all.withTop (h - coilConsole)); 
        // the spine: a body of overlapping scales running the whole height
        auto sp = all.withWidth ((float) coilSpine).withTrimmedTop ((float) coilTop).withTrimmedBottom ((float) coilConsole);
        g.setColour (tok::surface1); g.fillRect (sp);
        {
            Graphics::ScopedSaveState ss (g); g.reduceClipRegion (sp.toNearestInt()); const Colour base (col::scaleBase);
            for (int row = (int) (sp.getHeight() / 15) + 2; row >= 0; --row)
                for (float x = sp.getX() - 15 + (row & 1 ? 9.5f : 0); x < sp.getRight(); x += 19)
                {
                    auto sc = coil::scale ({ x + 0.5f, sp.getY() - 10 + row * 15.0f, 18, 22 });
                    g.setColour (base.darker (0.1f).withAlpha (0.75f)); g.fillPath (sc); g.setColour (base.brighter (0.5f).withAlpha (0.45f)); g.strokePath (sc, PathStrokeType (0.8f));
                }
            ColourGradient shade (tok::surface0.withAlpha (0.1f), sp.getX(), 0, tok::surface0.withAlpha (0.1f), sp.getRight(), 0, false); shade.addColour (0.5, tok::surface0.withAlpha (0.78f));
            g.setGradientFill (shade); g.fillRect (sp);
            g.setColour (tok::surface0.withAlpha (0.30f)); g.fillRect (sp.reduced (8, 0));
        }
        {
            const std::pair<Component*, const char*> names[] { { &winPlaylist, "Song" }, { &winRack, "Rack" }, { &winPiano, "Notes" }, { &winMixer, "Mixer" }, { &winBrowser, "Sounds" }, { &winPlugins, "Plugins" }, { &winLoop, "Loops" }, { &winAssistant, "Helper" }, { &winLogger, "Rewind" }, { &winLive, "Live" } };
            g.setColour (tok::textMuted); g.setFont (tok::font (9.5f, true));
            if (winRack.getY() - winPlaylist.getY() >= 46) for (auto& [c, n] : names) g.drawText (n, Rectangle<int> (0, c->getBottom() - 1, coilSpine, 14), Justification::centred);
        }
        // an accent thread down the spine's edge, curving into the console
        Path thread; thread.startNewSubPath ((float) coilSpine, (float) coilTop); thread.lineTo ((float) coilSpine, h - coilConsole - 14); thread.quadraticTo ((float) coilSpine, h - coilConsole, coilSpine + 14.0f, h - coilConsole);
        const float cx = w * 0.5f, y0 = h - coilConsole;
        thread.lineTo (cx - 300, y0); thread.cubicTo (cx - 276, y0, cx - 276, y0 + 3, cx - 256, y0 + 3); thread.lineTo (cx + 256, y0 + 3); thread.cubicTo (cx + 276, y0 + 3, cx + 276, y0, cx + 300, y0); thread.lineTo (w, y0);
        auto pod = Rectangle<float> (cx - 262, y0 + 4, 524, coilConsole - 8.0f);
        ColourGradient pg (tok::surface3, 0, pod.getY(), tok::surface1, 0, pod.getBottom(), false); g.setGradientFill (pg); g.fillPath (coil::leaf (pod, 26.0f, 10.0f));
        g.setColour (tok::borderStrong.withAlpha (0.6f)); g.strokePath (coil::leaf (pod.reduced (0.5f), 26.0f, 10.0f), PathStrokeType (1.0f));
        ColourGradient tg (col::accent, (float) coilSpine, h * 0.5f, col::ember.withAlpha (0.5f), w, y0, false); g.setGradientFill (tg); g.strokePath (thread, PathStrokeType (1.6f));
        g.setColour (tok::border); g.drawHorizontalLine (coilTop - 1, 0, w);
        // logo + project
        art::drawEmblem (g, Rectangle<float> ((coilSpine - 32) * 0.5f, 4, 32, 32)); art::drawLogo (g, Rectangle<float> (coilSpine + 4.0f, 2, 168, coilTop - 4.0f), true);
        const int nameW = jmax (40, hintX - coilNameX - 12);
        g.setColour (tok::text); g.setFont (tok::font (tok::fsBody, true)); g.drawText (st.project.name, coilNameX, 5, nameW, 16, Justification::centredLeft, true);
        g.setColour (st.dirty ? col::accent : tok::textFaint); g.setFont (tok::font (tok::fsCaption)); g.drawText (st.dirty ? "Unsaved changes" : "Saved", coilNameX, 20, nameW, 14, Justification::centredLeft);
        auto hr = hintArea().toFloat(); g.setColour (tok::surface0); g.fillPath (coil::leaf (hr, 10.0f)); g.setColour (tok::border); g.strokePath (coil::leaf (hr.reduced (0.5f), 10.0f), PathStrokeType (1.0f));
        const String text = platformText (hoverHelp.isNotEmpty() ? hoverHelp : (hint.isNotEmpty() ? hint : String ("Hover anything to see what it does.  Space = play   F5-F9 = windows   Cmd+` = next window")));
        g.setColour (hoverHelp.isNotEmpty() || hint.isNotEmpty() ? tok::text : tok::textMuted); g.setFont (tok::font (tok::fsSmall)); g.drawFittedText (text, hr.reduced (10, 1).toNearestInt(), Justification::centredLeft, 2);
        metroB.setToggleState (st.engine.metronome, dontSendNotification); micB.setToggleState (st.engine.monitorInput, dontSendNotification);
    }
    // the original Anaconda top bar: snake-scale texture, the ZONE STUDIOS logo and the serpent eye
    void paintAnacondaBars (Graphics& g)
    {
        auto top = getLocalBounds().removeFromTop (topH).toFloat();
        ColourGradient gr (Colour (0xff2a0509), 0, 0, Colour (0xff0a0203), 0, top.getBottom(), false);
        g.setGradientFill (gr); g.fillRect (top);
        art::tiledFill (g, 2, 0.22f); g.fillRect (top);
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillRect (top.withTrimmedTop (topH * 0.5f));
        art::drawEmblem (g, Rectangle<float> (6, 4, 52, 52));
        art::drawLogo (g, Rectangle<float> (60, 6, 230, 46));
        art::drawEye (g, Rectangle<float> (top.getRight() - 120, 10, 100, 40), 0.8f);
        g.setColour (col::accent.withAlpha (0.55f)); g.drawHorizontalLine (topH - 1, 0, (float) getWidth());
        g.setColour (tok::border); g.drawHorizontalLine (rowH, 300, top.getRight() - 140);
        g.setColour (col::dim); g.setFont (zfont (11.0f));
        g.drawText (st.project.name + (st.dirty ? " *" : ""), 64, 56, 220, 16, Justification::centredLeft);
        auto hr = hintArea().toFloat();
        g.setColour (tok::surface0); g.fillRoundedRectangle (hr, 4);
        g.setColour (tok::border); g.drawRoundedRectangle (hr.reduced (0.5f), 4, 1);
        art::drawEmblem (g, hr.removeFromLeft (hr.getHeight()).reduced (4));
        const String text = platformText (hoverHelp.isNotEmpty() ? hoverHelp : (hint.isNotEmpty() ? hint : String ("Hover anything to see what it does.  Space = play   F5-F9 = windows")));
        g.setColour (hoverHelp.isNotEmpty() || hint.isNotEmpty() ? col::bone : col::dim); g.setFont (zfont (11.5f));
        g.drawFittedText ((hoverHelp.isEmpty() && hint.isEmpty() ? String ("Zone Studios\n") : String()) + text, hr.reduced (4, 2).toNearestInt(), Justification::centredLeft, 2);
        auto bot = getLocalBounds().removeFromBottom (botH);
        g.setColour (tok::surface0); g.fillRect (bot);
        g.setColour (tok::border); g.drawHorizontalLine (bot.getY(), 0, (float) getWidth());
        g.setColour (col::accent.withAlpha (0.8f)); g.setFont (zfont (12.0f, true));
        g.drawText ("Z O N E      S T U D I O S", bot, Justification::centred);
    }
    Rectangle<int> defaultRectForId (const String& id) const
    {
        static const StringArray ids { "rack", "piano", "mixer", "loop", "assistant", "keys", "edit", "live", "pads" };
        const int i = ids.indexOf (id);
        if (i >= 0 && i != 4) return defaultRect (i);
        auto w = workspace.getLocalBounds();
        if (id == "browser") return { w.getX() + 10, w.getY() + 10, 260, jmax (300, w.getHeight() - 20) };
        if (id == "voice") return { w.getRight() - jmin (640, w.getWidth() - 40) - 20, w.getY() + 30, jmin (640, w.getWidth() - 40), jmin (560, w.getHeight() - 60) };
        if (id == "sampler") return { w.getX() + 90, w.getY() + 50, jmin (920, w.getWidth() - 120), jmin (660, w.getHeight() - 80) };
        return defaultRect (4);
    }
    void playlistFront() {}
    // the window the window commands act on: the last one clicked / switched to, else the top floating one
    FloatingPanel* frontPanel() const
    {
        auto* c = workspace.wm.current;
        if (c != nullptr && c->isOpen()) return c;
        return workspace.wm.frontmost();
    }

    void refreshTop()
    {
        patternBox.clear (dontSendNotification);
        for (int i = 0; i < (int) st.project.patterns.size(); ++i) patternBox.addItem (st.project.patterns[(size_t) i].name, i + 1);
        patternBox.setSelectedId (st.engine.currentPattern.load() + 1, dontSendNotification);
        masterVol.setValue (st.project.mixer[0]->volume, dontSendNotification);
        tempo.repaint(); patSong.repaint();
        menuItemsChanged();
        repaint (0, 0, tok::coil ? getWidth() : 300, topH);
    }

    // ------------------------------------------------------------ timer
    void timerCallback() override
    {
        const bool playing = st.engine.playing.load();
        playB.icon = playing ? art::Pause : art::Play;
        playB.setToggleState (playing, dontSendNotification);
        recB.setToggleState (st.engine.recording, dontSendNotification);
        playB.repaint(); recB.repaint();
        timeDisp.repaint(); scope.repaint(); patSong.repaint();
        if (++tick % 12 == 0)
        {
            cpu.memMB = CpuRam::processMB();
            if (auto* dev = st.deviceManager.getCurrentAudioDevice()) cpu.xruns = jmax (0, dev->getXRunCount());
            setHelp (cpu, "CPU load and memory. Glitches = audio dropouts (raise the buffer size in Audio settings if you hear clicks). Free disk: "
                          + String (File::getSpecialLocation (File::userMusicDirectory).getBytesFreeOnVolume() / (1024.0 * 1024 * 1024), 1) + " GB");
        }
        cpu.repaint();
        handleRecording();
        // hover help
        String t;
        for (auto* c = hovered.getComponent(); c != nullptr; c = c->getParentComponent())
            if (c->getProperties().contains ("zsHelp")) { t = c->getProperties()["zsHelp"].toString(); break; }
        if (t != hoverHelp) { hoverHelp = t; repaint (hintArea()); }
        if (hint.isNotEmpty() && Time::getMillisecondCounter() - hintTime > 9000 && ! tutorial.isVisible()) { hint = {}; repaint (hintArea()); }
        if (onTitleChanged) onTitleChanged ("Zone Studios - " + st.project.name + (st.dirty ? " *" : ""));
        if (st.dirty != lastDirty) { lastDirty = st.dirty; repaint (0, 0, tok::coil ? getWidth() : 300, topH); }
        if (st.engine.midiActivity.load() > 0) { --st.engine.midiActivity; }
        st.pollMidiLearn();
        // autosave every 2 minutes while there are unsaved changes
        if (st.dirty && Time::getMillisecondCounter() - lastAutosave > 120000 && ! st.engine.recording)
        {
            lastAutosave = Time::getMillisecondCounter();
            const bool wasDirty = st.dirty;
            if (ProjectIO::save (st, autosaveFile(), true)) zlog ("autosaved");
            st.dirty = wasDirty;
        }
    }
    void changeListenerCallback (ChangeBroadcaster*) override { refreshTop(); }

    void stopTransport()
    {
        st.engine.stop();
        st.engine.position = st.engine.songMode ? st.engine.loopStart.load() : 0.0;
    }

    // ------------------------------------------------------------ recording (audio + MIDI)
    void toggleRecord()
    {
        if (st.engine.recording) { st.engine.stop(); return; }
        auto* dev = st.deviceManager.getCurrentAudioDevice();
        const bool hasMic = dev != nullptr && ! dev->getActiveInputChannels().isZero();
        if (st.engine.armedTrack <= 0 && hasMic)
        {
            st.engine.armedTrack = 2;
            if (st.notify) st.notify ("Recording onto the Vocals track (Insert 2). Click the round REC dot on a Playlist track to choose another.");
        }
        if (! hasMic && st.notify) st.notify ("No microphone selected (OPTIONS > Audio settings) - recording your MIDI keyboard only.");
        take.clear(); midiTake.clear();
        st.engine.recordStartSteps = st.engine.songMode ? st.engine.position.load() : 0.0;
        if (hasMic) st.engine.songMode = true;
        recLoopA = st.engine.loopStart; recLoopB = st.engine.loopEnd;
        // punch: start a little before the punch-in so you hear the song lead into it
        if (hasMic && st.engine.punchOut > st.engine.punchIn && (st.engine.position < st.engine.punchIn - 16 || st.engine.position >= st.engine.punchOut))
            st.engine.position = st.engine.recordStartSteps = jmax (recLoopB > recLoopA ? recLoopA : 0.0, st.engine.punchIn - 16.0);
        st.engine.recording = true;
        if (st.countInBars > 0) st.engine.startCountIn (st.countInBars);
        st.engine.play();
    }

    void handleRecording()
    {
        const bool rec = st.engine.recording.load();
        if (rec) { st.engine.drainRecording (take); st.engine.drainMidiRecording (midiTake); }
        playlist.liveTake = rec && ! take.empty() ? &take : nullptr;
        int liveTrack = 1;
        for (int t = 0; t < kNumPlaylistTracks; ++t) if (st.project.tracks[(size_t) t].insert == st.engine.armedTrack.load()) { liveTrack = t; break; }
        playlist.liveTrack = liveTrack;
        playlist.liveStart = st.engine.recordStartSteps;
        if (wasRecording && ! rec)
        {
            st.engine.drainRecording (take); st.engine.drainMidiRecording (midiTake);
            if (take.size() > 2000) commitTake (liveTrack);
            if (! midiTake.empty()) commitMidi();
            take.clear(); midiTake.clear();
        }
        wasRecording = rec;
    }

    void commitTake (int track)
    {
        const double sr = st.engine.getSampleRate();
        ++takeCount;
        // keep the whole raw recording too (Browser > Recorded), in the chosen bit depth
        AudioBuffer<float> raw (1, (int) take.size());
        raw.copyFrom (0, 0, take.data(), (int) take.size());
        const auto rawFile = AppState::recordedDir().getChildFile (File::createLegalFileName (st.project.name) + " - take " + String (takeCount) + " " + Time::getCurrentTime().formatted ("%H-%M-%S") + ".wav");
        Packs::writeWav (rawFile, raw, sr, st.recordBits);
        // split into takes: one per pass through the loop, cropped to the punch range
        const auto slices = Takes::split ((int64) take.size(), sr, st.project.bpm, st.engine.recordStartSteps, recLoopA, recLoopB,
                                          st.engine.punchIn, st.engine.punchOut, (int64) st.engine.getRoundTripLatency());
        if (slices.empty()) { if (st.notify) st.notify ("Nothing was recorded inside the punch range. The full recording is saved in Browser > Recorded."); return; }
        st.checkpoint();
        int group = 0;
        st.edit ([&] (Project& p)
        {
            group = slices.size() > 1 ? Takes::newGroupId (p) : 0;
            for (size_t k = 0; k < slices.size(); ++k)
            {
                const auto& sl = slices[k];
                auto asset = std::make_shared<AudioAsset>();
                asset->name = "Vocal take " + String (takeCount) + (slices.size() > 1 ? "." + String ((int) k + 1) : String());
                asset->sampleRate = sr; asset->file = rawFile;
                asset->buffer.setSize (2, (int) sl.numSamples);
                asset->buffer.copyFrom (0, 0, take.data() + sl.sampleStart, (int) sl.numSamples);
                asset->buffer.copyFrom (1, 0, take.data() + sl.sampleStart, (int) sl.numSamples);
                p.assets.push_back (asset);
                Clip c; c.kind = Clip::AudioClip; c.track = track; c.start = sl.songStart; c.length = jmax (0.25, sl.lengthSteps);
                c.asset = (int) p.assets.size() - 1;
                if (group > 0) { c.takeGroup = group; c.take = (int) k + 1; c.muted = k + 1 != slices.size(); }   // newest take plays
                p.clips.push_back (c);
            }
        });
        if (st.notify)
        {
            if (slices.size() > 1) st.notify (String ((int) slices.size()) + " takes recorded on track " + String (track + 1) + ". The last one plays: right-click it > Takes to pick another, or slice it (C) to comp the best parts.");
            else st.notify ("Take saved on track " + String (track + 1) + " (" + String (st.recordBits) + "-bit)" + (st.engine.punchOut > st.engine.punchIn ? ", punched in at bar " + String ((int) (slices[0].songStart / 16) + 1) : String()) + ". Press PLAY to hear it, or REC for another take.");
        }
    }

    void commitMidi()
    {
        const int len = st.currentPattern().lengthSteps;
        std::map<std::pair<int, int>, Engine::MidiRec> open;          // (channel, pitch) -> note-on
        std::map<int, std::vector<Note>> fresh;                         // channel -> recorded notes (keyboard + pads)
        auto close = [&] (const Engine::MidiRec& o, double endPos)
        {
            if (! isPositiveAndBelow (o.channel, (int) st.project.channels.size())) return;
            Note n; n.pitch = o.pitch; n.velocity = o.vel; n.start = std::round (std::fmod (o.pos, (double) len) * 4.0) / 4.0;
            n.length = jmax (0.25, std::round ((endPos - o.pos) * 4.0) / 4.0);
            fresh[o.channel].push_back (n);
        };
        for (auto& m : midiTake)
        {
            const auto key = std::make_pair (m.channel, m.pitch);
            if (m.on) { if (open.count (key)) close (open[key], m.pos); open[key] = m; }
            else if (open.count (key)) { close (open[key], m.pos); open.erase (key); }
        }
        for (auto& [k, o] : open) close (o, o.pos + 1.0);                 // still held when recording stopped
        int total = 0; for (auto& [c, v] : fresh) total += (int) v.size();
        if (total == 0) return;
        st.checkpoint();
        st.edit ([&] (Project&) { for (auto& [c, v] : fresh) { auto& dst = st.currentPattern().forChannel (c); dst.insert (dst.end(), v.begin(), v.end()); } });
        if (st.notify) st.notify (String (total) + " notes recorded into " + st.currentPattern().name + (fresh.size() > 1 ? " on " + String ((int) fresh.size()) + " channels" : String()) + ". Open the Piano Roll to edit them (Cmd+Q quantizes).");
    }

    // ------------------------------------------------------------ audio import
    void importAudio (const File& f, int track, double startStep)
    {
        AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return;
        auto asset = std::make_shared<AudioAsset>();
        asset->name = f.getFileNameWithoutExtension(); asset->file = f; asset->sampleRate = r->sampleRate;
        const int len = (int) jmin<int64> (r->lengthInSamples, (int64) (r->sampleRate * 60 * 15));
        asset->buffer.setSize (2, len);
        r->read (&asset->buffer, 0, len, 0, true, true);
        Clip c; c.kind = Clip::AudioClip; c.track = track; c.start = startStep;
        c.length = len / r->sampleRate * st.project.bpm / 60.0 * kStepsPerBeat;
        st.checkpoint();
        st.edit ([&] (Project& p) { p.assets.push_back (asset); c.asset = (int) p.assets.size() - 1; p.clips.push_back (c); });
        playlist.brush.kind = Clip::AudioClip; playlist.brush.index = (int) st.project.assets.size() - 1;
    }
    void importDialog()
    {
        chooser = std::make_unique<FileChooser> ("Import audio", File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.mp3;*.flac");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            if (! fc.getResult().existsAsFile()) return;
            int t = 0; for (auto& c : st.project.clips) t = jmax (t, c.track + 1);
            importAudio (fc.getResult(), jmin (t, kNumPlaylistTracks - 1), 0);
        });
    }

    // ------------------------------------------------------------ patterns
    void newPattern()
    {
        st.edit ([] (Project& p) { Pattern np; np.name = "Pattern " + String ((int) p.patterns.size() + 1); np.lengthSteps = p.patterns.empty() ? 16 : p.patterns.back().lengthSteps; np.colour = col::channelColour ((int) p.patterns.size()); p.patterns.push_back (np); });
        st.engine.currentPattern = (int) st.project.patterns.size() - 1;
        playlist.brush.kind = Clip::PatternClip;
        st.sendChangeMessage();
    }
    void renamePattern()
    {
        auto* aw = new AlertWindow ("Rename pattern", {}, MessageBoxIconType::NoIcon);
        aw->addTextEditor ("n", st.currentPattern().name);
        aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
        aw->enterModalState (true, ModalCallbackFunction::create ([this, aw] (int r) { if (r == 1) { const auto n = aw->getTextEditorContents ("n").trim(); if (n.isNotEmpty()) st.edit ([&] (Project&) { st.currentPattern().name = n; }); } }), true);
    }
    void deletePattern()
    {
        if (st.project.patterns.size() <= 1) return;
        const int idx = st.engine.currentPattern.load();
        st.checkpoint();
        st.edit ([idx] (Project& p)
        {
            p.patterns.erase (p.patterns.begin() + idx);
            p.clips.erase (std::remove_if (p.clips.begin(), p.clips.end(), [idx] (const Clip& c) { return c.kind == Clip::PatternClip && c.pattern == idx; }), p.clips.end());
            for (auto& c : p.clips) if (c.kind == Clip::PatternClip && c.pattern > idx) --c.pattern;
        });
        st.engine.currentPattern = jmax (0, idx - 1);
        st.sendChangeMessage();
    }

    void organizeMixer()
    {
        st.checkpoint();
        st.edit ([] (Project& p)
        {
            int next = 1;
            std::set<int> audioInserts;
            for (auto& c : p.clips) if (c.kind == Clip::AudioClip) audioInserts.insert (p.tracks[(size_t) jlimit (0, kNumPlaylistTracks - 1, c.track)].insert);
            for (auto& ch : p.channels)
            {
                while (audioInserts.count (next) && next < kNumMixerTracks - 1) ++next;
                ch.mixerTrack = jmin (next, kNumMixerTracks - 1);
                auto& mt = *p.mixer[(size_t) ch.mixerTrack];
                mt.name = ch.name; mt.colour = ch.colour;
                ++next;
            }
            for (int t : audioInserts) if (t > 0)
                for (auto& tr : p.tracks) if (tr.insert == t) { p.mixer[(size_t) t]->name = tr.name; break; }
        });
        if (st.notify) st.notify ("Mixer organized.");
    }

    static void repaintAll (Component* c) { c->repaint(); for (auto* ch : c->getChildren()) repaintAll (ch); }

    // ------------------------------------------------------------ layouts
    std::vector<FloatingPanel*> allPanels() { return workspace.wm.all(); }
    void saveLayout (const String& name)
    {
        auto x = workspace.wm.toXml (name);
        if (auto* old = st.layouts->getChildByName (name)) st.layouts->removeChildElement (old, true);
        st.layouts->addChildElement (x.release());
        st.saveSettings();
    }
    void loadLayout (const String& name, bool showVisible)
    {
        if (auto* x = st.layouts->getChildByName (name)) applyLayoutXml (*x, showVisible);
    }
    void applyLayoutXml (const XmlElement& x, bool showVisible)
    {
        workspace.wm.fromXml (x, showVisible);
        // layouts saved by 2.x had the browser as a fixed column
        if (x.hasAttribute ("browser") && x.getChildByName ("Dock") == nullptr)
        {
            workspace.wm.dock (browserPanel, DockSide::Left);
            if (! x.getBoolAttribute ("browser", true)) browserPanel.closeNow();
        }
    }

    // ------------------------------------------------------------ workspaces (window layout presets)
    XmlElement* customWorkspaces()
    {
        auto* w = st.layouts->getChildByName ("Workspaces");
        if (w == nullptr) w = st.layouts->createNewChildElement ("Workspaces");
        return w;
    }
    StringArray customWorkspaceNames() { StringArray n; for (auto* e : customWorkspaces()->getChildIterator()) n.add (e->getStringAttribute ("name")); return n; }
    XmlElement* customWorkspace (const String& n) { for (auto* e : customWorkspaces()->getChildIterator()) if (e->getStringAttribute ("name") == n) return e; return nullptr; }
    void applyWorkspace (const String& n)
    {
        if (workspace.wm.applyPreset (n)) { currentWorkspace = n; if (st.notify) st.notify ("Workspace: " + n + " - " + WindowManager::presetBlurb (n)); return; }
        if (auto* e = customWorkspace (n)) { applyLayoutXml (*e, true); currentWorkspace = n; if (st.notify) st.notify ("Workspace: " + n); }
    }
    void saveCustomWorkspace (const String& n)
    {
        auto x = workspace.wm.toXml ("W"); x->setAttribute ("name", n);
        if (auto* old = customWorkspace (n)) customWorkspaces()->removeChildElement (old, true);
        customWorkspaces()->addChildElement (x.release());
        currentWorkspace = n; st.saveSettings(); menuItemsChanged();
    }
    void askWorkspaceName (const String& title, const String& start, std::function<void (const String&)> done)
    {
        auto* aw = new AlertWindow (title, "Give this workspace a name.", MessageBoxIconType::NoIcon);
        aw->addTextEditor ("n", start, "Name"); aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
        aw->enterModalState (true, ModalCallbackFunction::create ([this, aw, done] (int r)
        {
            const auto n = aw->getTextEditorContents ("n").trim(); delete aw;
            if (r != 1 || n.isEmpty()) return;
            if (WindowManager::builtInPresets().contains (n, true)) { if (st.notify) st.notify ("\"" + n + "\" is a built-in workspace - pick another name."); return; }
            done (n);
        }), false);
    }
    void workspaceAction (int id)
    {
        const auto customs = customWorkspaceNames();
        const auto built = WindowManager::builtInPresets();
        if (id >= 1500 && id < 1500 + built.size()) { applyWorkspace (built[id - 1500]); return; }
        if (id >= 1520 && id < 1520 + customs.size()) { applyWorkspace (customs[id - 1520]); return; }
        if (id == 1550) { askWorkspaceName ("Save workspace", currentWorkspace.isNotEmpty() && ! built.contains (currentWorkspace) ? currentWorkspace : "My workspace", [this] (const String& n) { saveCustomWorkspace (n); if (st.notify) st.notify ("Workspace \"" + n + "\" saved."); }); return; }
        if (id >= 1560 && id < 1560 + customs.size())   // rename
        {
            const auto old = customs[id - 1560];
            askWorkspaceName ("Rename workspace", old, [this, old] (const String& n) { if (auto* e = customWorkspace (old)) { e->setAttribute ("name", n); if (currentWorkspace == old) currentWorkspace = n; st.saveSettings(); menuItemsChanged(); } });
            return;
        }
        if (id >= 1580 && id < 1580 + customs.size())   // duplicate
        {
            const auto old = customs[id - 1580];
            askWorkspaceName ("Duplicate workspace", old + " copy", [this, old] (const String& n) { if (auto* e = customWorkspace (old)) { auto* c = new XmlElement (*e); c->setAttribute ("name", n); customWorkspaces()->addChildElement (c); st.saveSettings(); menuItemsChanged(); } });
            return;
        }
        if (id >= 1600 && id < 1600 + customs.size())   // delete
        {
            const auto n = customs[id - 1600];
            AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Delete workspace?", "Delete the workspace \"" + n + "\"? Your windows stay as they are now.", "Delete", "Cancel", nullptr,
                ModalCallbackFunction::create ([this, n] (int r) { if (r == 1) if (auto* e = customWorkspace (n)) { customWorkspaces()->removeChildElement (e, true); st.saveSettings(); menuItemsChanged(); } }));
            return;
        }
        if (id >= 1620 && id < 1620 + customs.size())   // export
        {
            const auto n = customs[id - 1620];
            chooser = std::make_unique<FileChooser> ("Export workspace", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (File::createLegalFileName (n) + ".zsworkspace"), "*.zsworkspace");
            chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this, n] (const FileChooser& fc)
            { auto f = fc.getResult(); if (f == File()) return; if (auto* e = customWorkspace (n)) { f = f.withFileExtension ("zsworkspace"); e->writeTo (f); if (st.notify) st.notify ("Exported to " + f.getFileName()); } });
            return;
        }
        if (id == 1551)   // import
        {
            chooser = std::make_unique<FileChooser> ("Import a workspace", File::getSpecialLocation (File::userDocumentsDirectory), "*.zsworkspace");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) { importWorkspace (fc.getResult()); });
        }
    }
    bool importWorkspace (const File& f)
    {
        auto x = parseXML (f);
        if (x == nullptr || ! (x->hasTagName ("W") || x->hasTagName ("Workspace"))) { if (st.notify && f != File()) st.notify ("That isn't a Zone Studios workspace file."); return false; }
        String n = x->getStringAttribute ("name", f.getFileNameWithoutExtension());
        while (customWorkspace (n) != nullptr || WindowManager::builtInPresets().contains (n, true)) n << " 2";
        auto* c = new XmlElement (*x); c->setTagName ("W"); c->setAttribute ("name", n);
        customWorkspaces()->addChildElement (c); st.saveSettings(); menuItemsChanged();
        applyWorkspace (n);
        return true;
    }
    String currentWorkspace;

    // ------------------------------------------------------------ the Sampler as a real window
    void openSamplerWindow (int c)
    {
        if (! isPositiveAndBelow (c, (int) st.project.channels.size())) return;
        samplerPanel.setContent (nullptr);
        samplerEditor = std::make_unique<SamplerEditor> (st, c);
        samplerEditor->onChannelGone = [sp = Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) { sp->samplerPanel.closeNow(); sp->samplerPanel.setContent (nullptr); sp->samplerEditor.reset(); } };
        samplerPanel.setContent (samplerEditor.get());
        samplerPanel.title = "Sampler"; samplerPanel.subtitle = st.project.channels[(size_t) c].name;
        samplerPanel.showAt (defaultRectForId ("sampler"));
        samplerPanel.repaint();
    }

    // ------------------------------------------------------------ project info / packaging
    void projectInfo()
    {
        auto& in = st.project.info;
        auto* aw = new AlertWindow ("Project info", "File: " + (st.project.file.existsAsFile() ? st.project.file.getFullPathName() + "  (" + File::descriptionOfSizeInBytes (st.project.file.getSize()) + ")" : String ("not saved yet"))
                                    + "\nAudio in memory: " + String (audioMemoryMB(), 1) + " MB   |   " + String ((int) st.project.channels.size()) + " channels, " + String ((int) st.project.patterns.size()) + " patterns, " + String ((int) st.project.clips.size()) + " clips", MessageBoxIconType::NoIcon);
        aw->addTextEditor ("title", in.title.isNotEmpty() ? in.title : st.project.name, "Title");
        aw->addTextEditor ("author", in.author, "Artist");
        aw->addTextEditor ("genre", in.genre, "Genre");
        aw->addTextEditor ("description", in.description, "Description");
        aw->addTextEditor ("notes", in.notes, "Notes (lyrics, ideas, to-do)");
        aw->addButton ("Save", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
        aw->enterModalState (true, ModalCallbackFunction::create ([this, aw] (int r)
        {
            if (r != 1) return;
            st.edit ([&] (Project& p)
            {
                p.info.title = aw->getTextEditorContents ("title"); p.info.author = aw->getTextEditorContents ("author"); p.info.genre = aw->getTextEditorContents ("genre");
                p.info.description = aw->getTextEditorContents ("description"); p.info.notes = aw->getTextEditorContents ("notes");
            });
        }), true);
    }
    double audioMemoryMB() const
    {
        double b = 0; for (auto& a : st.project.assets) b += a->buffer.getNumSamples() * (double) a->buffer.getNumChannels() * 4;
        return b / (1024.0 * 1024.0);
    }
    void collectSamples()
    {
        if (! st.project.file.existsAsFile()) { messageBox (MessageBoxIconType::InfoIcon, "Save first", "Save your project once, then collect its samples."); return; }
        auto dir = st.project.file.getSiblingFile (st.project.name + " Samples");
        dir.createDirectory();
        int copied = 0;
        st.edit ([&] (Project& p)
        {
            for (auto& c : p.channels)
            {
                File f (c.samplePath);
                if (c.type != InstType::Sampler || ! f.existsAsFile() || f.isAChildOf (dir)) continue;
                auto dest = dir.getChildFile (f.getFileName());
                if (! dest.existsAsFile()) f.copyFileTo (dest);
                c.samplePath = dest.getFullPathName(); ++copied;
            }
        });
        ProjectIO::save (st, st.project.file);
        if (st.notify) st.notify ("Copied " + String (copied) + " samples into \"" + dir.getFileName() + "\" - the project now works on any computer.");
    }
    void zipProject()
    {
        if (! st.project.file.existsAsFile()) { messageBox (MessageBoxIconType::InfoIcon, "Save first", "Save your project once, then export it as a zip."); return; }
        collectSamples();
        ZipFile::Builder zip;
        const auto base = st.project.file.getParentDirectory();
        zip.addFile (st.project.file, 9, st.project.file.getFileName());
        for (auto d : { st.project.file.getSiblingFile (st.project.name + " Audio"), st.project.file.getSiblingFile (st.project.name + " Samples") })
            if (d.isDirectory())
                for (const auto& e : RangedDirectoryIterator (d, true, "*", File::findFiles)) zip.addFile (e.getFile(), 5, e.getFile().getRelativePathFrom (base));
        auto out = base.getChildFile (st.project.name + " (package).zip");
        out.deleteFile();
        FileOutputStream os (out);
        if (os.openedOk() && zip.writeToStream (os, nullptr)) { os.flush(); out.revealToUser(); if (st.notify) st.notify ("Packaged " + out.getFileName() + " - send it to anyone with Zone Studios."); }
    }
    void exportSongMidi()
    {
        chooser = std::make_unique<FileChooser> ("Export song as MIDI", AppState::renderedDir().getChildFile (st.project.name + ".mid"), "*.mid");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
        {
            if (fc.getResult() == File()) return;
            MidiFile mf; mf.setTicksPerQuarterNote (96);
            for (int c = 0; c < (int) st.project.channels.size(); ++c)
            {
                MidiMessageSequence seq;
                auto nameEv = MidiMessage::textMetaEvent (3, st.project.channels[(size_t) c].name); nameEv.setTimeStamp (0); seq.addEvent (nameEv);
                if (c == 0) { auto t = MidiMessage::tempoMetaEvent ((int) (60000000.0 / st.project.bpm)); t.setTimeStamp (0); seq.addEvent (t); }
                for (auto& clip : st.project.clips)
                {
                    if (clip.kind != Clip::PatternClip || clip.muted || ! isPositiveAndBelow (clip.pattern, (int) st.project.patterns.size())) continue;
                    const auto& pat = st.project.patterns[(size_t) clip.pattern];
                    const auto* v = pat.channelNotes (c); if (v == nullptr) continue;
                    const double plen = jmax (1, pat.lengthSteps);
                    for (double rep = 0; rep < clip.length; rep += plen)
                        for (auto& n : *v)
                        {
                            const double s = rep + n.start - clip.offsetSec;
                            if (s < 0 || s >= clip.length) continue;
                            const double at = (clip.start + s) / kStepsPerBeat * 96, len = jmin (n.length, clip.length - s) / kStepsPerBeat * 96;
                            seq.addEvent (MidiMessage::noteOn (1 + (c % 16), n.pitch, n.velocity).withTimeStamp (at));
                            seq.addEvent (MidiMessage::noteOff (1 + (c % 16), n.pitch).withTimeStamp (at + len));
                        }
                }
                seq.updateMatchedPairs();
                if (seq.getNumEvents() > 1) mf.addTrack (seq);
            }
            auto f = fc.getResult().withFileExtension ("mid"); f.deleteFile();
            FileOutputStream os (f);
            if (os.openedOk() && mf.writeTo (os) && st.notify) st.notify ("Exported " + f.getFileName() + " (one MIDI track per channel).");
        });
    }

    void remixSong()
    {
        chooser = std::make_unique<FileChooser> ("Choose a song to remix", File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            if (! fc.getResult().existsAsFile()) return;
            int t = 0; for (auto& c : st.project.clips) t = jmax (t, c.track + 1);
            importAudio (fc.getResult(), jmin (t, kNumPlaylistTracks - 1), 0);
            const int idx = (int) st.project.assets.size() - 1;
            auto& a = *st.project.assets[(size_t) idx];
            const double bpm = ops::detectBPM (a.buffer, a.sampleRate);
            if (bpm > 0) st.edit ([bpm] (Project& p) { p.bpm = std::round (bpm * 10) / 10; });
            // clip lengths follow the new tempo
            st.edit ([idx] (Project& p) { for (auto& c : p.clips) if (c.asset == idx && c.kind == Clip::AudioClip) { auto& as = *p.assets[(size_t) idx]; c.length = as.buffer.getNumSamples() / as.sampleRate * p.bpm / 60.0 * kStepsPerBeat; } });
            editor.open (idx); editPanel.showAt (defaultRect (6));
            editor.tool (9);
            st.engine.songMode = true;
            if (st.notify) st.notify ((bpm > 0 ? "Detected " + String (bpm, 1) + " BPM and set the project tempo. " : String()) + "Split into rough stems on new tracks - mute, chop and rearrange them to remix.");
        });
    }

    // Voice Cloner results: the new vocal and the beat go on the next free tracks, lined up at the start
    void addVoiceResult (const File& vocal, const File& beat)
    {
        int t = 0; for (auto& c : st.project.clips) t = jmax (t, c.track + 1);
        t = jmin (t, kNumPlaylistTracks - 2);
        if (beat.existsAsFile()) importAudio (beat, t++, 0);
        if (vocal.existsAsFile()) importAudio (vocal, t, 0);
        st.engine.songMode = true;
        if (st.notify) st.notify ("The new vocal" + String (beat.existsAsFile() ? " and the beat are" : " is") + " on new tracks. Files: Zone Studios/Voice Cloner. The vocal file is labelled \"AI voice\".");
    }

    void saveLogger()
    {
        auto f = AudioLogger::save (st);
        if (f == File()) { if (st.notify) st.notify ("Audio Logger: nothing was playing in the last 60 seconds."); return; }
        int t = 0; for (auto& c : st.project.clips) t = jmax (t, c.track + 1);
        importAudio (f, jmin (t, kNumPlaylistTracks - 1), 0);
        if (st.notify) st.notify ("Saved the last 60 seconds you played to Recorded/" + f.getFileName() + " and put it on track " + String (jmin (t, kNumPlaylistTracks - 1) + 1) + ".");
    }

    // ------------------------------------------------------------ files
    void closePluginWindows() { mixer.closeAllEditors(); }
    void newFromTemplate (const String& name, std::function<void()> then = nullptr)
    {
        if (! confirmSessionReplace ([this, name, then] { newFromTemplate (name, then); })) return;
        if (name.startsWith ("file:"))
        {
            const File f (name.fromFirstOccurrenceOf ("file:", false, false));
            const ScopedValueSetter<bool> svs (replaceConfirmed, true);
            openFile (f);
            if (st.project.file == f)
            {
                st.project.file = File(); st.project.name = "Untitled"; st.project.info.title = {};
                st.recentFiles.removeString (f.getFullPathName()); st.saveSettings();
                if (st.notify) st.notify ("New project from your template \"" + f.getFileNameWithoutExtension() + "\".");
                refreshTop();
            }
            if (then) then();
            return;
        }
        st.engine.stop();
        closePluginWindows();
        ProjectIO::applyTemplate (st, name);
        st.engine.position = 0; st.engine.songMode = false; st.engine.armedTrack = -1;
        start.setVisible (false);
        rackPanel.showAt (defaultRect (0));
        refreshTop();
        if (then) then();
    }
    static String appVersion() { return JUCEApplicationBase::getInstance() != nullptr ? JUCEApplicationBase::getInstance()->getApplicationVersion() : String ("0"); }
    void checkForUpdates (bool asked)
    {
        auto sp = Component::SafePointer<MainComponent> (this);
        updates::check ([sp, asked] (updates::Release r)
        {
            if (sp == nullptr) return;
            if (r.ok && updates::isNewer (r.version, appVersion())) { if (asked || r.version != sp->st.skippedVersion) sp->updateCard.show (r, appVersion()); }
            else if (asked && sp->st.notify) sp->st.notify (r.ok ? "You have the newest version (" + appVersion() + ")." : String ("Couldn't check for a new version. Are you online?"));
        });
    }
    UpdateCard updateCard;
    void saveFailed() { messageBox (MessageBoxIconType::WarningIcon, "Your project was NOT saved", "Something couldn't be written, maybe because the disk is full or the folder is read-only. Your last saved version is untouched. Free some space or use Save As to pick another folder."); }
    void saveProject (bool saveAs, std::function<void (bool)> then = nullptr)
    {
        if (st.project.file != File() && ! saveAs)
        {
            const bool ok = ProjectIO::save (st, st.project.file);
            if (! ok) saveFailed();
            else if (st.notify) st.notify ("Saved " + st.project.file.getFileName() + " (backup kept in Backup/)");
            repaint(); if (then) then (ok);
            return;
        }
        chooser = std::make_unique<FileChooser> ("Save your project", AppState::projectsDir().getChildFile (st.project.name + ".zsp"), "*.zsp");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this, then] (const FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == File()) { if (then) then (false); return; }
            const bool ok = ProjectIO::save (st, f.withFileExtension ("zsp"));
            if (! ok) saveFailed();
            else if (st.notify) st.notify ("Saved " + f.getFileName());
            repaint(); if (then) then (ok);
        });
    }
    void openProject()
    {
        chooser = std::make_unique<FileChooser> ("Open a project", AppState::projectsDir(), "*.zsp");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) openFile (fc.getResult()); });
    }
    // in a live session, opening another project replaces it for everyone - ask first
    bool confirmSessionReplace (std::function<void()> go)
    {
        if (replaceConfirmed) return true;
        if (! collab.inSession())
        {
            // no application object = the tests, which drive this without anyone there to answer
            if (! st.dirty || JUCEApplicationBase::getInstance() == nullptr) return true;
            AlertWindow::showYesNoCancelBox (MessageBoxIconType::QuestionIcon, "Save this project first?",
                                             "\"" + st.project.name + "\" has changes that aren't saved. They will be lost if you don't save.", "Save", "Don't Save", "Cancel", nullptr,
                                             ModalCallbackFunction::create ([sp = Component::SafePointer<MainComponent> (this), go] (int r)
            {
                if (sp == nullptr || r == 0) return;
                auto proceed = [sp, go] { if (sp != nullptr) { const ScopedValueSetter<bool> svs (sp->replaceConfirmed, true); go(); } };
                if (r == 2) proceed();
                else sp->saveAndThen ([proceed] (bool ok) { if (ok) proceed(); });
            }));
            return false;
        }
        AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "You're in a live session",
                                      "Opening another project replaces the session's project for everyone in it. Leave the session first if you only want to open it for yourself.",
                                      "Replace for everyone", "Cancel", nullptr,
                                      ModalCallbackFunction::create ([this, go] (int r) { if (r == 1) { replaceConfirmed = true; go(); replaceConfirmed = false; } }));
        return false;
    }
    bool replaceConfirmed = false;
    Array<File> userTemplates;

    void saveAsTemplate()
    {
        Presets::askName ("Save as template", "Saves this project (sounds, mixer, effects, patterns) as a starting point for new songs.", st.project.name == "Untitled" ? String ("My template") : st.project.name,
                          [this] (const String& n)
        {
            auto f = Presets::uniqueFile (Presets::templatesDir(), n, ".zsp");
            Presets::saveWithOverwriteCheck (f, [this, f]
            {
                const bool ok = ProjectIO::saveTemplate (st, f);
                ++st.presetsVersion; st.sendChangeMessage();
                if (st.notify) st.notify (ok ? "Saved template \"" + f.getFileNameWithoutExtension() + "\" - it's on the start screen, in FILE > New from template and in the Browser." : "Couldn't save the template.");
            });
        });
    }

    // double-clicked in the Browser (or dropped): presets and FL Studio files
    void openPresetFile (const File& f)
    {
        if (f.hasFileExtension ("zch"))
        {
            Channel c = AppState::makeDrum (DrumKind::Kick);
            if (Presets::loadChannel (f, c)) { st.addChannel (c); loadInstruments(); rackPanel.showAt (defaultRect (0)); if (st.notify) st.notify ("Added \"" + f.getFileNameWithoutExtension() + "\" as a new channel."); }
            else if (st.notify) st.notify ("That isn't a Zone Studios channel preset.");
        }
        else if (f.hasFileExtension ("zmx"))
        {
            Presets::Chain ch;
            const int t = st.selectedMixer;
            if (Presets::readMixerChain (f, ch)) { st.checkpoint(); Presets::applyMixerChain (st, t, ch, false); mixerPanel.showAt (defaultRect (2));
                                                    if (st.notify) st.notify ("Loaded effect chain \"" + f.getFileNameWithoutExtension() + "\" on " + st.project.mixer[(size_t) t]->name + "."); }
        }
        else if (f.hasFileExtension ("fst")) importFLPreset (f, st.selectedMixer);
        else if (f.hasFileExtension ("zpp"))
        {
            const int t = st.selectedMixer;
            auto& mt = *st.project.mixer[(size_t) t];
            int found = -1;
            for (int s = 0; s < kSlotsPerTrack && found < 0; ++s) if (mt.slots[(size_t) s] != nullptr && Presets::pluginDir (mt.slots[(size_t) s]->getName()) == f.getParentDirectory()) found = s;
            if (found < 0) for (int s = 0; s < kSlotsPerTrack && found < 0; ++s) if (mt.slots[(size_t) s] != nullptr) found = s;
            if (found >= 0) mixer.loadPluginPreset (t, found, f);
            else if (st.notify) st.notify ("Select a mixer track that has the effect on it first, then double-click the preset.");
        }
        else if (f.hasFileExtension ("flp")) importFLProject (f);
    }
    void importFLProject (const File& f)
    {
        if (! confirmSessionReplace ([this, f] { importFLProject (f); })) return;
        closePluginWindows();
        fl::Report rep; String err;
        if (! fl::importProject (st, f, rep, err))
        {
            messageBox (MessageBoxIconType::WarningIcon, "Couldn't import", err);
            return;
        }
        start.setVisible (false);
        st.engine.position = 0; st.engine.songMode = ! st.project.clips.empty();
        refreshTop();
        playlist.toFront (false);
        st.loadChannelPlugins ([this, rep] (const StringArray& missing)
        {
            auto r = rep;
            for (auto& m : missing) if (m.contains ("didn't start")) r.notes.add (m);
            showImportReport ("Imported from FL Studio", r);
        });
    }
    void showImportReport (const String& title, const fl::Report& rep)
    {
        const auto text = platformText (rep.summary());
        if (text.isEmpty()) return;
        auto* aw = new AlertWindow (title, {}, MessageBoxIconType::InfoIcon);
        auto* ed = new TextEditor();
        ed->setMultiLine (true); ed->setReadOnly (true); ed->setScrollbarsShown (true);
        ed->setText (text, false); ed->setSize (620, jlimit (120, 420, 22 * (text.length() / 70 + StringArray::fromLines (text).size() + 1)));
        aw->addCustomComponent (ed);
        aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey));
        aw->enterModalState (true, ModalCallbackFunction::create ([ed] (int) { delete ed; }), true);
    }
    void importFLPreset (const File& f, int track)
    {
        fl::Report rep; String err; bool added = false;
        const int kind = fl::presetKind (f);
        const bool ok = kind == 0x40 ? fl::loadInsertPreset (st, track, f, rep, err) : fl::loadPresetAsNew (st, track, f, rep, err, added);
        if (! ok) { if (st.notify) st.notify (err); return; }
        if (added) { loadInstruments(); rackPanel.showAt (defaultRect (0)); }
        else mixerPanel.showAt (defaultRect (2));
        if (st.notify) st.notify ("Loaded FL Studio preset \"" + f.getFileNameWithoutExtension() + "\"" + (added ? " as a new channel." : (kind == 0x40 ? " on " + st.project.mixer[(size_t) track]->name + "." : ".")));
        if (! rep.missing.isEmpty() || ! rep.replaced.isEmpty() || ! rep.notes.isEmpty()) showImportReport ("FL Studio preset", rep);
    }

    void openFile (const File& f)
    {
        if (! confirmSessionReplace ([this, f] { openFile (f); })) return;
        st.engine.stop();
        closePluginWindows();
        // instruments and mixer effects are restored afterwards by loadInstruments(), one at a time
        const bool ok = ProjectIO::load (st, f, nullptr);
        if (! ok) { messageBox (MessageBoxIconType::WarningIcon, "Couldn't open", "That file isn't a Zone Studios project."); return; }
        start.setVisible (false);
        st.engine.position = 0; st.engine.songMode = true;
        refreshTop();
        loadInstruments();
        if (st.projectLayouts && st.project.workspaceXml.isNotEmpty())
            if (auto w = parseXML (st.project.workspaceXml)) applyLayoutXml (*w, true);
    }
    void loadInstruments()
    {
        st.pluginLoadNotes.clear();
        st.loadChannelPlugins ([this] (const StringArray& missing)
        {
            StringArray notInstalled, failed;
            for (auto& m : missing) (m.contains ("didn't start") ? failed : notInstalled).add (m);
            if (! notInstalled.isEmpty() && st.notify) st.notify ("Plugins not installed on this computer: " + notInstalled.joinIntoString (", ") + ". They stay in the project with all their settings, so nothing is lost.");
            if (! failed.isEmpty() && st.notify) st.notify (failed.joinIntoString ("\n"));
            if (! st.pluginLoadNotes.isEmpty())
                messageBox (MessageBoxIconType::InfoIcon, "Plugin settings", st.pluginLoadNotes.joinIntoString ("\n\n"));
        });
    }

    void exportDialog()
    {
        auto* aw = new AlertWindow ("Export", "Render your song to WAV.", MessageBoxIconType::NoIcon);
        aw->addComboBox ("what", { "Master only (one stereo file)", "Master + split stems (every mixer track)", "Split stems only", "Master + the selected mixer track (current)" }, "Render");
        aw->addComboBox ("bits", { "24-bit", "16-bit", "32-bit float" }, "Bit depth");
        aw->addComboBox ("fmt", { "WAV", "FLAC (lossless, smaller)", "OGG (small, for sharing)" }, "File type");
        aw->addComboBox ("range", { "Whole song", "Loop region only" }, "Length");
        aw->addButton ("Choose where...", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
        aw->enterModalState (true, ModalCallbackFunction::create ([this, aw] (int r)
        {
            if (r != 1) return;
            const int what = aw->getComboBoxComponent ("what")->getSelectedItemIndex();
            const int bi = aw->getComboBoxComponent ("bits")->getSelectedItemIndex();
            Engine::ExportOptions opt;
            opt.master = what != 2; opt.stems = what == 1 || what == 2 || what == 3;
            if (what == 3) opt.onlyTrack = st.selectedMixer;
            const int bits = bi == 1 ? 16 : (bi == 2 ? 32 : 24);
            const int fi = aw->getComboBoxComponent ("fmt")->getSelectedItemIndex();
            opt.ext = fi == 1 ? "flac" : (fi == 2 ? "ogg" : "wav");
            if (aw->getComboBoxComponent ("range")->getSelectedItemIndex() == 1 && st.engine.loopEnd > st.engine.loopStart) { opt.from = st.engine.loopStart; opt.to = st.engine.loopEnd; }
            chooser = std::make_unique<FileChooser> ("Export your song", AppState::renderedDir().getChildFile (st.project.name + "." + opt.ext), "*." + opt.ext);
            chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this, opt, bits] (const FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f == File()) return;
                f = f.withFileExtension (opt.ext);
                st.engine.stop();
                auto stems = f.getSiblingFile (f.getFileNameWithoutExtension() + " Stems");
                exportJob = std::make_unique<ExportJob> (st.engine, f, stems, opt, bits);
                exportJob->launchThread();
                Timer::callAfterDelay (300, [this, f, opt, stems] { waitForExport (opt.master ? f : stems); });
            });
        }), true);
    }
    void waitForExport (File f)
    {
        if (exportJob == nullptr) return;
        if (exportJob->isThreadRunning()) { Timer::callAfterDelay (300, [this, f] { waitForExport (f); }); return; }
        const bool ok = exportJob->ok;
        exportJob.reset();
        if (ok) { if (st.notify) st.notify ("Exported " + f.getFileName()); f.revealToUser(); }
        else messageBox (MessageBoxIconType::WarningIcon, "Export failed", "Couldn't write " + f.getFullPathName());
    }

    void showAudioSettings()
    {
        auto* sel = new AudioDeviceSelectorComponent (st.deviceManager, 0, 2, 2, 2, true, false, true, false);
        sel->setSize (560, 460);
        DialogWindow::LaunchOptions o;
        o.content.setOwned (sel);
        o.dialogTitle = "Audio: choose your mic (input) and headphones (output)";
        o.dialogBackgroundColour = col::panel;
        o.escapeKeyTriggersCloseButton = true; o.useNativeTitleBar = true; o.resizable = false;
        o.launchAsync();
    }
    static File runningFlag() { return AppState::appDataDir().getChildFile ("running.flag"); }
    static File autosaveFile() { auto d = AppState::appDataDir().getChildFile ("Autosave"); d.createDirectory(); return d.getChildFile ("autosave.zsp"); }
    static File deviceStateFile() { return AppState::appDataDir().getChildFile ("audio-device.xml"); }
    std::unique_ptr<XmlElement> loadDeviceState() { return XmlDocument::parse (deviceStateFile()); }
    void saveDeviceState() { if (auto x = st.deviceManager.createStateXml()) x->writeTo (deviceStateFile()); }

    void showShortcuts()
    {
        DialogWindow::LaunchOptions o;
        o.content.setOwned (new ShortcutEditor (keymap, [this] { return allCommands(); }));
        o.dialogTitle = "Keyboard shortcuts"; o.dialogBackgroundColour = col::bg; o.useNativeTitleBar = true; o.resizable = true;
        o.componentToCentreAround = this;
        o.launchAsync();
    }

    // ------------------------------------------------------------ tutorials
    void showTutorialMenu()
    {
        PopupMenu m;
        m.addSectionHeader ("Learn Zone Studios");
        auto lessons = makeLessons();
        for (int i = 0; i < (int) lessons.size(); ++i) m.addItem (i + 1, String (i + 1) + ". " + lessons[(size_t) i].name + "  -  " + lessons[(size_t) i].blurb);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&tutorialsB), [this] (int r) { if (r > 0) startLesson (r - 1); });
    }
    void startLesson (int i)
    {
        auto lessons = makeLessons();
        if (! isPositiveAndBelow (i, (int) lessons.size())) return;
        start.setVisible (false);
        tutorial.start (lessons[(size_t) i]);
        tutorial.toFront (false);
    }
    int countNotes (int channel) { if (auto* v = st.currentPattern().channelNotes (channel)) return (int) v->size(); return 0; }
    int findDrum (DrumKind k) { for (int i = 0; i < (int) st.project.channels.size(); ++i) { auto& c = st.project.channels[(size_t) i]; if (c.type == InstType::Drum && c.drum == k) return i; } return -1; }

    std::vector<Lesson> makeLessons()
    {
        std::vector<Lesson> L;
        auto show = [this] (int w) { return [this, w] { FloatingPanel* ps[] = { &rackPanel, &pianoPanel, &mixerPanel, &loopPanel, &assistantPanel }; ps[w]->showAt (defaultRect (w)); }; };
        auto bpm0 = std::make_shared<double> (0.0);
        auto clips0 = std::make_shared<int> (-1);

        { Lesson l; l.name = "Your first beat"; l.blurb = "drums in 5 minutes";
          l.steps.push_back ({ "Open the Channel Rack", "Click this button (or press F6). The Channel Rack is where beats are made: each row is a sound, each box is a 16th note.", "winRack", [this] { return rackPanel.isVisible(); }, nullptr });
          l.steps.push_back ({ "Add a kick drum", "Press + ADD SOUND, then Drums > Kick. The kick is the deep thump that drives the beat.", "addSound", [this] { return findDrum (DrumKind::Kick) >= 0; }, show (0) });
          l.steps.push_back ({ "Place 4 kicks", "Click boxes 1, 5, 9 and 13 on the Kick row (the first box of each group of 4).", "channelRack", [this] { const int k = findDrum (DrumKind::Kick); return k >= 0 && countNotes (k) >= 4; }, show (0) });
          l.steps.push_back ({ "Add a clap", "+ ADD SOUND > Drums > Clap, then light boxes 5 and 13 on its row. Claps on 2 and 4 make it groove.", "addSound", [this] { const int k = findDrum (DrumKind::Clap); return k >= 0 && countNotes (k) >= 2; }, show (0) });
          l.steps.push_back ({ "Press play", "Press PLAY (or Space). The pattern loops while you keep building.", "playButton", [this] { return st.engine.playing.load(); }, nullptr });
          l.steps.push_back ({ "Add hi-hats", "Add a Hi-Hat and click-drag across its row - dragging paints boxes on or off.", "addSound", [this] { const int k = findDrum (DrumKind::HiHat); return k >= 0 && countNotes (k) >= 4; }, show (0) });
          l.steps.push_back ({ "Change the tempo", "Drag the BPM display up or down. Trap is usually ~140, R&B ~90.", "bpm", [this, bpm0] { if (*bpm0 == 0) *bpm0 = st.project.bpm; return std::abs (st.project.bpm - *bpm0) > 0.5; }, nullptr });
          l.steps.push_back ({ "Bonus: swing + velocity", "Turn SWING for bounce, and click the graph icon to set how hard each step hits. Right-click a sound's name for more.", "channelRack", nullptr, show (0) });
          L.push_back (l); }

        { Lesson l; l.name = "Write a melody"; l.blurb = "piano roll, chords, staying in key";
          l.steps.push_back ({ "Add a synth", "In the Channel Rack press + ADD SOUND > Synths and pick one.", "addSound", [this] { for (auto& c : st.project.channels) if (c.type == InstType::Synth) return true; return false; }, show (0) });
          l.steps.push_back ({ "Open the Piano Roll", "Click this (or F7). Up/down is pitch, left/right is time.", "winPiano", [this] { return pianoPanel.isVisible(); }, nullptr });
          l.steps.push_back ({ "Pick your key", "Choose a key and scale - e.g. B and Major. Notes in your key light up red.", "prScale", [this] { return st.project.scale != 0; }, show (1) });
          l.steps.push_back ({ "Draw 4 notes", "Pick your synth here, then click in the grid. SNAP TO KEY keeps every note in key. Drag a note's right edge to make it longer.", "prChannel",
                               [this] { const int s = st.selectedChannel; return isPositiveAndBelow (s, (int) st.project.channels.size()) && st.project.channels[(size_t) s].type == InstType::Synth && countNotes (s) >= 4; }, show (1) });
          l.steps.push_back ({ "Chords in one click", "Try the Chord menu (e.g. In-key triad) - every click now places a whole chord. The CHORD readout names what you wrote.", "pianoRoll", nullptr, show (1) });
          l.steps.push_back ({ "Write a progression", "Press PROGRESSION..., pick one and tick Bassline mode to have the 808 follow your chords.", "pianoRoll", nullptr, show (1) });
          L.push_back (l); }

        { Lesson l; l.name = "Record your vocals with ZoneTune"; l.blurb = "mic + autotune";
          l.steps.push_back ({ "Choose your microphone", "Click here and pick your mic/interface as input and your headphones as output. Use headphones so the beat doesn't bleed into the mic.", "settingsButton", nullptr, nullptr });
          l.steps.push_back ({ "Arm the Vocals track", "In the Playlist, click the small round dot at the top-right of the 'Vocals' track header. Your mic now plays through Insert 2.", "arrangeGrid", [this] { return st.engine.armedTrack.load() == 2; }, nullptr });
          l.steps.push_back ({ "Add ZoneTune", "In the Mixer, Insert 2 is selected. Click Slot 1 and choose ZoneTune (or 'Find ZoneTune on this Mac' first). Use its Low Latency or Live mode while recording.", "slot2_0",
                               [this] { for (auto& s : st.project.mixer[2]->slots) if (s != nullptr) return true; return false; }, [this] { st.selectedMixer = 2; st.sendChangeMessage(); mixerPanel.showAt (defaultRect (2)); } });
          l.steps.push_back ({ "Set ZoneTune's key", "In ZoneTune set the same key as your song (" + keyNames()[st.project.key] + " " + scaleNames()[st.project.scale] + "). Sing a little - you'll hear yourself tuned.", "", nullptr, nullptr });
          l.steps.push_back ({ "Record", "Press REC (or R). The beat plays and your voice is recorded. Press it again or Space to stop.", "recordButton",
                               [this, clips0] { if (*clips0 < 0) *clips0 = (int) st.project.clips.size(); return (int) st.project.clips.size() > *clips0; }, nullptr });
          l.steps.push_back ({ "That's a take!", "Your vocal is the new clip in the Playlist. Click its corner for gain, fades and pitch. Switch ZoneTune to Studio mode for the smoothest result when mixing.", "arrangeGrid", nullptr, nullptr });
          L.push_back (l); }

        { Lesson l; l.name = "Arrange your song"; l.blurb = "patterns into a full track";
          l.steps.push_back ({ "The Playlist", "This is your song's timeline. Each block is a pattern (or audio). Click empty space to place the current pattern; right-click deletes.", "arrangeGrid",
                               [this, clips0] { if (*clips0 < 0) *clips0 = (int) st.project.clips.size(); return (int) st.project.clips.size() >= *clips0 + 2; }, nullptr });
          l.steps.push_back ({ "Song mode", "Switch PAT to SONG so PLAY plays the whole Playlist.", "songMode", [this] { return st.engine.songMode.load(); }, nullptr });
          l.steps.push_back ({ "A new section", "Press + next to the pattern name to make a new pattern for a hook or breakdown, build it in the Channel Rack, then place it later in the song.", "newPattern", nullptr, nullptr });
          l.steps.push_back ({ "Automation", "ADD > Automation clip makes a curve that moves a fader or knob over time - great for filter sweeps and fades.", "arrangeGrid", nullptr, nullptr });
          L.push_back (l); }

        { Lesson l; l.name = "Mix & export"; l.blurb = "balance it and share it";
          l.steps.push_back ({ "The Mixer", "Open the Mixer (F9). Every sound has its own insert. Pull down anything too loud - start with drums and 808.", "winMixer", [this] { return mixerPanel.isVisible(); }, nullptr });
          l.steps.push_back ({ "Watch the master", "Keep the Master meter out of the orange. Add Zone Limiter on the Master for loudness.", "strip0", nullptr, show (2) });
          l.steps.push_back ({ "Export", "Press this to render a WAV - or split stems to send to an engineer. SAVE (Cmd+S) keeps the project and a backup.", "exportButton", nullptr, nullptr });
          L.push_back (l); }

        { Lesson l; l.name = "Tools that do the work"; l.blurb = "Loop Starter, Assistant, Audio Logger";
          l.steps.push_back ({ "Loop Starter", "Open the Loop Starter, pick a genre and ROLL THE DICE. It writes a whole beat from your sound pack. KEEP IT when you like one.", "winLoop", [this] { return loopPanel.isVisible(); }, nullptr });
          l.steps.push_back ({ "Zone Assistant", "Open the Assistant and type things like \"lower the 808 by 6 dB\" or \"add reverb to vocals\".", "winAssistant", [this] { return assistantPanel.isVisible(); }, nullptr });
          l.steps.push_back ({ "Audio Logger", "Played something great without recording? This button saves the last 60 seconds you heard and drops it in the Playlist.", "winLogger", nullptr, nullptr });
          L.push_back (l); }
        return L;
    }

    // ------------------------------------------------------------ members (order matters: state first)
    ZoneLAF laf;
    AppState st;
    MenuBarComponent menuBar;
    IconButton playB { art::Play, "Play / pause (Space)" }, stopB { art::Stop, "Stop and go back to the start" },
               recB { art::Record, "Record (R): your mic onto the armed track and your MIDI keyboard into the pattern" },
               metroB { art::Metronome, "Metronome click" }, undoB { art::Undo, "Undo (Cmd+Z)" }, redoB { art::Redo, "Redo (Shift+Cmd+Z)" },
               saveB { art::Browser, "Save (Cmd+S) - also keeps a backup" }, exportB { art::Wave, "Export your song as WAV or stems (Cmd+E)" },
               winPlaylist { art::Playlist, "Playlist (F5): arrange your song" }, winRack { art::ChannelRack, "Channel Rack (F6): make beats" },
               winPiano { art::PianoRoll, "Piano Roll (F7): melodies and chords" }, winMixer { art::Mixer, "Mixer (F9): levels and effects" },
               winBrowser { art::Browser, "Browser (F8): sounds, plugins, projects" }, winPlugins { art::Plugins, "Plugin manager: scan your AU / VST3 plugins" },
               winLoop { art::LoopStarter, "Loop Starter: roll a beat in any genre" }, winAssistant { art::Assistant, "Zone Assistant (Cmd+K): type what you want done" },
               winLogger { art::Logger, "Audio Logger (Cmd+L): save the last 60 seconds you played" }, micB { art::Mic, "Hear your mic while recording (input monitoring)" },
               tutorialsB { art::Help, "Tutorials: learn step by step" }, settingsB { art::Gear, "Audio settings: pick your mic and headphones" },
               winLive { art::People, "Live Session: make music together with someone online, in real time" };
    TextButton newPatB { "+" };
    ComboBox patternBox;
    Slider masterVol;
    MiniKnob masterPitch { true };
    Browser browser;
    Workspace workspace;
    PlaylistView playlist;
    ChannelRack rack;
    PianoRollView piano;
    MixerView mixer;
    LoopStarter loopStarter;
    ZoneAssistant assistant;
    KeyboardPanel keyboard;
    TypingKeyboard typing { st };
    TypingKeysBar typingBar { st, typing };
    AudioEditor editor;
    std::unique_ptr<SamplerEditor> samplerEditor;
    FloatingPanel browserPanel { "Browser", art::Browser }, samplerPanel { "Sampler", art::Wave };
    FloatingPanel rackPanel { "Channel Rack", art::ChannelRack }, pianoPanel { "Piano Roll", art::PianoRoll }, mixerPanel { "Mixer", art::Mixer },
                  loopPanel { "Loop Starter", art::LoopStarter }, assistantPanel { "Zone Assistant", art::Assistant }, keysPanel { "Keyboard", art::PianoRoll }, editPanel { "Zone Edit - audio editor", art::Wave },
                  livePanel { "Live Session", art::People }, padsPanel { "Drum Pads", art::ChannelRack }, voicePanel { "Voice Cloner", art::Mic };
    VoiceCloner voiceCloner { st };
    DrumPads pads { st };
    CollabClient collab { st };
    CollabPanel collabPanel { st, collab };
    PeopleDots peopleDots { collab };
    TempoDisplay tempo;
    TimeDisplay timeDisp;
    Scope scope;
    CpuRam cpu;
    PatSongSwitch patSong;
    TutorialOverlay tutorial;
    StartScreen start;
    std::unique_ptr<FileChooser> chooser;
    std::unique_ptr<ExportJob> exportJob;
    std::vector<float> take;
    std::vector<Engine::MidiRec> midiTake;
    KeyMap keymap;
    CommandPalette palette;
    std::vector<int> shortcutIds; int shortcutIdsVersion = -1;
    double recLoopA = 0, recLoopB = 0;
    Component::SafePointer<Component> hovered;
    String hint, hoverHelp;
    uint32 hintTime = 0, lastAutosave = 0;
    bool wasRecording = false, lastDirty = false;
    int takeCount = 0, tick = 0, hintX = 900, coilNameX = 900;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

} // namespace zs
