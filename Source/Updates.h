// Zone Studios - "a new version is out": asks GitHub which release is the newest and shows a card when it's newer than this one.
// Publishing a GitHub Release is all it takes for every user to be told. Nothing is downloaded or installed by itself.
#pragma once
#include "Theme.h"

namespace zs
{

namespace updates
{
    struct Release { String version, notes; bool ok = false; };
    inline const char* page() { return "https://github.com/zachrii/ZoneStudios/releases/latest"; }

    // "v3.10.0" is newer than "3.9": numbers are compared one by one, not as text
    inline bool isNewer (const String& candidate, const String& current)
    {
        auto parts = [] (const String& s) { std::array<int, 4> n {}; auto t = StringArray::fromTokens (s.trim().trimCharactersAtStart ("vV").upToFirstOccurrenceOf ("-", false, false), ".", ""); for (int i = 0; i < jmin (4, t.size()); ++i) n[(size_t) i] = t[i].getIntValue(); return n; };
        return candidate.containsAnyOf ("0123456789") && parts (candidate) > parts (current);
    }
    inline Release parse (const String& json)
    {
        Release r;
        auto v = JSON::parse (json);
        if (! v.isObject() || (bool) v.getProperty ("draft", false) || (bool) v.getProperty ("prerelease", false)) return r;
        r.version = v.getProperty ("tag_name", "").toString().trimCharactersAtStart ("vV").substring (0, 20);
        // plain text only: no markdown marks, no links, a handful of lines
        StringArray out;
        for (auto l : StringArray::fromLines (v.getProperty ("body", "").toString().substring (0, 4000)))
        {
            l = l.removeCharacters ("*`#>\r").trim().trimCharactersAtStart ("-").trim();
            if (l.isNotEmpty() && ! l.containsIgnoreCase ("http") && out.size() < 5) out.add (l.substring (0, 140));
        }
        r.notes = out.joinIntoString ("\n"); r.ok = r.version.isNotEmpty();
        return r;
    }
    // asks in the background; the answer comes back on the message thread (ok = false when offline)
    inline void check (std::function<void (Release)> done)
    {
        Thread::launch ([done]
        {
            Release r; int status = 0;
            if (auto in = URL ("https://api.github.com/repos/zachrii/ZoneStudios/releases/latest").createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                              .withConnectionTimeoutMs (8000).withNumRedirectsToFollow (3).withStatusCode (&status).withExtraHeaders ("Accept: application/vnd.github+json\r\nUser-Agent: ZoneStudios\r\n")))
                if (status == 200) { MemoryBlock mb; in->readIntoMemoryBlock (mb, 256 * 1024); r = parse (mb.toString()); }
            MessageManager::callAsync ([done, r] { done (r); });
        });
    }
}

// the card: what's new, and what to do about it
class UpdateCard : public Component
{
public:
    std::function<void()> onSkip;
    UpdateCard()
    {
        for (auto* b : { &get, &later, &skip }) addAndMakeVisible (b);
        get.setButtonText ("GET IT"); later.setButtonText ("LATER"); skip.setButtonText ("SKIP THIS ONE");
        get.setToggleState (true, dontSendNotification);
        setHelp (get, "Opens the download page in your web browser. Save your project first, then install the new version over this one");
        setHelp (later, "Hide this until the next time Zone Studios starts"); setHelp (skip, "Don't mention this version again");
        get.onClick = [this] { URL (updates::page()).launchInDefaultBrowser(); setVisible (false); };
        later.onClick = [this] { setVisible (false); };
        skip.onClick = [this] { setVisible (false); if (onSkip) onSkip(); };
        setTitle ("New version available");
    }
    void show (const updates::Release& r, const String& current)
    {
        release = r; now = current; setVisible (true); toFront (false); repaint();
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (6); Path shape; if (tok::coil) shape = coil::leaf (r, 20.0f, 6.0f); else shape.addRoundedRectangle (r, tok::radiusLg);
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillPath (shape, AffineTransform::translation (0, 3));
        g.setColour (tok::surface2); g.fillPath (shape); g.setColour (col::accent); g.strokePath (shape, PathStrokeType (1.6f));
        auto t = getLocalBounds().reduced (24, 18);
        g.setColour (tok::text); g.setFont (tok::font (17.0f, true)); g.drawText ("Zone Studios " + release.version + " is here", t.removeFromTop (24), Justification::centredLeft, true);
        g.setColour (tok::textMuted); g.setFont (tok::font (tok::fsSmall)); g.drawText ("You have " + now, t.removeFromTop (18), Justification::centredLeft);
        t.removeFromTop (6); g.setColour (tok::text); g.setFont (tok::font (tok::fsBody));
        g.drawFittedText (release.notes.isNotEmpty() ? release.notes : String ("Fixes and improvements."), t.withTrimmedBottom (38), Justification::topLeft, 6, 1.0f);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (24, 18).removeFromBottom (30);
        get.setBounds (r.removeFromLeft (96)); r.removeFromLeft (8); later.setBounds (r.removeFromLeft (84)); r.removeFromLeft (8); skip.setBounds (r.removeFromLeft (124));
    }
    updates::Release release; String now;
    TextButton get, later, skip;
};

} // namespace zs
