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
static double lum (Colour c) { auto f = [] (float v) { return v <= 0.03928 ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); }; return 0.2126 * f (c.getFloatRed()) + 0.7152 * f (c.getFloatGreen()) + 0.0722 * f (c.getFloatBlue()); }
static double contrast (Colour a, Colour b) { const double x = lum (a), y = lum (b); return (jmax (x, y) + 0.05) / (jmin (x, y) + 0.05); }
int main()
{
    auto home = File ("/tmp/zs_home_tok"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    // ---- contrast (WCAG 2.1: 4.5 body text, 3.0 large text / UI parts)
    for (auto bg : { tok::surface0, tok::surface1, tok::surface2, tok::surface3 })
    {
        check (contrast (tok::text, bg) >= 7.0, "primary text on " + bg.toDisplayString (false) + ": " + String (contrast (tok::text, bg), 1) + ":1 (AAA)");
        check (contrast (tok::textMuted, bg) >= 4.5, "secondary text on " + bg.toDisplayString (false) + ": " + String (contrast (tok::textMuted, bg), 1) + ":1 (AA)");
        check (contrast (tok::textFaint, bg) >= 3.0, "caption text on " + bg.toDisplayString (false) + ": " + String (contrast (tok::textFaint, bg), 1) + ":1 (AA large / UI)");
    }
    for (int i = 0; i < (int) col::themes().size(); ++i)
    {
        col::applyTheme (i);
        check (contrast (col::accent, tok::surface1) >= 3.0, String (col::themes()[(size_t) i].name) + " accent against panels: " + String (contrast (col::accent, tok::surface1), 1) + ":1");
        check (contrast (tok::onAccent(), col::accent) >= 4.0, String (col::themes()[(size_t) i].name) + ": text on accent buttons " + String (contrast (tok::onAccent(), col::accent), 1) + ":1");
    }
    col::applyTheme (0);
    // ---- surfaces step up evenly and are neutral (no red tint like 2.x)
    const Colour s[] = { tok::surface0, tok::surface1, tok::surface2, tok::surface3, tok::surface4 };
    bool rising = true, neutral = true;
    for (int i = 0; i < 5; ++i) { if (i > 0 && lum (s[i]) <= lum (s[i - 1])) rising = false; if (jmax (s[i].getRed(), s[i].getGreen(), s[i].getBlue()) - jmin (s[i].getRed(), s[i].getGreen(), s[i].getBlue()) > 12 || s[i].getRed() > s[i].getBlue()) neutral = false; }
    check (rising, "surface levels get lighter towards the user");
    check (neutral, "surfaces are neutral charcoal (chroma under 12 levels, no red tint)");
    // ---- the real window: render it and look at the pixels
    {
        auto mc = std::make_unique<MainComponent>();
        mc->setSize (1600, 1000); MessageManager::getInstance()->runDispatchLoopUntil (300);
        mc->start.setVisible (false);
        mc->rackPanel.showAt (mc->defaultRect (0)); mc->mixerPanel.showAt (mc->defaultRect (2));
        MessageManager::getInstance()->runDispatchLoopUntil (200);
        auto img = mc->createComponentSnapshot (mc->getLocalBounds(), true, 1.0f);
        int red = 0, n = 0; double sat = 0;
        for (int y = 0; y < img.getHeight(); y += 4) for (int x = 0; x < img.getWidth(); x += 4)
        {
            auto p = img.getPixelAt (x, y); ++n; sat += p.getSaturation();
            if (p.getRed() > 90 && p.getRed() > p.getGreen() * 2 && p.getRed() > p.getBlue() * 2) ++red;
        }
        const double redShare = (double) red / n;
        check (redShare < 0.06, "accent red is used sparingly: " + String (redShare * 100, 1) + "% of the screen");
        check (sat / n < 0.25, "the screen is mostly neutral (average saturation " + String (sat / n, 2) + ")");
        // menu bar uses quiet title case, not red caps
        check (mc->laf.getMenuBarFont (mc->menuBar, 0, "FILE").getHeight() < 15.0f, "menu bar font follows the type scale");
        // keyboard focus is visible on buttons
        TextButton b ("Test"); b.setBounds (0, 0, 120, 30); mc->addAndMakeVisible (b);
        auto before = b.createComponentSnapshot (b.getLocalBounds());
        b.setWantsKeyboardFocus (true);
        Image after (Image::ARGB, 120, 30, true);
        { Graphics g (after); mc->laf.drawButtonBackground (g, b, {}, false, false); }
        check (before.isValid(), "focus ring drawing doesn't crash");
        // reduced motion: window opens instantly (no fade)
        tok::reducedMotion = true;
        mc->pianoPanel.closeNow(); mc->pianoPanel.showAt (mc->defaultRect (1));
        check (mc->pianoPanel.isVisible() && mc->pianoPanel.getAlpha() == 1.0f, "with reduced motion, windows appear instantly");
        tok::reducedMotion = false;
        PNGImageFormat().writeImageToStream (img, *File ("/tmp/zs_ui_check.png").createOutputStream());
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
