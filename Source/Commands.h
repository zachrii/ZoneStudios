// Zone Studios - commands, custom keyboard shortcuts and the command search (Cmd+/ on Mac, Ctrl+/ on Windows).
// Every menu item is a command automatically; shortcuts are stored per user in keymap.xml.
// Defaults use the "command" modifier, which JUCE maps to Cmd on Mac and Ctrl on Windows.
#pragma once
#include "AppState.h"
#include "Theme.h"

namespace zs
{

#if JUCE_MAC
 constexpr bool kIsMac = true;
#else
 constexpr bool kIsMac = false;
#endif

struct CommandInfo
{
    String id;            // "menu:12", "act:play"
    String name, path;    // "Save", "FILE"
    KeyPress defaultKey;
    bool enabled = true, bindable = true;
    std::function<void()> run;
};

// ------------------------------------------------------------------------------------------------ user key map
class KeyMap
{
public:
    explicit KeyMap (File f = AppState::appDataDir().getChildFile ("keymap.xml")) : file (std::move (f)) { load(); }

    // the key for a command: the user's choice, or the default (an explicitly cleared one has none)
    KeyPress keyFor (const String& id, const KeyPress& def) const
    {
        auto it = overrides.find (id);
        return it != overrides.end() ? it->second : def;
    }
    bool isCustom (const String& id) const { return overrides.count (id) > 0; }
    void set (const String& id, const KeyPress& k) { overrides[id] = k; save(); ++version; }
    void clear (const String& id) { overrides[id] = KeyPress(); save(); ++version; }
    void reset (const String& id) { overrides.erase (id); save(); ++version; }
    void resetAll() { overrides.clear(); save(); ++version; }
    int version = 0;

    static String describe (const KeyPress& k)
    {
        if (! k.isValid()) return {};
       #if JUCE_MAC
        return k.getTextDescriptionWithIcons();
       #else
        return k.getTextDescription();
       #endif
    }

    void load()
    {
        overrides.clear();
        if (auto x = XmlDocument::parse (file))
            for (auto* e : x->getChildWithTagNameIterator ("Key"))
                overrides[e->getStringAttribute ("id")] = e->getStringAttribute ("key").isEmpty() ? KeyPress() : KeyPress::createFromDescription (e->getStringAttribute ("key"));
    }
    void save() const
    {
        XmlElement x ("ZoneKeyMap");
        for (auto& [id, k] : overrides) { auto* e = x.createNewChildElement ("Key"); e->setAttribute ("id", id); e->setAttribute ("key", k.isValid() ? k.getTextDescription() : String()); }
        x.writeTo (file);
    }
private:
    File file;
    std::map<String, KeyPress> overrides;
};

// fuzzy match: every word of the query must appear; earlier / word-start hits score higher
inline int commandScore (const CommandInfo& c, const String& query)
{
    const auto hay = (c.name + "  " + c.path).toLowerCase();
    const auto words = StringArray::fromTokens (query.toLowerCase(), " ", "");
    int score = 0;
    for (auto& w : words)
    {
        if (w.isEmpty()) continue;
        const int at = hay.indexOf (w);
        if (at < 0) return -1;
        const bool wordStart = at == 0 || ! CharacterFunctions::isLetterOrDigit (hay[at - 1]);
        score += 100 - jmin (90, at) + (wordStart ? 60 : 0) + (c.name.toLowerCase().indexOf (w) >= 0 ? 40 : 0);
    }
    return score;
}

// ------------------------------------------------------------------------------------------------ command search
class CommandPalette : public Component, private ListBoxModel, private TextEditor::Listener
{
public:
    std::function<std::vector<CommandInfo>()> source;
    std::function<String (const CommandInfo&)> keyText;

    CommandPalette()
    {
        addAndMakeVisible (input);
        input.setTextToShowWhenEmpty ("Search every command... (e.g. \"export stems\", \"vocoder\", \"metronome\")", col::dim);
        input.setFont (zfont (16));
        input.addListener (this);
        input.setWantsKeyboardFocus (true);
        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (30);
        list.setColour (ListBox::backgroundColourId, Colours::transparentBlack);
        setWantsKeyboardFocus (false);
        input.addKeyListener (&keys);           // arrows / Enter / Esc reach us before the text box uses them
    }

    void open()
    {
        all = source ? source() : std::vector<CommandInfo>();
        input.clear();
        refilter();
        setVisible (true); toFront (true);
        input.grabKeyboardFocus();
    }
    void close() { setVisible (false); }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.translated (0, 4), 10);
        g.setColour (tok::surface1.withAlpha (0.97f)); g.fillRoundedRectangle (r, 10);
        g.setColour (col::accent); g.drawRoundedRectangle (r.reduced (0.5f), 10, 1.5f);
        g.setColour (col::dim); g.setFont (zfont (10.5f));
        g.drawText (String ((int) shown.size()) + " commands   |   Enter runs   |   Esc closes", getLocalBounds().removeFromBottom (20).reduced (12, 0), Justification::centredRight);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        input.setBounds (r.removeFromTop (36));
        r.removeFromTop (6); r.removeFromBottom (14);
        list.setBounds (r);
    }

    // keyboard: arrows move, Enter runs, Esc closes (handled while the search box has focus)
    bool keyPressed (const KeyPress& k) override { return handleKey (k); }
    bool handleKey (const KeyPress& k)
    {
        if (k == KeyPress::escapeKey) { close(); return true; }
        if (k == KeyPress::downKey) { list.selectRow (jmin ((int) shown.size() - 1, list.getSelectedRow() + 1)); return true; }
        if (k == KeyPress::upKey) { list.selectRow (jmax (0, list.getSelectedRow() - 1)); return true; }
        if (k == KeyPress::returnKey) { runRow (list.getSelectedRow()); return true; }
        return false;
    }
    void runRow (int row)
    {
        if (! isPositiveAndBelow (row, (int) shown.size())) return;
        auto c = shown[(size_t) row];
        if (! c.enabled) return;
        recent.removeString (c.id); recent.insert (0, c.id); while (recent.size() > 8) recent.remove (8);
        close();
        if (c.run) c.run();
    }

    std::vector<CommandInfo> shown;      // public for tests
    TextEditor input;

private:
    void refilter()
    {
        const auto q = input.getText().trim();
        std::vector<std::pair<int, size_t>> scored;
        for (size_t i = 0; i < all.size(); ++i)
        {
            int s = q.isEmpty() ? 0 : commandScore (all[i], q);
            if (s < 0) continue;
            const int r = recent.indexOf (all[i].id);
            if (r >= 0) s += 300 - r * 20;                        // recently used first
            if (q.isEmpty() && r < 0 && ! all[i].defaultKey.isValid()) s -= 1;
            scored.push_back ({ s, i });
        }
        std::stable_sort (scored.begin(), scored.end(), [] (auto& a, auto& b) { return a.first > b.first; });
        shown.clear();
        for (auto& [s, i] : scored) { shown.push_back (all[i]); if (shown.size() >= 200) break; }
        list.updateContent(); list.repaint();
        list.selectRow (0);
        repaint();
    }
    void textEditorTextChanged (TextEditor&) override { refilter(); }
    void textEditorReturnKeyPressed (TextEditor&) override { runRow (list.getSelectedRow()); }
    void textEditorEscapeKeyPressed (TextEditor&) override { close(); }

    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool sel) override
    {
        if (! isPositiveAndBelow (row, (int) shown.size())) return;
        const auto& c = shown[(size_t) row];
        if (sel) { g.setColour (col::accent.withAlpha (0.3f)); g.fillRoundedRectangle (2, 1, (float) w - 4, (float) h - 2, 5); }
        g.setColour (c.enabled ? col::text : col::dim); g.setFont (zfont (14, sel));
        g.drawText (c.name, 12, 0, w - 260, h, Justification::centredLeft, true);
        g.setColour (col::dim); g.setFont (zfont (11));
        g.drawText (c.path, w - 250, 0, 130, h, Justification::centredRight, true);
        const auto k = keyText ? keyText (c) : String();
        if (k.isNotEmpty())
        {
            g.setFont (zfont (11.5f, true));
            const float kw = jmin (110.0f, GlyphArrangement::getStringWidth (zfont (11.5f, true), k) + 14);
            Rectangle<float> kr ((float) w - kw - 8, h * 0.5f - 10, kw, 20);
            g.setColour (tok::surface3); g.fillRoundedRectangle (kr, 4);
            g.setColour (col::bone); g.drawText (k, kr, Justification::centred);
        }
    }
    void listBoxItemClicked (int row, const MouseEvent&) override { list.selectRow (row); }
    void listBoxItemDoubleClicked (int row, const MouseEvent&) override { runRow (row); }
    void returnKeyPressed (int row) override { runRow (row); }

    struct Keys : public KeyListener { CommandPalette& p; explicit Keys (CommandPalette& o) : p (o) {} bool keyPressed (const KeyPress& k, Component*) override { return p.handleKey (k); } } keys { *this };
    ListBox list;
    std::vector<CommandInfo> all;
    StringArray recent;
};

// ------------------------------------------------------------------------------------------------ shortcut editor
class ShortcutEditor : public Component, private ListBoxModel
{
public:
    ShortcutEditor (KeyMap& km, std::function<std::vector<CommandInfo>()> src) : keymap (km), source (std::move (src))
    {
        addAndMakeVisible (search);
        search.setTextToShowWhenEmpty ("Find a command or a key...", col::dim);
        search.onTextChange = [this] { refilter(); };
        addAndMakeVisible (list); list.setModel (this); list.setRowHeight (28);
        list.setColour (ListBox::backgroundColourId, Colours::transparentBlack);
        addAndMakeVisible (resetAllB); resetAllB.setButtonText ("RESET ALL");
        resetAllB.onClick = [this] { keymap.resetAll(); refilter(); };
        setHelp (resetAllB, "Put every shortcut back to the default");
        setWantsKeyboardFocus (true);
        all = source();
        all.erase (std::remove_if (all.begin(), all.end(), [] (const CommandInfo& c) { return ! c.bindable; }), all.end());
        refilter();
        setSize (720, 560);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (col::bg);
        g.setColour (col::accent); g.setFont (zfont (16, true));
        g.drawText ("KEYBOARD SHORTCUTS", 14, 8, 300, 24, Justification::centredLeft);
        g.setColour (col::dim); g.setFont (zfont (11.5f));
        g.drawText (capturing.isNotEmpty() ? "Press the new keys for \"" + capturingName + "\"  (Esc cancels, Backspace removes the shortcut)"
                                           : "Click a shortcut to change it. Right-click to reset or remove it. " + String (kIsMac ? "Cmd" : "Ctrl") + " shortcuts become " + String (kIsMac ? "Ctrl" : "Cmd") + " on " + String (kIsMac ? "Windows" : "Mac") + ".",
                    14, 34, getWidth() - 28, 18, Justification::centredLeft);
        if (conflict.isNotEmpty()) { g.setColour (col::ember); g.drawText (conflict, 14, getHeight() - 30, getWidth() - 160, 20, Justification::centredLeft); }
    }
    void resized() override
    {
        search.setBounds (14, 58, getWidth() - 28, 28);
        list.setBounds (10, 92, getWidth() - 20, getHeight() - 132);
        resetAllB.setBounds (getWidth() - 124, getHeight() - 34, 110, 26);
    }

    // while capturing, the next key press becomes the shortcut
    bool keyPressed (const KeyPress& k) override
    {
        if (capturing.isEmpty()) return false;
        if (k == KeyPress::escapeKey) { capturing.clear(); repaint(); return true; }
        if (k.getKeyCode() == KeyPress::backspaceKey || k.getKeyCode() == KeyPress::deleteKey) { keymap.clear (capturing); capturing.clear(); refilter(); return true; }
        assign (capturing, k);
        return true;
    }
    // give a command a key; anything else using that key loses it
    void assign (const String& id, const KeyPress& k)
    {
        conflict.clear();
        for (auto& c : all)
            if (c.id != id && keymap.keyFor (c.id, c.defaultKey) == k)
            {
                keymap.clear (c.id);
                conflict = KeyMap::describe (k) + " was used by \"" + c.name + "\" - that command has no shortcut now.";
            }
        keymap.set (id, k);
        capturing.clear();
        refilter();
    }
    std::vector<CommandInfo> shown;
    String capturing, capturingName, conflict;
    TextEditor search;

private:
    void refilter()
    {
        const auto q = search.getText().trim().toLowerCase();
        shown.clear();
        for (auto& c : all)
        {
            const auto key = KeyMap::describe (keymap.keyFor (c.id, c.defaultKey)).toLowerCase();
            if (q.isEmpty() || commandScore (c, q) >= 0 || (key.isNotEmpty() && key.contains (q))) shown.push_back (c);
        }
        list.updateContent(); list.repaint(); repaint();
    }
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool sel) override
    {
        if (! isPositiveAndBelow (row, (int) shown.size())) return;
        const auto& c = shown[(size_t) row];
        const bool cap = capturing == c.id;
        if (sel || cap) { g.setColour (col::accent.withAlpha (cap ? 0.4f : 0.2f)); g.fillRect (0, 0, w, h); }
        g.setColour (col::text); g.setFont (zfont (13));
        g.drawText (c.name, 8, 0, w - 330, h, Justification::centredLeft, true);
        g.setColour (col::dim); g.setFont (zfont (11));
        g.drawText (c.path, w - 320, 0, 120, h, Justification::centredLeft, true);
        const auto k = keymap.keyFor (c.id, c.defaultKey);
        Rectangle<float> kr ((float) w - 190, 4, 180, (float) h - 8);
        g.setColour (cap ? col::accent : tok::surface3); g.fillRoundedRectangle (kr, 4);
        g.setColour (cap ? Colours::white : (k.isValid() ? col::bone : col::dim)); g.setFont (zfont (12, true));
        g.drawText (cap ? String ("press keys...") : (k.isValid() ? KeyMap::describe (k) : String ("none")) + (keymap.isCustom (c.id) ? "  *" : ""), kr, Justification::centred);
    }
    void listBoxItemClicked (int row, const MouseEvent& e) override
    {
        if (! isPositiveAndBelow (row, (int) shown.size())) return;
        const auto c = shown[(size_t) row];
        if (e.mods.isPopupMenu())
        {
            PopupMenu m;
            m.addItem (1, "Reset to default (" + (c.defaultKey.isValid() ? KeyMap::describe (c.defaultKey) : String ("none")) + ")", keymap.isCustom (c.id));
            m.addItem (2, "Remove shortcut");
            m.showMenuAsync (PopupMenu::Options(), [this, id = c.id] (int r) { if (r == 1) keymap.reset (id); if (r == 2) keymap.clear (id); refilter(); });
            return;
        }
        if (e.x > list.getWidth() - 200) { capturing = c.id; capturingName = c.name; conflict.clear(); grabKeyboardFocus(); list.repaint(); repaint(); }
    }

    KeyMap& keymap;
    std::function<std::vector<CommandInfo>()> source;
    std::vector<CommandInfo> all;
    ListBox list;
    TextButton resetAllB;
};

} // namespace zs
