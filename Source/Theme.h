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
    // three looks share every token: "Coil" (the default: petrol, bone and coral, its own layout and shapes),
    // "Anaconda" (the original red snake look) and "Studio" (neutral charcoal)
    enum Look { StudioLook = 0, AnacondaLook = 1, CoilLook = 2 };
    inline bool anaconda = true, coil = false;
    // surfaces (0 = app background, 1 = window body, 2 = title bars / headers, 3 = controls / selected, 4 = hover)
    inline Colour surface0 { 0xff070203 }, surface1 { 0xff0f0506 }, surface2 { 0xff1a0809 }, surface3 { 0xff230b0d }, surface4 { 0xff2e1012 };
    inline Colour border { 0xff34121a }, borderStrong { 0xff4a1a22 }, gridLine { 0xff1f0a0c }, gridBar { 0xff3a1016 };
    // text
    inline Colour text { 0xffecd8d3 }, textMuted { 0xffa77c80 }, textFaint { 0xff7a5458 }, textOnAccent { 0xffffffff }, bone { 0xffe9d2c8 };
    // status
    inline Colour good { 0xff7bd88f }, warn { 0xffd8a24a }, danger { 0xffff2020 }, record { 0xffff7a2e }, meterLow { 0xffff1f3d }, meterMid { 0xffff7a2e }, meterHigh { 0xffffd060 };
    inline Colour stepOn { 0xffff1f3d }, stepOff { 0xff241012 }, stepOffAlt { 0xff2e1416 };
    inline int lookVersion = 0;
    inline void applyLook (int look)
    {
        anaconda = look == AnacondaLook; coil = look == CoilLook;
        if (coil)
        {
            surface0 = Colour (0xff071014); surface1 = Colour (0xff0d181d); surface2 = Colour (0xff132229); surface3 = Colour (0xff1b2e36); surface4 = Colour (0xff253d47);
            border = Colour (0xff21363f); borderStrong = Colour (0xff36545f); gridLine = Colour (0xff12232a); gridBar = Colour (0xff26434d);
            text = Colour (0xffeef3ec); textMuted = Colour (0xff9fb5b6); textFaint = Colour (0xff718a8e); bone = Colour (0xffefe3cf);
            good = Colour (0xff4fdc9b); warn = Colour (0xfff2c14e); danger = Colour (0xffff4d4d); record = Colour (0xffff5d5d);
            meterLow = Colour (0xff2fd0a5); meterMid = Colour (0xfff2c14e); meterHigh = Colour (0xffff5a3c);
            stepOn = Colour (0xffff6a45); stepOff = Colour (0xff1b2e36); stepOffAlt = Colour (0xff22404a);
        }
        else if (anaconda)
        {
            surface0 = Colour (0xff070203); surface1 = Colour (0xff0f0506); surface2 = Colour (0xff1a0809); surface3 = Colour (0xff230b0d); surface4 = Colour (0xff2e1012);
            border = Colour (0xff34121a); borderStrong = Colour (0xff4a1a22); gridLine = Colour (0xff1f0a0c); gridBar = Colour (0xff3a1016);
            text = Colour (0xffecd8d3); textMuted = Colour (0xffa77c80); textFaint = Colour (0xff7a5458); bone = Colour (0xffe9d2c8);
            good = Colour (0xff7bd88f); warn = Colour (0xffd8a24a); danger = Colour (0xffff2020); record = Colour (0xffff7a2e);
            meterLow = Colour (0xffff1f3d); meterMid = Colour (0xffff7a2e); meterHigh = Colour (0xffffd060);
            stepOn = Colour (0xffff1f3d); stepOff = Colour (0xff241012); stepOffAlt = Colour (0xff2e1416);
        }
        else
        {
            surface0 = Colour (0xff0e0f11); surface1 = Colour (0xff15171a); surface2 = Colour (0xff1b1e22); surface3 = Colour (0xff23272c); surface4 = Colour (0xff2c3137);
            border = Colour (0xff2a2e34); borderStrong = Colour (0xff3b4149); gridLine = Colour (0xff20242a); gridBar = Colour (0xff2e333a);
            text = Colour (0xffe8eaed); textMuted = Colour (0xffa2a8b0); textFaint = Colour (0xff6b727b); bone = Colour (0xffd9dde2);
            good = Colour (0xff4cc38a); warn = Colour (0xffe8a33a); danger = Colour (0xffe5484d); record = Colour (0xffef5a3c);
            meterLow = Colour (0xff4cc38a); meterMid = Colour (0xffe8b43a); meterHigh = Colour (0xffe5484d);
            stepOn = Colour (0xffe5323e); stepOff = Colour (0xff23272c); stepOffAlt = Colour (0xff2a2f35);
        }
        ++lookVersion;
    }
    // radii, spacing, borders
    constexpr float radiusXs = 2.0f, radiusSm = 4.0f, radiusMd = 6.0f, radiusLg = 10.0f;
    constexpr int sp1 = 4, sp2 = 8, sp3 = 12, sp4 = 16, sp5 = 24, sp6 = 32;
    constexpr float stroke = 1.0f, strokeStrong = 1.5f, focusRing = 2.0f;
    // type scale (points at 100% interface size)
    constexpr float fsCaption = 10.5f, fsSmall = 11.5f, fsBody = 12.5f, fsTitle = 13.0f, fsHeading = 15.0f, fsDisplay = 22.0f, fsMono = 12.0f;
    // a typeface of our own choosing on each system (JUCE falls back to its default when one is missing)
    inline Font font (float size, bool bold = false)
    {
       #if JUCE_MAC
        static const String face ("Avenir Next");
       #elif JUCE_WINDOWS
        static const String face ("Bahnschrift");
       #else
        static const String face (Font::getDefaultSansSerifFontName());
       #endif
        return coil ? Font (FontOptions (face, size * 1.06f, bold ? Font::bold : Font::plain)) : Font (FontOptions (size, bold ? Font::bold : Font::plain));
    }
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
    inline const Colour& bg = tok::surface0;  inline const Colour& panel = tok::surface1;  inline const Colour& panelHi = tok::surface2;
    inline const Colour& raised = tok::surface3;  inline const Colour& line = tok::border;  inline const Colour& text = tok::text;
    inline const Colour& dim = tok::textMuted;  inline const Colour& bone = tok::bone;  inline const Colour& good = tok::good;
    inline const Colour& stepOn = tok::stepOn;  inline const Colour& stepOff = tok::stepOff;  inline const Colour& stepOffAlt = tok::stepOffAlt;

    inline Colour accent { 0xffff1f3d };   // Zone red (changes with the colour theme)
    inline Colour ember  { 0xffff7a2e };   // orange highlights / record
    inline int themeVersion = 0;
    struct ThemeDef { const char* name; uint32 accent, ember, scale; };
    inline const std::vector<ThemeDef>& themes()
    {
        // same five colours in both looks: the Anaconda versions are the original bright snake colours
        static const std::vector<ThemeDef> snake { { "Red Anaconda", 0xffff1f3d, 0xffff7a2e, 0xff8c0f1c }, { "Venom Green", 0xff2fe06a, 0xffc8ff3a, 0xff0f6a2a },
                                                   { "Cobra Gold", 0xffffb020, 0xffff6a1a, 0xff7a4a08 }, { "Ice Viper", 0xff3cc7ff, 0xff9b6bff, 0xff0f4a7a },
                                                   { "Royal Python", 0xffb83cff, 0xffff4fa3, 0xff4a0f7a } };
        static const std::vector<ThemeDef> studio { { "Zone Red", 0xffe5323e, 0xffef7a3c, 0xff5a1a20 }, { "Signal Green", 0xff3ec27a, 0xffd8c23a, 0xff1d4a32 },
                                                    { "Amber", 0xffe8a33a, 0xffef6a3a, 0xff4e3a16 }, { "Cobalt", 0xff4a8fef, 0xff9b7bff, 0xff1c3556 },
                                                    { "Violet", 0xffa070ff, 0xffe06ca5, 0xff36245a } };
        static const std::vector<ThemeDef> coil { { "Molten Coral", 0xffff6a45, 0xffffb454, 0xff1c4a50 }, { "Jade", 0xff3ddc97, 0xffd6f24a, 0xff12503f },
                                                  { "Desert Gold", 0xfff0c36a, 0xffff8a5c, 0xff4a4024 }, { "Moon Scale", 0xff8fb8ff, 0xffc59bff, 0xff24406a },
                                                  { "Orchid Viper", 0xffe58ad6, 0xff8fd3ff, 0xff4a2a58 } };
        return tok::coil ? coil : tok::anaconda ? snake : studio;
    }
    inline uint32 scaleBase = 0xff8c0f1c;
    inline int themeIndex = 0;
    inline void applyTheme (int i)
    {
        themeIndex = jlimit (0, (int) themes().size() - 1, i);
        const auto& t = themes()[(size_t) themeIndex];
        accent = Colour (t.accent); ember = Colour (t.ember); scaleBase = t.scale; ++themeVersion;
    }

    inline void applyLook (int look) { tok::applyLook (look); applyTheme (themeIndex); }

    inline Colour channelColour (int i)
    {
        static const Colour studio[] = { Colour (0xffe5484d), Colour (0xfff0883e), Colour (0xffe8b43a), Colour (0xff4cc38a),
                                         Colour (0xff3fb5c4), Colour (0xff5b8def), Colour (0xff9d7bff), Colour (0xffe06ca5) };
        static const Colour snake[] = { Colour (0xffff1f3d), Colour (0xffff7a2e), Colour (0xffd8a24a), Colour (0xffb83cff),
                                        Colour (0xff3cc7ff), Colour (0xff7bd88f), Colour (0xffff4fa3), Colour (0xffe9d2c8) };
        static const Colour coil[] = { Colour (0xffff6a45), Colour (0xfff2c14e), Colour (0xff3ddc97), Colour (0xff4fc3d9),
                                       Colour (0xff8fb8ff), Colour (0xffc59bff), Colour (0xffe58ad6), Colour (0xffefe3cf) };
        return (tok::coil ? coil : tok::anaconda ? snake : studio)[i % 8];
    }
}
namespace tok
{
    inline Colour& accent = col::accent;
    inline Colour accentSoft() { return col::accent.withAlpha (0.16f); }
    // text drawn on an accent fill: white on dark accents, near-black on light ones (green, amber) - always readable
    inline double luminance (Colour c) { auto f = [] (float v) { return v <= 0.03928f ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); }; return 0.2126 * f (c.getFloatRed()) + 0.7152 * f (c.getFloatGreen()) + 0.0722 * f (c.getFloatBlue()); }
    inline Colour onAccent()
    {
        const Colour dark (0xff111316);
        const double a = luminance (col::accent), w = 1.05 / (a + 0.05), d = (a + 0.05) / (luminance (dark) + 0.05);
        return w >= 4.0 || w >= d ? textOnAccent : dark;      // prefer white; switch to dark text when white would be hard to read
    }
}

// a message box that is safe everywhere: with no screen attached (servers, automated tests) it's logged instead of
// shown, because JUCE can't lay out a window without a display
inline void messageBox (MessageBoxIconType icon, const String& title, const String& text)
{
    // no display, or no application running (the tests): nobody could click OK
    if (Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr || JUCEApplicationBase::getInstance() == nullptr) { Logger::writeToLog (title + ": " + text); return; }
    AlertWindow::showMessageBoxAsync (icon, title, text);
}
inline Font zfont (float size, bool bold = false)
{
    return tok::font (size, bold);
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

// ------------------------------------------------------------------------------------------------ Coil shapes
namespace coil
{
    // one snake scale: flat shoulders, rounded sides, a point at the bottom
    inline Path scale (Rectangle<float> r)
    {
        Path p; const float w = r.getWidth(), h = r.getHeight(), s = jmin (4.0f, w * 0.2f);
        p.startNewSubPath (r.getX() + s, r.getY()); p.lineTo (r.getRight() - s, r.getY());
        p.quadraticTo (r.getRight(), r.getY(), r.getRight(), r.getY() + s);
        p.lineTo (r.getRight(), r.getY() + h * 0.52f);
        p.quadraticTo (r.getRight() - w * 0.06f, r.getY() + h * 0.86f, r.getCentreX(), r.getBottom());
        p.quadraticTo (r.getX() + w * 0.06f, r.getY() + h * 0.86f, r.getX(), r.getY() + h * 0.52f);
        p.lineTo (r.getX(), r.getY() + s); p.quadraticTo (r.getX(), r.getY(), r.getX() + s, r.getY());
        p.closeSubPath(); return p;
    }
    // two opposite corners rounded, two nearly square: every button and panel shares this cut
    inline Path leaf (Rectangle<float> r, float big, float small = 2.5f)
    {
        big = jmin (big, jmin (r.getWidth(), r.getHeight()) * 0.5f); small = jmin (small, big);
        Path p; const float x = r.getX(), y = r.getY(), R = r.getRight(), B = r.getBottom();
        p.startNewSubPath (x + big, y); p.lineTo (R - small, y); p.quadraticTo (R, y, R, y + small);
        p.lineTo (R, B - big); p.quadraticTo (R, B, R - big, B); p.lineTo (x + small, B); p.quadraticTo (x, B, x, B - small);
        p.lineTo (x, y + big); p.quadraticTo (x, y, x + big, y); p.closeSubPath(); return p;
    }
    // a tapered ring from a tail to a head, with a slit eye in the head: used by every knob
    inline void ring (Graphics& g, float cx, float cy, float rad, float from, float to, float thick, Colour c)
    {
        if (std::abs (to - from) > 0.02f)
        {
            Path body; const int n = jlimit (6, 40, (int) (std::abs (to - from) * rad * 0.7f)); std::vector<Point<float>> in;
            for (int i = 0; i <= n; ++i)
            {
                const float t = (float) i / (float) n, a = from + (to - from) * t, half = thick * (0.18f + 0.42f * t), s = std::sin (a), k = -std::cos (a);
                const Point<float> o (cx + (rad + half) * s, cy + (rad + half) * k); if (i == 0) body.startNewSubPath (o); else body.lineTo (o);
                in.push_back ({ cx + (rad - half) * s, cy + (rad - half) * k });
            }
            for (size_t i = in.size(); i-- > 0;) body.lineTo (in[i]);
            body.closeSubPath(); g.setColour (c); g.fillPath (body);
        }
        const float hx = cx + rad * std::sin (to), hy = cy - rad * std::cos (to), hr = thick * 0.82f;
        g.setColour (c.brighter (0.25f)); g.fillEllipse (hx - hr, hy - hr, hr * 2, hr * 2);
        if (hr > 1.6f) { Path slit; slit.addEllipse (-hr * 0.22f, -hr * 0.62f, hr * 0.44f, hr * 1.24f); g.setColour (tok::surface0); g.fillPath (slit, AffineTransform::rotation (to).translated (hx, hy)); }
    }
}

class ZoneLAF : public LookAndFeel_V4
{
public:
    ZoneLAF() { setupColours(); }
    void setupColours()
    {
        setColour (ResizableWindow::backgroundColourId, tok::surface0);
        setColour (DocumentWindow::textColourId, tok::text);
        setColour (Label::textColourId, tok::text);
        setColour (TextButton::buttonColourId, tok::surface3);
        setColour (TextButton::buttonOnColourId, col::accent);
        setColour (TextButton::textColourOffId, tok::text);
        setColour (TextButton::textColourOnId, tok::onAccent());
        setColour (ComboBox::backgroundColourId, tok::surface3);
        setColour (ComboBox::textColourId, tok::text);
        setColour (ComboBox::outlineColourId, tok::border);
        setColour (ComboBox::arrowColourId, tok::textMuted);
        setColour (PopupMenu::backgroundColourId, tok::surface2);
        setColour (PopupMenu::textColourId, tok::text);
        setColour (PopupMenu::headerTextColourId, tok::textFaint);
        setColour (PopupMenu::highlightedBackgroundColourId, tok::surface4);
        setColour (PopupMenu::highlightedTextColourId, tok::text);
        setColour (Slider::textBoxTextColourId, tok::text);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        setColour (Slider::thumbColourId, col::accent);
        setColour (Slider::trackColourId, col::accent);
        setColour (Slider::backgroundColourId, tok::border);
        setColour (ScrollBar::thumbColourId, tok::borderStrong);
        setColour (TextEditor::backgroundColourId, tok::surface0);
        setColour (TextEditor::textColourId, tok::text);
        setColour (TextEditor::outlineColourId, tok::border);
        setColour (TextEditor::focusedOutlineColourId, col::accent);
        setColour (TextEditor::highlightColourId, col::accent.withAlpha (0.35f));
        setColour (CaretComponent::caretColourId, col::accent);
        setColour (AlertWindow::backgroundColourId, tok::surface1);
        setColour (AlertWindow::textColourId, tok::text);
        setColour (AlertWindow::outlineColourId, tok::border);
        setColour (ListBox::backgroundColourId, tok::surface1);
        setColour (ListBox::textColourId, tok::text);
        setColour (TreeView::backgroundColourId, tok::surface1);
        setColour (TreeView::selectedItemBackgroundColourId, tok::surface3);
        setColour (TableHeaderComponent::backgroundColourId, tok::surface2);
        setColour (TableHeaderComponent::textColourId, tok::textMuted);
        setColour (TableHeaderComponent::outlineColourId, tok::border);
        setColour (TooltipWindow::backgroundColourId, tok::surface3);
        setColour (TooltipWindow::textColourId, tok::text);
        setColour (TooltipWindow::outlineColourId, tok::borderStrong);
        setColour (ToggleButton::textColourId, tok::text);
        setColour (ToggleButton::tickColourId, col::accent);
        setColour (ProgressBar::foregroundColourId, col::accent);
        setColour (ProgressBar::backgroundColourId, tok::surface3);
        setColour (HyperlinkButton::textColourId, col::accent);
        setColour (GroupComponent::outlineColourId, tok::border);
        setColour (GroupComponent::textColourId, tok::textMuted);
        setColour (TabbedButtonBar::tabOutlineColourId, tok::border);
        setColour (TabbedButtonBar::frontOutlineColourId, col::accent);
        setColour (MidiKeyboardComponent::keyDownOverlayColourId, col::accent.withAlpha (0.6f));
    }

    Font getTextButtonFont (TextButton&, int h) override { return tok::font (jmin (tok::fsBody, h * 0.48f), true); }
    Font getComboBoxFont (ComboBox&) override { return tok::font (tok::fsBody); }
    Font getPopupMenuFont() override { return tok::font (tok::fsBody + 0.5f); }
    Font getLabelFont (Label& l) override { return l.getFont(); }
    Font getAlertWindowTitleFont() override { return tok::font (tok::fsHeading, true); }
    Font getAlertWindowMessageFont() override { return tok::font (tok::fsBody); }
    Font getAlertWindowFont() override { return tok::font (tok::fsBody); }

    static void focusRing (Graphics& g, Component& c, Rectangle<float> r, float radius)
    {
        if (c.hasKeyboardFocus (false) && c.isShowing()) { g.setColour (col::accent.withAlpha (0.9f)); g.drawRoundedRectangle (r.expanded (1.0f), radius + 1.0f, tok::focusRing); }
    }

    // buttons: neutral raised surface, accent fill only when "on"
    void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        Colour c = on ? col::accent : tok::surface3;
        if (! b.isEnabled()) c = tok::surface2;
        else if (down) c = on ? col::accent.darker (0.2f) : tok::surface2;
        else if (over) c = on ? col::accent.brighter (0.08f) : tok::surface4;
        if (tok::coil)
        {
            auto shape = coil::leaf (r, 9.0f);
            ColourGradient gr (c.brighter (on ? 0.12f : 0.06f), 0, r.getY(), c.darker (0.12f), 0, r.getBottom(), false); g.setGradientFill (gr); g.fillPath (shape);
            g.setColour (on ? col::accent.brighter (0.2f) : (over ? tok::borderStrong : tok::border)); g.strokePath (shape, PathStrokeType (1.0f));
            focusRing (g, b, r, 8.0f);
            return;
        }
        g.setColour (c); g.fillRoundedRectangle (r, tok::radiusSm);
        g.setColour (on ? col::accent.brighter (0.15f) : (over ? tok::borderStrong : tok::border));
        g.drawRoundedRectangle (r, tok::radiusSm, 1.0f);
        focusRing (g, b, r, tok::radiusSm);
    }
    void drawButtonText (Graphics& g, TextButton& b, bool, bool) override
    {
        g.setColour (b.getToggleState() ? tok::onAccent() : (b.isEnabled() ? tok::text : tok::textFaint));
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), Justification::centred, 1);
    }

    void drawComboBox (Graphics& g, int w, int h, bool down, int, int, int, int, ComboBox& box) override
    {
        auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        const bool over = box.isMouseOver (true);
        const auto shape = [&] { if (tok::coil) return coil::leaf (r, 9.0f); Path q; q.addRoundedRectangle (r, tok::radiusSm); return q; }();
        g.setColour (down ? tok::surface2 : (over ? tok::surface4 : tok::surface3)); g.fillPath (shape);
        g.setColour (over ? tok::borderStrong : tok::border); g.strokePath (shape, PathStrokeType (1.0f));
        Path p; const float ax = (float) w - 12.0f, ay = h * 0.5f;
        p.startNewSubPath (ax - 3.5f, ay - 1.5f); p.lineTo (ax, ay + 2.0f); p.lineTo (ax + 3.5f, ay - 1.5f);
        g.setColour (tok::textMuted); g.strokePath (p, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
        focusRing (g, box, r, tok::radiusSm);
    }
    void positionComboBoxText (ComboBox& box, Label& l) override { l.setBounds (6, 1, box.getWidth() - 24, box.getHeight() - 2); l.setFont (getComboBoxFont (box)); }

    // knobs: thin track ring, value arc in the accent, a flat cap with a pointer line
    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
    {
        auto b = Rectangle<int> (x, y, w, h).toFloat().reduced (2.0f);
        const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f, cx = b.getCentreX(), cy = b.getCentreY();
        const float ang = a0 + pos * (a1 - a0);
        const bool bip = (bool) s.getProperties().getWithDefault ("bipolar", false);
        const float from = bip ? (a0 + a1) * 0.5f : a0;
        if (tok::coil)
        {
            const float th = jmax (2.2f, r * 0.2f), rad = r - th * 0.85f;
            Path bed; bed.addCentredArc (cx, cy, rad, rad, 0, a0, a1, true);
            g.setColour (tok::surface3); g.strokePath (bed, PathStrokeType (th * 0.5f, PathStrokeType::curved, PathStrokeType::rounded));
            const float cap = rad - th * 0.95f;
            if (cap > 3.0f)
            {
                ColourGradient cg (s.isMouseOverOrDragging() ? tok::surface4.brighter (0.1f) : tok::surface4, cx - cap * 0.4f, cy - cap, tok::surface1, cx + cap * 0.4f, cy + cap, false);
                g.setGradientFill (cg); g.fillEllipse (cx - cap, cy - cap, cap * 2, cap * 2); g.setColour (tok::borderStrong.withAlpha (0.7f)); g.drawEllipse (cx - cap, cy - cap, cap * 2, cap * 2, 1.0f);
            }
            coil::ring (g, cx, cy, rad, from, ang, th, s.isEnabled() ? col::accent : tok::textFaint);
            if (s.hasKeyboardFocus (false)) { g.setColour (col::accent.withAlpha (0.8f)); g.drawEllipse (b.reduced (-1.0f), tok::focusRing * 0.75f); }
            return;
        }
        const float ring = jmax (2.0f, r * 0.14f);
        Path track; track.addCentredArc (cx, cy, r - ring * 0.5f, r - ring * 0.5f, 0, a0, a1, true);
        g.setColour (tok::border); g.strokePath (track, PathStrokeType (ring, PathStrokeType::curved, PathStrokeType::rounded));
        if (std::abs (ang - from) > 0.01f)
        {
            Path v; v.addCentredArc (cx, cy, r - ring * 0.5f, r - ring * 0.5f, 0, jmin (from, ang), jmax (from, ang), true);
            g.setColour (s.isEnabled() ? col::accent : tok::textFaint); g.strokePath (v, PathStrokeType (ring, PathStrokeType::curved, PathStrokeType::rounded));
        }
        const float capR = r - ring - 2.0f;
        if (capR > 2.0f)
        {
            g.setColour (s.isMouseOverOrDragging() ? tok::surface4 : tok::surface3); g.fillEllipse (cx - capR, cy - capR, capR * 2, capR * 2);
            g.setColour (tok::borderStrong); g.drawEllipse (cx - capR, cy - capR, capR * 2, capR * 2, 1.0f);
            g.setColour (tok::anaconda ? col::accent : tok::text);
            g.drawLine (cx + capR * 0.25f * std::sin (ang), cy - capR * 0.25f * std::cos (ang), cx + capR * 0.85f * std::sin (ang), cy - capR * 0.85f * std::cos (ang), jmax (1.5f, r * 0.08f));
        }
        if (s.hasKeyboardFocus (false)) { g.setColour (col::accent.withAlpha (0.8f)); g.drawEllipse (b.reduced (-1.0f), tok::focusRing * 0.75f); }
    }

    // faders / sliders: a slim track, accent fill, neutral cap
    void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle st, Slider& s) override
    {
        const bool over = s.isMouseOverOrDragging();
        if (st == Slider::LinearVertical)
        {
            const float cx = x + w * 0.5f;
            g.setColour (tok::surface0); g.fillRoundedRectangle (cx - 2.5f, (float) y, 5, (float) h, 2.5f);
            g.setColour (tok::border); g.drawRoundedRectangle (cx - 2.5f, (float) y, 5, (float) h, 2.5f, 1.0f);
            g.setColour (col::accent.withAlpha (0.85f)); g.fillRoundedRectangle (cx - 1.5f, pos, 3, (float) (y + h) - pos, 1.5f);
            if (tok::coil)
            {
                // a fang: broad at the top, a point where the level is read
                auto cr = Rectangle<float> (cx - 11, pos - 13, 22, 24); auto fang = coil::scale (cr);
                g.setColour (Colours::black.withAlpha (0.4f)); g.fillPath (fang, AffineTransform::translation (0, 2));
                ColourGradient fg (over ? Colours::white : tok::bone, 0, cr.getY(), tok::bone.darker (0.45f), 0, cr.getBottom(), false); g.setGradientFill (fg); g.fillPath (fang);
                g.setColour (tok::surface0.withAlpha (0.55f)); for (int k = 0; k < 3; ++k) g.drawLine (cx - 6, cr.getY() + 5 + (float) k * 4, cx + 6, cr.getY() + 5 + (float) k * 4, 1.0f);
                if (s.hasKeyboardFocus (false)) { g.setColour (col::accent.withAlpha (0.7f)); g.drawRect (Rectangle<int> (x, y, w, h).toFloat(), 1.0f); }
                return;
            }
            auto cap = Rectangle<float> (cx - 12, pos - 6, 24, 12);
            tok::popupShadow().drawForRectangle (g, cap.toNearestInt());
            g.setColour (over ? Colour (0xffeceff2) : col::bone); g.fillRoundedRectangle (cap, 3);
            g.setColour (tok::surface0); g.drawLine (cx - 7, pos, cx + 7, pos, 1.5f);
        }
        else
        {
            const float cy = y + h * 0.5f;
            g.setColour (tok::surface0); g.fillRoundedRectangle ((float) x, cy - 2.5f, (float) w, 5, 2.5f);
            g.setColour (col::accent.withAlpha (0.85f)); g.fillRoundedRectangle ((float) x, cy - 1.5f, pos - x, 3, 1.5f);
            g.setColour (over ? Colour (0xffeceff2) : col::bone); g.fillEllipse (pos - 6, cy - 6, 12, 12);
            g.setColour (tok::surface0.withAlpha (0.6f)); g.drawEllipse (pos - 6, cy - 6, 12, 12, 1.0f);
        }
        if (s.hasKeyboardFocus (false)) { g.setColour (col::accent.withAlpha (0.7f)); g.drawRect (Rectangle<int> (x, y, w, h).toFloat(), 1.0f); }
    }

    // menu bar: quiet text, a soft pill on hover / open
    void drawMenuBarBackground (Graphics&, int, int, bool, MenuBarComponent&) override {}
    int getMenuBarItemWidth (MenuBarComponent&, int, const String& text) override
    {
        if (tok::anaconda) return (int) GlyphArrangement::getStringWidth (tok::font (13.0f, true), text) + 18;
        return (int) GlyphArrangement::getStringWidth (tok::font (tok::fsBody), text.toLowerCase().substring (0, 1).toUpperCase() + text.toLowerCase().substring (1)) + 20; }
    Font getMenuBarFont (MenuBarComponent&, int, const String&) override { return tok::anaconda ? tok::font (13.0f, true) : tok::font (tok::fsBody); }
    void drawMenuBarItem (Graphics& g, int w, int h, int, const String& text, bool over, bool open, bool, MenuBarComponent&) override
    {
        if (tok::anaconda)   // red caps, like the original mockup
        {
            if (over || open) { g.setColour (col::accent.withAlpha (0.25f)); g.fillRoundedRectangle (1.0f, 3.0f, w - 2.0f, h - 6.0f, 3.0f); }
            g.setColour (over || open ? col::accent.brighter (0.3f) : col::accent.darker (0.12f));
            g.setFont (tok::font (13.0f, true));
            g.drawText (text, 0, 0, w, h, Justification::centred);
            return;
        }
        if (over || open)
        {
            if (tok::coil) { g.setColour (open ? col::accent : tok::surface4); g.fillPath (coil::leaf (Rectangle<float> (2.0f, 3.0f, w - 4.0f, h - 6.0f), 8.0f)); if (open) { g.setColour (tok::onAccent()); g.setFont (tok::font (tok::fsBody)); g.drawText (text.substring (0, 1) + text.substring (1).toLowerCase(), 0, 0, w, h, Justification::centred); return; } }
            else { g.setColour (open ? tok::surface4 : tok::surface3); g.fillRoundedRectangle (2.0f, 4.0f, w - 4.0f, h - 8.0f, tok::radiusSm); }
        }
        g.setColour (over || open ? tok::text : tok::textMuted);
        g.setFont (tok::font (tok::fsBody));
        g.drawText (text.toLowerCase().substring (0, 1).toUpperCase() + text.toLowerCase().substring (1), 0, 0, w, h, Justification::centred);
    }

    // popup menus
    void drawPopupMenuBackground (Graphics& g, int w, int h) override
    {
        g.fillAll (tok::surface2);
        g.setColour (tok::borderStrong); g.drawRect (0, 0, w, h, 1);
    }
    void drawPopupMenuItem (Graphics& g, const Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                            const String& text, const String& shortcutKeyText, const Drawable* icon, const Colour* textColour) override
    {
        if (isSeparator) { g.setColour (tok::border); g.fillRect (area.reduced (8, 0).withHeight (1).withY (area.getCentreY())); return; }
        auto r = area.reduced (4, 1);
        if (isHighlighted && isActive) { g.setColour (tok::surface4); if (tok::coil) { g.fillPath (coil::leaf (r.toFloat(), 8.0f)); g.setColour (col::accent); g.fillRect (r.toFloat().withWidth (2.5f).reduced (0, 4)); } else g.fillRoundedRectangle (r.toFloat(), tok::radiusSm); }
        const Colour ink = ! isActive ? tok::textFaint : (textColour != nullptr ? *textColour : tok::text);
        auto tickArea = r.removeFromLeft (22);
        if (isTicked)
        {
            Path p; auto t = tickArea.toFloat().withSizeKeepingCentre (9, 9);
            p.startNewSubPath (t.getX(), t.getCentreY()); p.lineTo (t.getX() + 3.5f, t.getBottom()); p.lineTo (t.getRight(), t.getY());
            g.setColour (col::accent); g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        else if (icon != nullptr) icon->drawWithin (g, tickArea.toFloat().reduced (4), RectanglePlacement::centred, 1.0f);
        if (hasSubMenu)
        {
            auto a = r.removeFromRight (14).toFloat();
            Path p; p.startNewSubPath (a.getCentreX() - 2, a.getCentreY() - 3.5f); p.lineTo (a.getCentreX() + 1.5f, a.getCentreY()); p.lineTo (a.getCentreX() - 2, a.getCentreY() + 3.5f);
            g.setColour (tok::textMuted); g.strokePath (p, PathStrokeType (1.3f));
        }
        g.setFont (getPopupMenuFont());
        if (shortcutKeyText.isNotEmpty())
        {
            g.setColour (tok::textFaint); g.setFont (tok::font (tok::fsSmall));
            g.drawText (shortcutKeyText, r.withTrimmedRight (6), Justification::centredRight, true);
            g.setFont (getPopupMenuFont());
        }
        g.setColour (ink);
        g.drawFittedText (text, r.withTrimmedRight (shortcutKeyText.isNotEmpty() ? 90 : 4), Justification::centredLeft, 1);
    }
    void drawPopupMenuSectionHeader (Graphics& g, const Rectangle<int>& area, const String& name) override
    {
        g.setColour (tok::textFaint); g.setFont (tok::font (tok::fsCaption, true));
        g.drawFittedText (name.toUpperCase(), area.reduced (26, 0), Justification::bottomLeft, 1);
    }
    void getIdealPopupMenuItemSize (const String& text, bool isSeparator, int standardHeight, int& w, int& h) override
    {
        if (isSeparator) { w = 50; h = 9; return; }
        h = standardHeight > 0 ? standardHeight : 26;
        w = (int) GlyphArrangement::getStringWidth (getPopupMenuFont(), text) + 60;
    }
    int getPopupMenuBorderSize() override { return 4; }

    // scrollbars: slim, appear stronger on hover
    void drawScrollbar (Graphics& g, ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize, bool over, bool down) override
    {
        Rectangle<float> t = vertical ? Rectangle<float> ((float) x, (float) thumbStart, (float) w, (float) thumbSize) : Rectangle<float> ((float) thumbStart, (float) y, (float) thumbSize, (float) h);
        // a visible track, and a thumb that's easy to see and grab (it fattens under the mouse)
        auto track = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        g.setColour (tok::surface0.withAlpha (0.85f)); g.fillRect (track);
        const float thick = over || down ? 9.0f : 7.0f;
        t = vertical ? t.withSizeKeepingCentre (thick, jmax (16.0f, t.getHeight() - 4)) : t.withSizeKeepingCentre (jmax (16.0f, t.getWidth() - 4), thick);
        g.setColour (down ? tok::text.withAlpha (0.75f) : (over ? tok::textMuted : tok::textFaint.withAlpha (0.9f))); g.fillRoundedRectangle (t, thick * 0.5f);
    }
    int getDefaultScrollbarWidth() override { return 11; }

    // toggles: pill with an LED dot
    void drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = b.getToggleState();
        g.setColour (on ? tok::accentSoft() : (over ? tok::surface4 : tok::surface3));
        g.fillRoundedRectangle (r, tok::radiusSm);
        g.setColour (on ? col::accent.withAlpha (0.7f) : (over ? tok::borderStrong : tok::border));
        g.drawRoundedRectangle (r, tok::radiusSm, 1.0f);
        auto led = r.removeFromLeft (r.getHeight()).reduced (r.getHeight() * 0.34f);
        g.setColour (on ? col::accent : tok::borderStrong); g.fillEllipse (led);
        g.setColour (on ? tok::text : tok::textMuted);
        g.setFont (tok::font (tok::fsSmall, true));
        g.drawFittedText (b.getButtonText(), r.toNearestInt().withTrimmedRight (6), Justification::centred, 1);
        focusRing (g, b, b.getLocalBounds().toFloat().reduced (1.0f), tok::radiusSm);
    }

    // tooltips
    Rectangle<int> getTooltipBounds (const String& tip, Point<int> pos, Rectangle<int> parent) override
    {
        const int w = jmin (360, (int) GlyphArrangement::getStringWidth (tok::font (tok::fsSmall), tip) + 20), lines = 1 + (int) GlyphArrangement::getStringWidth (tok::font (tok::fsSmall), tip) / 340;
        const int h = 10 + lines * 16;
        return Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 18, pos.y > parent.getCentreY() ? pos.y - (h + 8) : pos.y + 18, w, h).constrainedWithin (parent);
    }
    void drawTooltip (Graphics& g, const String& text, int w, int h) override
    {
        g.setColour (tok::surface3); g.fillRoundedRectangle (0, 0, (float) w, (float) h, tok::radiusSm);
        g.setColour (tok::borderStrong); g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, tok::radiusSm, 1.0f);
        g.setColour (tok::text); g.setFont (tok::font (tok::fsSmall));
        g.drawFittedText (text, Rectangle<int> (w, h).reduced (10, 4), Justification::centredLeft, 6);
    }

    // text fields
    void fillTextEditorBackground (Graphics& g, int w, int h, TextEditor&) override { g.setColour (tok::surface0); g.fillRoundedRectangle (0, 0, (float) w, (float) h, tok::radiusSm); }
    void drawTextEditorOutline (Graphics& g, int w, int h, TextEditor& t) override
    {
        if (! t.isEnabled()) return;
        g.setColour (t.hasKeyboardFocus (true) && ! t.isReadOnly() ? col::accent : tok::border);
        g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, tok::radiusSm, t.hasKeyboardFocus (true) && ! t.isReadOnly() ? 1.5f : 1.0f);
    }

    // dialogs
    void drawAlertBox (Graphics& g, AlertWindow& a, const Rectangle<int>& textArea, TextLayout& layout) override
    {
        auto r = a.getLocalBounds().toFloat();
        g.setColour (tok::surface1); g.fillRoundedRectangle (r, tok::radiusMd);
        g.setColour (tok::borderStrong); g.drawRoundedRectangle (r.reduced (0.5f), tok::radiusMd, 1.0f);
        g.setColour (col::accent); g.fillRect (r.removeFromTop (2.0f).reduced (tok::radiusMd, 0));
        layout.draw (g, textArea.toFloat());
    }
    int getAlertWindowButtonHeight() override { return 30; }

    // document windows (plugin windows, pop-outs) use the native title bar; the rest stays consistent
    void drawCornerResizer (Graphics& g, int w, int h, bool over, bool) override
    {
        g.setColour (over ? tok::textMuted : tok::borderStrong);
        for (int i = 1; i <= 3; ++i) g.drawLine ((float) w - i * 4.0f, (float) h - 1.0f, (float) w - 1.0f, (float) h - i * 4.0f, 1.0f);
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
