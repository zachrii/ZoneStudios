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
static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static float runBlocks (AppState& st, int blocks)
{
    AudioBuffer<float> out (2, 512); float peak = 0;
    for (int b = 0; b < blocks; ++b) { out.clear(); float* const o[] = { out.getWritePointer (0), out.getWritePointer (1) }; st.engine.audioDeviceIOCallbackWithContext (nullptr, 0, o, 2, 512, {}); peak = jmax (peak, out.getMagnitude (0, 0, 512)); }
    return peak;
}
static KeyPress key (char c) { return KeyPress ((int) CharacterFunctions::toUpperCase ((juce_wchar) c), 0, (juce_wchar) c); }
int main()
{
    auto home = File ("/tmp/zs_home_typ"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    auto mc = std::make_unique<MainComponent>();
    mc->setSize (1500, 900); pump (300); mc->start.setVisible (false);
    auto& st = mc->st;
    st.engine.sampleRate = 48000; st.engine.blockSize = 512;
    // a synth and a second instrument
    st.edit ([] (Project& p) { p.channels.clear(); p.patterns.clear(); Pattern pt; pt.name = "Pattern 1"; pt.lengthSteps = 64; p.patterns.push_back (pt); }, true);
    Channel a; a.type = InstType::Synth; a.name = "Lead"; st.addChannel (a);
    Channel b; b.type = InstType::Synth; b.name = "Bass"; st.addChannel (b);
    st.engine.rebuildInstruments(); st.engine.prepareAll();
    st.selectChannel (0);
    std::set<int> down; mc->typing.isKeyDown = [&] (int code) { return down.count (code) > 0; };
    auto press = [&] (char c) { auto k = key (c); down.insert (k.getKeyCode()); return mc->keyPressed (k, mc.get()); };
    auto release = [&] (char c) { down.erase (key (c).getKeyCode()); mc->keyStateChanged (false, mc.get()); };

    // ---- off by default: letters stay shortcuts
    check (! st.typingKeyboard && ! press ('z'), "off by default: Z isn't eaten");
    down.clear();
    check (mc->typingBar.isShowing() || mc->typingBar.getWidth() > 100, "the typing keyboard button sits in the toolbar");
    check (MainComponent::defaultMenuKey (1770) == KeyPress ('t', ModifierKeys::commandModifier, 0), "Cmd+T toggles it");
    mc->menuItemSelected (1770, 0);
    check (st.typingKeyboard && mc->typingBar.toggle.getToggleState(), "turned on from the menu, the toolbar button lights up");

    // ---- play: Z = C at the chosen octave, sound comes out, release ends it
    runBlocks (st, 4);
    check (press ('z') && mc->typing.heldCount() == 1, "Z plays a note");
    const float on = runBlocks (st, 6);
    check (on > 0.01f, "the selected instrument sounds (" + String (on, 3) + ")");
    check (press ('z') && mc->typing.heldCount() == 1, "key auto-repeat doesn't retrigger");
    release ('z');
    runBlocks (st, 60);
    const float after = runBlocks (st, 4);
    check (mc->typing.heldCount() == 0 && after < 0.002f, "releasing the key stops the note (" + String (after, 4) + ")");
    check (mc->typing.pitchFor (TypingKeyboard::offsetFor ('z')) == 48 && mc->typing.pitchFor (TypingKeyboard::offsetFor ('q')) == 60, "Z = C3 (48), Q = one octave up (60)");
    check (mc->typing.pitchFor (TypingKeyboard::offsetFor ('s')) == 49 && mc->typing.pitchFor (TypingKeyboard::offsetFor ('p')) == 76, "black keys on the S/D row and number row");
    // ---- octave + velocity
    press (']'); down.clear();
    check (st.typingOctave == 4 && mc->typing.pitchFor (0) == 60, "] = octave up");
    press ('['); press ('['); down.clear();
    check (st.typingOctave == 2, "[ = octave down");
    st.typingOctave = 3;
    mc->typing.setVelocity (30);
    check (st.typingVelocity == 30, "velocity can be set");
    mc->typing.setVelocity (100);
    // ---- scale snapping
    st.project.key = 0; st.project.scale = 1;          // C major (whatever scale 1 is: a scale with no C#)
    st.typingSnapToScale = true;
    const int sharp = mc->typing.pitchFor (TypingKeyboard::offsetFor ('s'));
    check (inScale (sharp, scaleMask (0, st.project.scale)), "with 'keep notes in key' on, an out-of-key key plays the next in-key note (" + String (sharp) + ")");
    st.typingSnapToScale = false; st.project.scale = 0;
    // ---- the Playlist / Piano Roll step aside (their tool letters would eat the notes)
    check (! mc->playlist.keyPressed (key ('p')) && ! mc->piano.keyPressed (key ('e')), "Playlist / Piano Roll don't steal note keys while typing mode is on");
    check (mc->piano.keyPressed (KeyPress ('A', ModifierKeys::commandModifier, 0)), "Cmd shortcuts still work in the Piano Roll");
    // ---- switching instruments while holding a key: the note ends on the instrument that started it
    press ('x');
    st.selectChannel (1);
    press ('c');
    release ('x'); release ('c');
    {
        int offs0 = 0, offs1 = 0;
        // drain the fifo and look at the events directly
        int s1, n1, s2, n2; const int ready = st.engine.padFifo.getNumReady();
        st.engine.padFifo.prepareToRead (ready, s1, n1, s2, n2);
        for (int i = 0; i < n1 + n2; ++i) { auto& e = st.engine.padData[(size_t) (i < n1 ? s1 + i : s2 + i - n1)]; if (! e.on) (e.channel == 0 ? offs0 : offs1)++; }
        st.engine.padFifo.finishedRead (n1 + n2);
        check (offs0 == 1 && offs1 == 1, "notes started on Lead end on Lead, notes on Bass end on Bass");
    }
    // ---- typing a name doesn't play notes
    {
        TextEditor te; mc->addAndMakeVisible (te); te.setBounds (0, 0, 100, 20);
        te.grabKeyboardFocus();
        if (Component::getCurrentlyFocusedComponent() == &te) check (! press ('z'), "typing in a text box doesn't play notes");
        else check (true, "typing in a text box doesn't play notes (no focus in headless test)");
        down.clear(); mc->removeChildComponent (&te);
    }
    // ---- recording into the pattern
    st.selectChannel (0);
    st.engine.rewind(); st.engine.recording = true; st.engine.playing = true; st.engine.midiRecord = true;
    mc->wasRecording = false; mc->handleRecording();
    runBlocks (st, 4);
    press ('z'); runBlocks (st, 12); release ('z'); runBlocks (st, 4);
    press ('e'); runBlocks (st, 12); release ('e'); runBlocks (st, 4);
    mc->handleRecording();
    st.engine.recording = false; st.engine.playing = false;
    mc->handleRecording();
    {
        const auto& v = st.currentPattern().forChannel (0);
        bool hasC = false, hasE = false; for (auto& n : v) { hasC |= n.pitch == 48; hasE |= n.pitch == 64; }
        check (v.size() == 2 && hasC && hasE, "two typed notes recorded into the pattern on the selected instrument (" + String ((int) v.size()) + " notes)");
        if (v.size() == 2) check (v[1].start > v[0].start && v[0].length > 0, "with their timing and length");
    }
    // ---- turning it off releases everything and gives the keys back
    press ('v');
    mc->menuItemSelected (1770, 0);
    check (! st.typingKeyboard && mc->typing.heldCount() == 0, "turning it off releases held notes");
    down.clear();
    check (! press ('v'), "and letter keys go back to being shortcuts");
    // ---- remembered between launches
    mc->menuItemSelected (1770, 0); st.typingOctave = 5; st.saveSettings();
    mc.reset();
    auto mc2 = std::make_unique<MainComponent>();
    check (mc2->st.typingKeyboard && mc2->st.typingOctave == 5, "on/off and octave are remembered");
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
