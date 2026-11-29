// Zone Studios - "Typing keyboard to piano": play the selected instrument (built-in, sampler, drums, AU / VST3
// like Serum 2) with the computer keyboard, no MIDI controller needed.
//
// Layout (same idea as FL Studio's, two octaves):
//    upper row   Q 2 W 3 E R 5 T 6 Y 7 U I 9 O 0 P     -> starts one octave above the lower row
//    lower row   Z S X D C V G B H N J M , L . ; /     -> starts at the chosen octave
//    [ / ]  octave down / up
// Notes go through the engine's pad FIFO with the channel they were started on, so switching instruments while a
// key is held never leaves a stuck note, and they're recorded into the pattern exactly like MIDI-keyboard notes.
#pragma once
#include "AppState.h"
#include "Art.h"

namespace zs
{

class TypingKeyboard : public KeyListener, private Timer
{
public:
    explicit TypingKeyboard (AppState& s) : st (s) {}
    ~TypingKeyboard() override { allNotesOff(); }

    // semitones above the lower row's C for a key, or -1
    static int offsetFor (juce_wchar c)
    {
        c = CharacterFunctions::toLowerCase (c);
        static const char* lower = "zsxdcvgbhnjm,l.;/";
        static const char* upper = "q2w3er5t6y7ui9o0p";
        for (int i = 0; lower[i] != 0; ++i) if ((juce_wchar) lower[i] == c) return i;
        for (int i = 0; upper[i] != 0; ++i) if ((juce_wchar) upper[i] == c) return 12 + i;
        return -1;
    }
    static bool isNoteOrOctaveKey (const KeyPress& k)
    {
        if (k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown() || k.getModifiers().isAltDown()) return false;
        const auto c = k.getTextCharacter();
        return offsetFor (c) >= 0 || c == '[' || c == ']';
    }
    // other windows (Playlist / Piano Roll tool letters...) step aside for these keys while typing mode is on
    static bool owns (const AppState& s, const KeyPress& k) { return s.typingKeyboard && isNoteOrOctaveKey (k); }

    // ---- settings (saved with the app's settings)
    int lowestNote() const { return jlimit (0, 108, 12 * (st.typingOctave + 1)); }
    String octaveName() const { return MidiMessage::getMidiNoteName (lowestNote(), true, true, 3); }
    void setOctave (int o) { st.typingOctave = jlimit (0, 8, o); st.saveSettings(); changed(); }
    void setVelocity (int v) { st.typingVelocity = jlimit (1, 127, v); st.saveSettings(); changed(); }
    void setEnabled (bool on)
    {
        if (! on) allNotesOff();
        st.typingKeyboard = on; st.saveSettings(); changed();
        if (st.notify) st.notify (on ? "Typing keyboard ON: Z-M and Q-P play " + targetName() + ".  [ ] = octave.  Click the button again to type shortcuts."
                                     : "Typing keyboard off: letter keys are shortcuts again.");
    }
    bool isEnabled() const { return st.typingKeyboard; }
    int target() const { return st.selectedChannel; }
    String targetName() const
    {
        return isPositiveAndBelow (target(), (int) st.project.channels.size()) ? st.project.channels[(size_t) target()].name : String ("no instrument");
    }
    // pitch for a key offset, snapped into the project's scale when that option is on
    int pitchFor (int offset) const
    {
        int p = lowestNote() + offset;
        if (st.typingSnapToScale && st.project.scale != 0)
        {
            const int mask = scaleMask (st.project.key, st.project.scale);
            for (int d = 0; d < 12 && ! inScale (p, mask); ++d) ++p;       // the next note up that's in key
        }
        return jlimit (0, 127, p);
    }

    // ---- key handling
    bool keyPressed (const KeyPress& k, Component*) override
    {
        if (! st.typingKeyboard || ! isNoteOrOctaveKey (k)) return false;
        if (dynamic_cast<TextEditor*> (Component::getCurrentlyFocusedComponent()) != nullptr) return false;   // typing a name
        const auto c = k.getTextCharacter();
        if (c == '[' || c == ']') { setOctave (st.typingOctave + (c == ']' ? 1 : -1)); return true; }
        const int code = k.getKeyCode();
        if (held.count (code) > 0) return true;                           // auto-repeat: the note is already sounding
        const int ch = target();
        if (! isPositiveAndBelow (ch, (int) st.project.channels.size())) return true;
        const int pitch = pitchFor (offsetFor (c));
        held[code] = { ch, pitch };
        st.engine.padHit (ch, pitch, st.typingVelocity / 127.0f, true);
        if (onNote) onNote (pitch, true);
        if (! isTimerRunning()) startTimer (15);                          // watches for the key coming up
        return true;
    }
    bool keyStateChanged (bool, Component*) override { releaseLifted(); return false; }

    void allNotesOff()
    {
        for (auto& [code, n] : held) { st.engine.padHit (n.channel, n.pitch, 0, false); if (onNote) onNote (n.pitch, false); }
        held.clear();
        stopTimer();
    }
    int heldCount() const { return (int) held.size(); }
    std::function<void()> onChange;
    std::function<void (int pitch, bool on)> onNote;     // lights the on-screen keyboard
    // tests: pretend which keys are physically down
    std::function<bool (int keyCode)> isKeyDown = [] (int code) { return KeyPress::isKeyCurrentlyDown (code); };

private:
    struct Held { int channel, pitch; };
    void releaseLifted()
    {
        for (auto it = held.begin(); it != held.end();)
        {
            if (! isKeyDown (it->first))
            {
                st.engine.padHit (it->second.channel, it->second.pitch, 0, false);
                if (onNote) onNote (it->second.pitch, false);
                it = held.erase (it);
            }
            else ++it;
        }
        if (held.empty()) stopTimer();
    }
    void timerCallback() override { releaseLifted(); }
    void changed() { if (onChange) onChange(); }
    AppState& st;
    std::map<int, Held> held;
};

// the strip in the toolbar: on/off, octave, velocity, and what it plays
class TypingKeysBar : public Component, private ChangeListener
{
public:
    TypingKeysBar (AppState& s, TypingKeyboard& t) : st (s), tk (t)
    {
        addAndMakeVisible (toggle); addAndMakeVisible (octDown); addAndMakeVisible (octUp); addAndMakeVisible (vel);
        toggle.setClickingTogglesState (false);
        toggle.onClick = [this] { tk.setEnabled (! tk.isEnabled()); };
        setHelp (toggle, "Typing keyboard to piano: play the selected instrument with your computer keys (Z-M and Q-P rows). While it's on, letter keys play notes instead of shortcuts.");
        octDown.onClick = [this] { tk.setOctave (st.typingOctave - 1); }; setHelp (octDown, "Octave down  ( [ )");
        octUp.onClick = [this] { tk.setOctave (st.typingOctave + 1); };   setHelp (octUp, "Octave up  ( ] )");
        vel.setSliderStyle (Slider::LinearBar); vel.setRange (1, 127, 1); vel.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        vel.setValue (st.typingVelocity, dontSendNotification);
        vel.onValueChange = [this] { tk.setVelocity ((int) vel.getValue()); };
        vel.setWantsKeyboardFocus (false); toggle.setWantsKeyboardFocus (false); octDown.setWantsKeyboardFocus (false); octUp.setWantsKeyboardFocus (false);
        setHelp (vel, "Velocity of the notes you type (how hard they're hit)");
        st.addChangeListener (this);
        tk.onChange = [this] { refresh(); };
        refresh();
    }
    ~TypingKeysBar() override { st.removeChangeListener (this); }
    void refresh() { toggle.setToggleState (tk.isEnabled(), dontSendNotification); vel.setValue (st.typingVelocity, dontSendNotification); repaint(); }
    void resized() override
    {
        auto r = getLocalBounds();
        toggle.setBounds (r.removeFromLeft (getHeight() + 2).reduced (1, 0));
        r.removeFromLeft (4);
        octDown.setBounds (r.removeFromLeft (18).reduced (0, 3));
        octArea = r.removeFromLeft (32);
        octUp.setBounds (r.removeFromLeft (18).reduced (0, 3));
        r.removeFromLeft (4);
        vel.setBounds (r.removeFromLeft (44).reduced (0, (getHeight() - 10) / 2));
        targetArea = r.withTrimmedLeft (6);
    }
    void paint (Graphics& g) override
    {
        g.setColour (tk.isEnabled() ? col::accent : tok::textMuted); g.setFont (tok::font (tok::fsSmall, true));
        g.drawText (tk.octaveName(), octArea, Justification::centred);
        g.setColour (tk.isEnabled() ? tok::text : tok::textFaint); g.setFont (tok::font (tok::fsCaption));
        g.drawFittedText ((tk.isEnabled() ? "plays " : "off - ") + tk.targetName(), targetArea, Justification::centredLeft, 2);
    }
    IconButton toggle { art::PianoRoll, "Typing keyboard to piano" };
private:
    struct Small : public Button
    {
        explicit Small (bool up) : Button ({}), isUp (up) {}
        bool isUp;
        void paintButton (Graphics& g, bool over, bool) override
        {
            auto r = getLocalBounds().toFloat();
            if (over) { g.setColour (tok::surface4); g.fillRoundedRectangle (r, tok::radiusSm); }
            g.setColour (over ? tok::text : tok::textMuted);
            auto c = r.withSizeKeepingCentre (7, 7);
            Path p;
            if (isUp) p.addTriangle (c.getX(), c.getBottom(), c.getRight(), c.getBottom(), c.getCentreX(), c.getY());
            else p.addTriangle (c.getX(), c.getY(), c.getRight(), c.getY(), c.getCentreX(), c.getBottom());
            g.fillPath (p);
        }
    };
    void changeListenerCallback (ChangeBroadcaster*) override { repaint(); }   // selected instrument changed
    AppState& st; TypingKeyboard& tk;
    Small octDown { false }, octUp { true };
    Slider vel;
    Rectangle<int> octArea, targetArea;
};

} // namespace zs
