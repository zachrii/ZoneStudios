// Zone Studios - design tokens + look and feel
#pragma once
#include <unordered_map>
#include <juce_gui_extra/juce_gui_extra.h>

namespace zs
{
using namespace juce;

// ------------------------------------------------------------------------------------------------ design tokens
// One place for every colour, type size, radius, spacing step, shadow and motion time. Charcoal surfaces get lighter
// the closer they are to the user (0 = app background ... 4 = hover); the accent is the only saturated colour.
namespace tok
{
    // surfaces
    inline const Colour surface0 { 0xff0e0f11 },    // app background, gutters, inactive tab strip
                        surface1 { 0xff15171a },    // window / panel body
                        surface2 { 0xff1b1e22 },    // title bars, headers, raised rows
                        surface3 { 0xff23272c },    // controls, active title bar, selected rows
                        surface4 { 0xff2c3137 };    // hover
    inline const Colour border { 0xff2a2e34 }, borderStrong { 0xff3b4149 }, gridLine { 0xff20242a }, gridBar { 0xff2e333a };
    // text
    inline const Colour text { 0xffe8eaed }, textMuted { 0xffa2a8b0 }, textFaint { 0xff6b727b }, textOnAccent { 0xffffffff };
    // status
    inline const Colour good { 0xff4cc38a }, warn { 0xffe8a33a }, danger { 0xffe5484d }, record { 0xffef5a3c }, meterLow { 0xff4cc38a }, meterMid { 0xffe8b43a }, meterHigh { 0xffe5484d };
    // radii, spacing, borders
    constexpr float radiusXs = 2.0f, radiusSm = 4.0f, radiusMd = 6.0f, radiusLg = 10.0f;
    constexpr int sp1 = 4, sp2 = 8, sp3 = 12, sp4 = 16, sp5 = 24, sp6 = 32;
    constexpr float stroke = 1.0f, strokeStrong = 1.5f, focusRing = 2.0f;
    // type scale (points at 100% interface size)
    constexpr float fsCaption = 10.5f, fsSmall = 11.5f, fsBody = 12.5f, fsTitle = 13.0f, fsHeading = 15.0f, fsDisplay = 22.0f, fsMono = 12.0f;
    inline Font font (float size, bool bold = false) { return Font (FontOptions (size, bold ? Font::bold : Font::plain)); }
    inline Font mono (float size = fsMono) { return Font (FontOptions (Font::getDefaultMonospacedFontName(), size, Font::plain)); }
    // motion (ms). reducedMotion turns every UI animation off (Options > Interface > Reduce motion)
    constexpr int motionFast = 120, motionNormal = 180, motionSlow = 260;
    inline bool reducedMotion = false;
    inline bool motionAllowed() { return ! reducedMotion; }
    // shadows
    inline DropShadow windowShadow() { return DropShadow (Colours::black.withAlpha (0.45f), 18, { 0, 6 }); }
    inline DropShadow popupShadow()  { return DropShadow (Colours::black.withAlpha (0.55f), 12, { 0, 4 }); }
}

namespace col
{
    // the older names used all over the app now point at the tokens
    inline const Colour bg { tok::surface0 }, panel { tok::surface1 }, panelHi { tok::surface2 }, raised { tok::surface3 },
                        line { tok::border }, text { tok::text }, dim { tok::textMuted },
                        bone { 0xffd9dde2 },          // fader caps / playheads (light neutral)
                        good { tok::good },
                        stepOn { 0xffe5323e }, stepOff { 0xff23272c }, stepOffAlt { 0xff2a2f35 };

    inline Colour accent { 0xffe5323e };   // Zone red (changes with the accent colour)
    inline Colour ember  { 0xffef7a3c };   // orange highlights / record
    inline int themeVersion = 0;
    struct ThemeDef { const char* name; uint32 accent, ember, scale; };
    inline const std::vector<ThemeDef>& themes()
    {
        static const std::vector<ThemeDef> t { { "Zone Red", 0xffe5323e, 0xffef7a3c, 0xff5a1a20 }, { "Signal Green", 0xff3ec27a, 0xffd8c23a, 0xff1d4a32 },
                                               { "Amber", 0xffe8a33a, 0xffef6a3a, 0xff4e3a16 }, { "Cobalt", 0xff4a8fef, 0xff9b7bff, 0xff1c3556 },
                                               { "Violet", 0xffa070ff, 0xffe06ca5, 0xff36245a } };
        return t;
    }
    inline uint32 scaleBase = 0xff5a1a20;
    inline void applyTheme (int i)
    {
        const auto& t = themes()[(size_t) jlimit (0, (int) themes().size() - 1, i)];
        accent = Colour (t.accent); ember = Colour (t.ember); scaleBase = t.scale; ++themeVersion;
    }

    inline Colour channelColour (int i)
    {
        static const Colour c[] = { Colour (0xffe5484d), Colour (0xfff0883e), Colour (0xffe8b43a), Colour (0xff4cc38a),
                                    Colour (0xff3fb5c4), Colour (0xff5b8def), Colour (0xff9d7bff), Colour (0xffe06ca5) };
        return c[i % 8];
    }
}
namespace tok { inline Colour& accent = col::accent; inline Colour accentSoft() { return col::accent.withAlpha (0.16f); } }

inline Font zfont (float size, bool bold = false)
{
    return Font (FontOptions (size, bold ? Font::bold : Font::plain));
}

// Eases a value towards a target the same way at any frame rate (scrolling, zooming). Settings: "Smooth scrolling".
struct Glide
{
    double value = 0, target = 0, lastMs = 0;
    bool active = false;
    static inline bool enabled = true;
    void jump (double v) { value = target = v; active = false; }
    void to (double v) { target = v; if (! enabled) { value = v; active = false; return; } if (! active) { active = true; lastMs = Time::getMillisecondCounterHiRes(); } }
    // advance; returns true while it is still moving
    bool step (double timeConstantMs = 55.0)
    {
        if (! active) return false;
        const double now = Time::getMillisecondCounterHiRes();
        const double dt = jlimit (0.0, 100.0, now - lastMs); lastMs = now;
        value += (target - value) * (1.0 - std::exp (-dt / timeConstantMs));
        if (std::abs (target - value) <= std::abs (target) * 1.0e-4 + 1.0e-3) { value = target; active = false; }
        return true;
    }
};

// Laying out text is the slowest part of drawing a busy screen (every clip name, every frame).
// fastText caches the laid-out glyphs, so a name drawn again at the same size costs a blit, not a re-layout.
struct TextCache
{
    struct Entry { GlyphArrangement ga; uint32 lastUse = 0; };
    std::unordered_map<String, Entry> map;
    uint32 clock = 0;
    const GlyphArrangement& get (const String& text, float size, bool bold, int w, int h, Justification j)
    {
        const String key = text + "\x01" + String (size, 1) + (bold ? "b" : "") + String (w) + "x" + String (h) + "j" + String (j.getFlags());
        auto it = map.find (key);
        if (it == map.end())
        {
            if (map.size() > 6000) prune();
            Entry e;
            e.ga.addCurtailedLineOfText (zfont (size, bold), text, 0, 0, (float) w, true);
            e.ga.justifyGlyphs (0, e.ga.getNumGlyphs(), 0, 0, (float) w, (float) h, j);
            it = map.emplace (key, std::move (e)).first;
        }
        it->second.lastUse = ++clock;
        return it->second.ga;
    }
    void prune()
    {
        std::vector<uint32> uses; uses.reserve (map.size());
        for (auto& [k, e] : map) uses.push_back (e.lastUse);
        std::nth_element (uses.begin(), uses.begin() + (long) uses.size() / 2, uses.end());
        const uint32 cut = uses[uses.size() / 2];
        for (auto it = map.begin(); it != map.end();) it = it->second.lastUse < cut ? map.erase (it) : std::next (it);
    }
    static TextCache& instance() { static TextCache c; return c; }
};
inline void fastText (Graphics& g, const String& text, Rectangle<int> r, float size, bool bold = false, Justification j = Justification::centredLeft)
{
    if (text.isEmpty() || r.getWidth() <= 2 || r.getHeight() <= 2) return;
    if (! g.getClipBounds().intersects (r)) return;
    TextCache::instance().get (text, size, bold, r.getWidth(), r.getHeight(), j).draw (g, AffineTransform::translation ((float) r.getX(), (float) r.getY()));
}

class ZoneLAF : public LookAndFeel_V4
{
public:
    ZoneLAF() { setupColours(); }
    void setupColours()
    {
        setColour (ResizableWindow::backgroundColourId, col::bg);
        setColour (DocumentWindow::textColourId, col::text);
        setColour (Label::textColourId, col::text);
        setColour (TextButton::buttonColourId, col::raised);
        setColour (TextButton::buttonOnColourId, col::accent);
        setColour (TextButton::textColourOffId, col::text);
        setColour (TextButton::textColourOnId, Colours::black);
        setColour (ComboBox::backgroundColourId, col::raised);
        setColour (ComboBox::textColourId, col::text);
        setColour (ComboBox::outlineColourId, col::line);
        setColour (ComboBox::arrowColourId, col::accent);
        setColour (PopupMenu::backgroundColourId, col::panel);
        setColour (PopupMenu::textColourId, col::text);
        setColour (PopupMenu::headerTextColourId, col::accent);
        setColour (PopupMenu::highlightedBackgroundColourId, col::accent);
        setColour (PopupMenu::highlightedTextColourId, Colours::black);
        setColour (Slider::textBoxTextColourId, col::text);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        setColour (Slider::thumbColourId, col::accent);
        setColour (Slider::trackColourId, col::accent);
        setColour (Slider::backgroundColourId, col::line);
        setColour (ScrollBar::thumbColourId, col::line.brighter (0.4f));
        setColour (TextEditor::backgroundColourId, col::bg);
        setColour (TextEditor::textColourId, col::text);
        setColour (TextEditor::outlineColourId, col::line);
        setColour (TextEditor::focusedOutlineColourId, col::accent);
        setColour (AlertWindow::backgroundColourId, col::panel);
        setColour (AlertWindow::textColourId, col::text);
        setColour (AlertWindow::outlineColourId, col::accent);
        setColour (ListBox::backgroundColourId, col::panel);
        setColour (ListBox::textColourId, col::text);
        setColour (TableHeaderComponent::backgroundColourId, col::raised);
        setColour (TableHeaderComponent::textColourId, col::text);
        setColour (TooltipWindow::backgroundColourId, col::panel);
        setColour (TooltipWindow::textColourId, col::text);
        setColour (TooltipWindow::outlineColourId, col::accent);
        setColour (ToggleButton::textColourId, col::text);
        setColour (ToggleButton::tickColourId, col::accent);
        setColour (ProgressBar::foregroundColourId, col::accent);
        setColour (ProgressBar::backgroundColourId, col::raised);
    }

    Font getTextButtonFont (TextButton&, int h) override { return zfont (jmin (14.0f, h * 0.5f), true); }
    Font getComboBoxFont (ComboBox&) override { return zfont (13.5f, true); }
    Font getPopupMenuFont() override { return zfont (14.0f); }
    Font getLabelFont (Label& l) override { return l.getFont(); }

    void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        Colour c = on ? col::accent : col::raised;
        if (! on && over) c = c.brighter (0.15f);
        if (down) c = c.darker (0.2f);
        g.setColour (c);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (on ? col::accent.brighter (0.2f) : col::line);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }

    void drawButtonText (Graphics& g, TextButton& b, bool, bool) override
    {
        g.setColour (b.getToggleState() ? Colours::black : (b.isEnabled() ? col::text : col::dim));
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), Justification::centred, 1);
    }

    void drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox&) override
    {
        auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (col::raised); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (col::line); g.drawRoundedRectangle (r, 5.0f, 1.0f);
        Path p; const float ax = (float) w - 12.0f, ay = h * 0.5f;
        p.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
        g.setColour (col::accent); g.fillPath (p);
    }

    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
    {
        auto b = Rectangle<int> (x, y, w, h).toFloat().reduced (2.0f);
        const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f, cx = b.getCentreX(), cy = b.getCentreY();
        const float ang = a0 + pos * (a1 - a0);
        const bool bip = (bool) s.getProperties().getWithDefault ("bipolar", false);
        const float from = bip ? (a0 + a1) * 0.5f : a0;
        Path track; track.addCentredArc (cx, cy, r - 2, r - 2, 0, a0, a1, true);
        g.setColour (col::line); g.strokePath (track, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
        if (std::abs (ang - from) > 0.01f)
        {
            Path v; v.addCentredArc (cx, cy, r - 2, r - 2, 0, jmin (from, ang), jmax (from, ang), true);
            g.setColour (col::accent); g.strokePath (v, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        g.setColour (col::raised); g.fillEllipse (cx - r + 6, cy - r + 6, (r - 6) * 2, (r - 6) * 2);
        g.setColour (col::accent);
        g.drawLine (cx + (r - 13) * 0.3f * std::sin (ang), cy - (r - 13) * 0.3f * std::cos (ang),
                    cx + (r - 7) * std::sin (ang), cy - (r - 7) * std::cos (ang), 2.0f);
    }

    void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle st, Slider& s) override
    {
        if (st == Slider::LinearVertical)
        {
            const float cx = x + w * 0.5f;
            g.setColour (col::line); g.fillRoundedRectangle (cx - 2, (float) y, 4, (float) h, 2);
            g.setColour (col::accent); g.fillRoundedRectangle (cx - 2, pos, 4, (float) (y + h) - pos, 2);
            g.setColour (col::bone); g.fillRoundedRectangle (cx - 11, pos - 5, 22, 10, 3);
            g.setColour (col::bg); g.drawLine (cx - 7, pos, cx + 7, pos, 1.5f);
        }
        else
        {
            const float cy = y + h * 0.5f;
            g.setColour (col::line); g.fillRoundedRectangle ((float) x, cy - 2, (float) w, 4, 2);
            g.setColour (col::accent); g.fillRoundedRectangle ((float) x, cy - 2, pos - x, 4, 2);
            g.setColour (col::bone); g.fillEllipse (pos - 6, cy - 6, 12, 12);
        }
        ignoreUnused (s);
    }

    // menu bar (FILE EDIT ADD ...) in red caps like the mockup
    void drawMenuBarBackground (Graphics&, int, int, bool, MenuBarComponent&) override {}
    int getMenuBarItemWidth (MenuBarComponent&, int, const String& text) override { return (int) GlyphArrangement::getStringWidth (zfont (13.0f, true), text) + 18; }
    Font getMenuBarFont (MenuBarComponent&, int, const String&) override { return zfont (13.0f, true); }
    void drawMenuBarItem (Graphics& g, int w, int h, int, const String& text, bool over, bool open, bool, MenuBarComponent&) override
    {
        if (over || open) { g.setColour (col::accent.withAlpha (0.25f)); g.fillRoundedRectangle (1.0f, 3.0f, w - 2.0f, h - 6.0f, 3.0f); }
        g.setColour (over || open ? Colour (0xffff4a58) : Colour (0xffd8202e));
        g.setFont (zfont (13.0f, true));
        g.drawText (text, 0, 0, w, h, Justification::centred);
    }

    void drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = b.getToggleState();
        g.setColour (on ? col::accent.withAlpha (0.18f) : (over ? col::raised.brighter (0.1f) : col::raised));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (on ? col::accent : col::line);
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
        auto led = r.removeFromLeft (r.getHeight()).reduced (r.getHeight() * 0.33f);
        g.setColour (on ? col::accent : col::line.brighter (0.4f)); g.fillEllipse (led);
        g.setColour (on ? col::text : col::dim);
        g.setFont (zfont (12.0f, true));
        g.drawFittedText (b.getButtonText(), r.toNearestInt().withTrimmedRight (6), Justification::centred, 1);
    }
};

// a small rotary knob with a label, used all over
struct MiniKnob : public Slider
{
    MiniKnob (bool bipolar = false)
    {
        setSliderStyle (RotaryHorizontalVerticalDrag);
        setTextBoxStyle (NoTextBox, false, 0, 0);
        setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
        getProperties().set ("bipolar", bipolar);
        setMouseDragSensitivity (160);
    }
};

// text written with Mac keys ("Cmd+S", "Finder") reads right on Windows too
inline String platformText (String s)
{
   #if JUCE_WINDOWS
    s = s.replace ("Shift+Cmd+", "Ctrl+Shift+").replace ("Cmd+", "Ctrl+").replace ("Cmd-", "Ctrl-").replace ("(Cmd)", "(Ctrl)")
         .replace ("Option-", "Alt-").replace ("Finder", "File Explorer").replace ("this Mac", "this computer").replace ("on a Mac", "on a computer");
   #endif
    return s;
}

// help text shown in the bottom bar when hovering anything that has it
inline void setHelp (Component& c, const String& text) { c.getProperties().set ("zsHelp", text); }

} // namespace zs
