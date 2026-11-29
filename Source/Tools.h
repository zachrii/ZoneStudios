// Zone Studios - tools: Loop Starter (genre beat generator), Zone Assistant (type what you want), Audio Logger
#pragma once
#include "AppState.h"
#include "PianoRoll.h"
#include <random>

namespace zs
{

// ------------------------------------------------------------------------------------------------ Loop Starter
class LoopStarter : public Component
{
public:
    explicit LoopStarter (AppState& s) : st (s)
    {
        const StringArray genres { "Trap", "Drill", "Underground", "Rage", "Pop", "R&B", "Lo-Fi" };
        for (int i = 0; i < genres.size(); ++i)
        {
            auto* b = genreBtns.add (new TextButton (genres[i]));
            b->setRadioGroupId (501); b->setClickingTogglesState (true);
            b->onClick = [this, i] { genre = i; };
            addAndMakeVisible (b);
        }
        genreBtns[0]->setToggleState (true, dontSendNotification);
        addAndMakeVisible (rollB); rollB.setButtonText ("ROLL THE DICE");
        rollB.setComponentID ("loopRoll");
        rollB.onClick = [this] { roll(); };
        addAndMakeVisible (keepB); keepB.setButtonText ("KEEP IT");
        keepB.onClick = [this] { keep(); };
        addAndMakeVisible (lockDrums); lockDrums.setButtonText ("Lock drums");
        addAndMakeVisible (lockMelody); lockMelody.setButtonText ("Lock melody");
        setHelp (rollB, "Builds a fresh beat from the sound pack in your genre and plays it. Roll again for a new one.");
        setHelp (keepB, "Keep this loop: it stays as a pattern you can edit, and the next roll starts a new one");
    }

    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff0b0304));
        g.setColour (col::accent); g.setFont (zfont (18.0f, true));
        g.drawText ("LOOP STARTER", 14, 8, 300, 26, Justification::centredLeft);
        g.setColour (col::dim); g.setFont (zfont (12.5f));
        g.drawFittedText ("Pick a genre and roll. Zone Studios picks sounds from your pack that fit together and writes drums, an 808 and a melody in your key.",
                          Rectangle<int> (14, 34, getWidth() - 28, 34), Justification::topLeft, 2);
        g.setColour (col::bone); g.setFont (zfont (13.0f));
        g.drawFittedText (status, Rectangle<int> (14, getHeight() - 60, getWidth() - 28, 44), Justification::topLeft, 3);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14).withTrimmedTop (62);
        auto row = r.removeFromTop (32);
        const int w = row.getWidth() / jmax (1, genreBtns.size());
        for (auto* b : genreBtns) b->setBounds (row.removeFromLeft (w).reduced (2, 0));
        r.removeFromTop (12);
        row = r.removeFromTop (40);
        rollB.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2, 0)); keepB.setBounds (row.reduced (2, 0));
        r.removeFromTop (8);
        row = r.removeFromTop (24);
        lockDrums.setBounds (row.removeFromLeft (140)); lockMelody.setBounds (row.removeFromLeft (140));
    }

    void rollGenre (const String& g)
    {
        const StringArray genres { "trap", "drill", "underground", "rage", "pop", "r&b", "lo-fi" };
        for (int i = 0; i < genres.size(); ++i) if (g.toLowerCase().contains (genres[i]) || genres[i].contains (g.toLowerCase())) { genre = i; genreBtns[i]->setToggleState (true, dontSendNotification); }
        roll();
    }

    void roll()
    {
        Packs::ensureBuilt();
        std::mt19937 rng ((unsigned) Time::getMillisecondCounter());
        auto pick = [&] (const String& folder) -> File
        {
            auto files = Packs::kit().getChildFile (folder).findChildFiles (File::findFiles, false, "*.wav");
            return files.isEmpty() ? File() : files[(int) (rng() % (unsigned) files.size())];
        };
        struct G { double bpm; int key; int scale; int prog; int synth; };
        const G gs[] = { { 140, 9, 2, 0, 0 }, { 142, 1, 2, 2, 2 }, { 150, 4, 2, 3, 7 }, { 160, 6, 2, 1, 3 }, { 108, 0, 1, 4, 11 }, { 88, 3, 1, 6, 6 }, { 82, 5, 1, 6, 12 } };
        const auto& gg = gs[genre];
        const bool trapLike = genre <= 3;
        std::uniform_int_distribution<int> coin (0, 1), d4 (0, 3);

        st.checkpoint();
        st.edit ([&] (Project& p)
        {
            p.bpm = gg.bpm + (int) (rng() % 5) - 2; p.key = (gg.key + (int) (rng() % 3) * 5) % 12; p.scale = gg.scale;
            // pattern
            if (! isPositiveAndBelow (lsPattern, (int) p.patterns.size()) || ! p.patterns[(size_t) lsPattern].name.startsWith ("Loop Starter"))
            {
                Pattern np; np.name = "Loop Starter"; p.patterns.push_back (np); lsPattern = (int) p.patterns.size() - 1;
            }
            auto& pat = p.patterns[(size_t) lsPattern];
            pat.lengthSteps = trapLike ? 32 : 16;
            const int L = pat.lengthSteps;
            auto channel = [&] (const String& role, const File& f, int root) -> int
            {
                for (int i = 0; i < (int) p.channels.size(); ++i) if (p.channels[(size_t) i].name.startsWith ("LS " + role))
                {
                    if (! (role == "Melody" ? lockMelody.getToggleState() : lockDrums.getToggleState()) && f.existsAsFile())
                    { p.channels[(size_t) i].samplePath = f.getFullPathName(); p.channels[(size_t) i].type = InstType::Sampler; }
                    return i;
                }
                Channel c = f.existsAsFile() ? AppState::makeSampler (f) : AppState::makeDrum (DrumKind::Kick);
                c.name = "LS " + role; c.rootNote = root;
                int ins = 0; for (auto& ch : p.channels) ins = jmax (ins, ch.mixerTrack);
                c.mixerTrack = jlimit (1, kNumMixerTracks - 1, ins + 1);
                p.mixer[(size_t) c.mixerTrack]->name = role;
                c.colour = col::channelColour ((int) p.channels.size());
                p.channels.push_back (c);
                return (int) p.channels.size() - 1;
            };
            const int kick = channel ("Kick", pick ("Kicks"), 60), snare = channel ("Snare", pick (coin (rng) ? "Claps" : "Snares"), 60);
            const int hat = channel ("Hat", pick ("Hi-Hats"), 60), oh = channel ("Open Hat", pick ("Open Hats"), 60);
            const int bass = channel ("808", pick ("808s"), 36), perc = channel ("Perc", pick ("Percs"), 60);
            int mel = -1;
            for (int i = 0; i < (int) p.channels.size(); ++i) if (p.channels[(size_t) i].name == "LS Melody") mel = i;
            if (mel < 0)
            {
                Channel c = AppState::makeSynth (gg.synth); c.name = "LS Melody";
                int ins = 0; for (auto& ch : p.channels) ins = jmax (ins, ch.mixerTrack);
                c.mixerTrack = jlimit (1, kNumMixerTracks - 1, ins + 1); p.mixer[(size_t) c.mixerTrack]->name = "Melody";
                c.colour = col::channelColour ((int) p.channels.size());
                p.channels.push_back (c); mel = (int) p.channels.size() - 1;
            }
            else if (! lockMelody.getToggleState())
            {
                auto& c = p.channels[(size_t) mel];
                const int presets[] = { 0, 1, 2, 3, 4, 6, 7, 8, 11, 12, 13 };
                c.synthPreset = presets[rng() % 11]; c.synth = synthPresets()[(size_t) c.synthPreset].p;
            }
            auto& N = pat;
            auto put = [&] (int ch, double s, int pitch, double len = 1, float vel = 0.85f, bool slide = false)
            { if (s < L) { Note n; n.pitch = pitch; n.start = s; n.length = len; n.velocity = vel; n.slide = slide; N.forChannel (ch).push_back (n); } };
            auto clear = [&] (int ch) { N.forChannel (ch).clear(); };
            if (! lockDrums.getToggleState())
            {
                for (int ch : { kick, snare, hat, oh, perc }) clear (ch);
                if (trapLike)
                {
                    const int snareAt = genre == 1 ? 12 : 8;            // drill = late snare
                    for (int bar = 0; bar < 2; ++bar) { put (snare, bar * 16 + snareAt, 60); if (genre == 1) put (snare, bar * 16 + snareAt + 16 - 4, 60); }
                    const std::vector<std::vector<int>> kicks { { 0, 10, 16, 26 }, { 0, 7, 16, 22, 26 }, { 0, 3, 16, 19, 22 }, { 0, 11, 14, 16, 27 } };
                    for (int k : kicks[(size_t) d4 (rng)]) put (kick, k, 60);
                    const int hatStep = genre == 1 ? 3 : 2;
                    for (int s = 0; s < L; s += hatStep) put (hat, s, 60, 1, s % 4 ? 0.55f : 0.8f);
                    for (int r = 0; r < 2; ++r) { const int at = 4 + (int) (rng() % 7) * 4; for (int k = 0; k < 4; ++k) put (hat, at + k * 0.5 + 0.5, 60, 0.5, 0.45f); }   // rolls
                    put (oh, 14 + (int) (rng() % 2) * 16, 60, 1, 0.6f);
                    if (coin (rng)) for (int s : { 6, 22, 29 }) put (perc, s, 60 + (int) (rng() % 5), 1, 0.6f);
                }
                else
                {
                    for (int s : { 0, 8 }) put (kick, s, 60);
                    if (coin (rng)) put (kick, 10, 60, 1, 0.7f); else put (kick, 7, 60, 1, 0.7f);
                    for (int s : { 4, 12 }) put (snare, s, 60);
                    for (int s = 0; s < L; s += 2) put (hat, s, 60, 1, s % 4 ? 0.5f : 0.7f);
                    if (genre == 6) p.swing = 0.45f; else p.swing = 0.0f;
                    put (oh, 14, 60, 1, 0.5f);
                    if (coin (rng)) put (perc, 6, 64, 1, 0.5f);
                }
            }
            // harmony
            clear (bass);
            if (! lockMelody.getToggleState()) clear (mel);
            const auto& pr = Harmony::progressions()[(size_t) (gg.prog + (int) (rng() % 2)) % Harmony::progressions().size()];
            const double chordLen = L / 4.0 >= 8 ? 8 : 4;
            const auto& iv = scaleIntervals (p.scale == 0 ? 1 : p.scale);
            int k = 0;
            for (double s = 0; s < L; s += chordLen, ++k)
            {
                const int deg = pr.degrees[(size_t) (k % (int) pr.degrees.size())];
                auto chord = Harmony::degreeChord (p.key, p.scale, deg, false);
                int root = chord.front() % 12 + 36; if (root > 43) root -= 12;
                if (trapLike) { put (bass, s, root, chordLen * 0.6, 0.9f); if (coin (rng)) put (bass, s + chordLen * 0.75, root + 12, chordLen * 0.25, 0.8f, true); }
                else put (bass, s, root, chordLen, 0.85f);
                if (! lockMelody.getToggleState())
                {
                    // a simple motif: chord tones + passing scale notes
                    for (double t = 0; t < chordLen; t += (trapLike ? 1.5 : 2))
                    {
                        const int tone = chord[(size_t) (rng() % chord.size())] + 60 + (coin (rng) && t > 0 ? iv[(size_t) (rng() % iv.size())] - iv[0] : 0);
                        if (rng() % 5 == 0) continue;
                        put (mel, s + t, snapToScale (tone, scaleMask (p.key, p.scale)), trapLike ? 1.5 : 2, 0.7f);
                    }
                }
            }
        }, true);
        st.engine.currentPattern = lsPattern;
        st.engine.songMode = false;
        st.engine.position = 0;
        st.engine.play();
        status = "Playing a " + genreBtns[genre]->getButtonText() + " loop at " + String ((int) st.project.bpm) + " BPM in " + keyNames()[st.project.key] + " " + scaleNames()[st.project.scale]
                 + ". Roll again, lock what you like, or KEEP IT.";
        st.sendChangeMessage();
        repaint();
    }

    void keep()
    {
        if (! isPositiveAndBelow (lsPattern, (int) st.project.patterns.size())) return;
        ++kept;
        st.edit ([&] (Project& p)
        {
            p.patterns[(size_t) lsPattern].name = genreBtns[genre]->getButtonText() + " Loop " + String (kept);
            for (auto& c : p.channels) if (c.name.startsWith ("LS ")) c.name = c.name.substring (3) + (kept > 1 ? " " + String (kept) : String());
        });
        status = "Kept as pattern \"" + st.project.patterns[(size_t) lsPattern].name + "\". Click in the Playlist to place it, or open the Channel Rack to change it.";
        lsPattern = -1;
        repaint();
    }

private:
    AppState& st;
    OwnedArray<TextButton> genreBtns;
    TextButton rollB, keepB;
    ToggleButton lockDrums, lockMelody;
    int genre = 0, lsPattern = -1, kept = 0;
    String status;
};

// ------------------------------------------------------------------------------------------------ Zone Assistant
class ZoneAssistant : public Component
{
public:
    // things the assistant can ask the app to do
    std::function<void (int track, const PluginDescription&)> addPlugin;
    std::function<void (const String&)> rollLoop;
    std::function<void()> organizeMixer;
    std::function<void (int track)> addZoneTune;

    explicit ZoneAssistant (AppState& s) : st (s)
    {
        addAndMakeVisible (log);
        log.setMultiLine (true); log.setReadOnly (true); log.setScrollbarsShown (true);
        log.setColour (TextEditor::backgroundColourId, Colour (0xff080203));
        log.setFont (zfont (13.5f));
        addAndMakeVisible (input);
        input.setTextToShowWhenEmpty ("Tell me what to do... e.g. \"lower the 808 by 6 dB\"", col::dim);
        input.onReturnKey = [this] { run (input.getText()); input.clear(); };
        setHelp (input, "Type a request and press Enter. Try: add reverb to vocals / route clap to insert 10 / set tempo to 150 / make a drill beat");
        say ("Zone Assistant", "I can change your mix and project for you. Try:\n"
             "  - lower the 808 by 6 dB   - turn up vocals 3db   - mute the hats\n"
             "  - add reverb to vocals     - put zonetune on vocals - add a limiter to master\n"
             "  - route clap to insert 10  - send vocals to insert 12 at 40%\n"
             "  - pan the hat left 30%     - set tempo to 150     - set key to B major\n"
             "  - organize my mixer        - make a drill beat    - rename insert 5 to Adlibs\n"
             "  - undo");
    }

    void paint (Graphics& g) override { g.fillAll (Colour (0xff0b0304)); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        input.setBounds (r.removeFromBottom (32));
        r.removeFromBottom (6);
        log.setBounds (r);
    }
    void focusInput() { input.grabKeyboardFocus(); }

    void run (String text)
    {
        text = text.trim();
        if (text.isEmpty()) return;
        say ("You", text);
        const auto reply = handle (text.toLowerCase().replace ("  ", " "));
        say ("Assistant", reply);
    }

private:
    void say (const String& who, const String& what)
    {
        log.moveCaretToEnd();
        log.insertTextAtCaret ((log.isEmpty() ? String() : "\n\n") + who + ":  " + what);
    }

    static float findNumber (const String& t, float def)
    {
        auto tokens = StringArray::fromTokens (t.replace ("db", " db").replace ("%", " %"), " ", "");
        for (auto& tk : tokens) if (tk.containsOnly ("-+.0123456789") && tk.containsAnyOf ("0123456789")) return tk.getFloatValue();
        return def;
    }
    // finds "<name>" in text after a keyword, e.g. "lower the 808 by 6" -> "808"
    String nameBetween (const String& t, const StringArray& starts, const StringArray& ends) const
    {
        String rest = t;
        for (auto& s : starts) if (t.contains (s + " ")) { rest = t.fromFirstOccurrenceOf (s + " ", false, false); break; }
        for (auto& e : ends) if (rest.contains (" " + e + " ") || rest.endsWith (" " + e)) { rest = rest.upToFirstOccurrenceOf (" " + e, false, false); break; }
        rest = rest.replace ("the ", "").replace ("my ", "").replace (" track", "").replace (" channel", "").trim();
        return rest;
    }
    int track (const String& name) const { return st.findMixerTrack (name); }
    String trackLabel (int t) const { return t == 0 ? String ("Master") : "Insert " + String (t) + " (" + st.project.mixer[(size_t) t]->name + ")"; }

    String handle (const String& t)
    {
        // ---- undo / redo
        if (t == "undo" || t.startsWith ("undo ")) { st.undo(); return "Undone."; }
        if (t == "redo") { st.redo(); return "Redone."; }
        // ---- tempo / key
        if (t.contains ("tempo") || t.contains ("bpm"))
        {
            const float b = findNumber (t, -1);
            if (b < 40 || b > 300) return "What tempo? e.g. \"set tempo to 140\".";
            st.edit ([b] (Project& p) { p.bpm = b; });
            return "Tempo set to " + String (b, 0) + " BPM.";
        }
        if (t.contains ("key") && (t.contains ("major") || t.contains ("minor")))
        {
            const auto after = t.fromFirstOccurrenceOf ("key", false, false).replace ("to", "").trim();
            const auto note = after.upToFirstOccurrenceOf (" ", false, false).toUpperCase().replace ("B", "B");
            int k = keyNames().indexOf (note);
            if (k < 0 && note.endsWith ("B") && note.length() == 2) k = (keyNames().indexOf (note.substring (0, 1)) + 11) % 12;   // flats
            if (k < 0) return "Which key? e.g. \"set key to B major\".";
            const int sc = t.contains ("minor") ? 2 : 1;
            st.edit ([k, sc] (Project& p) { p.key = k; p.scale = sc; });
            return "Key set to " + keyNames()[k] + (sc == 1 ? " major." : " minor.");
        }
        // ---- beats
        if (t.contains ("beat") && (t.contains ("make") || t.contains ("create") || t.contains ("give me") || t.contains ("generate")))
        {
            if (rollLoop) rollLoop (t);
            return "Rolling a loop for you - it's playing now. Say \"make another\" or use the Loop Starter to tweak it.";
        }
        if (t.contains ("another")) { if (rollLoop) rollLoop (t); return "Here's another one."; }
        // ---- organize
        if (t.contains ("organi") || t.contains ("clean up") || t.contains ("tidy"))
        {
            if (organizeMixer) organizeMixer();
            return "Mixer organized: every sound has its own named, coloured insert in Channel Rack order.";
        }
        // ---- rename
        if (t.startsWith ("rename"))
        {
            const auto what = t.fromFirstOccurrenceOf ("rename ", false, false).upToLastOccurrenceOf (" to ", false, false);
            const auto to = t.fromLastOccurrenceOf (" to ", false, false).trim();
            const int tr = track (what);
            if (tr < 0 || to.isEmpty()) return "Say it like: rename insert 5 to Adlibs.";
            const auto nice = to.substring (0, 1).toUpperCase() + to.substring (1);
            st.edit ([&] (Project& p) { p.mixer[(size_t) tr]->name = nice; });
            return "Renamed " + String (tr == 0 ? "Master" : "insert " + String (tr)) + " to " + nice + ".";
        }
        // ---- volume
        const bool down = t.contains ("lower") || t.contains ("turn down") || t.contains ("quieter") || t.contains ("reduce") || t.contains ("decrease");
        const bool up = t.contains ("raise") || t.contains ("turn up") || t.contains ("louder") || t.contains ("boost") || t.contains ("increase");
        if (down || up)
        {
            const auto name = nameBetween (t, { "lower", "down", "quieter", "reduce", "decrease", "raise", "up", "louder", "boost", "increase" }, { "by", "a", "to" });
            const int tr = track (name);
            if (tr < 0) return "I couldn't find a track called \"" + name + "\". Check the names in the Mixer.";
            const float dbAmt = std::abs (findNumber (t, 3.0f)) * (down ? -1.0f : 1.0f);
            float newVol = 0;
            st.edit ([&] (Project& p) { auto& mt = *p.mixer[(size_t) tr]; mt.volume = jlimit (0.0f, 1.25f, mt.volume * Decibels::decibelsToGain (dbAmt)); newVol = mt.volume; });
            return String (down ? "Lowered " : "Raised ") + trackLabel (tr) + " by " + String (std::abs (dbAmt), 1) + " dB (now " + String (Decibels::gainToDecibels (newVol), 1) + " dB).";
        }
        // ---- mute / solo
        if (t.startsWith ("mute") || t.startsWith ("unmute") || t.startsWith ("solo") || t.startsWith ("unsolo"))
        {
            const bool solo = t.contains ("solo"), on = ! t.startsWith ("un");
            const auto name = nameBetween (t, { "unmute", "mute", "unsolo", "solo" }, {});
            const int tr = track (name);
            if (tr < 0) return "Which track? I couldn't find \"" + name + "\".";
            st.edit ([&] (Project& p) { if (solo) p.mixer[(size_t) tr]->solo = on; else p.mixer[(size_t) tr]->mute = on; });
            return String (on ? "" : "Un") + (solo ? "soloed " : "muted ") + trackLabel (tr) + ".";
        }
        // ---- pan
        if (t.startsWith ("pan"))
        {
            const auto name = nameBetween (t, { "pan" }, { "left", "right", "center", "centre", "to" });
            const int tr = track (name);
            if (tr < 0) return "Which track should I pan?";
            const float amt = jlimit (0.0f, 100.0f, std::abs (findNumber (t, 50.0f))) / 100.0f;
            const float v = t.contains ("left") ? -amt : (t.contains ("right") ? amt : 0.0f);
            st.edit ([&] (Project& p) { p.mixer[(size_t) tr]->pan = v; });
            return "Panned " + trackLabel (tr) + (v == 0 ? " to the centre." : String (v < 0 ? " left " : " right ") + String ((int) (amt * 100)) + "%.");
        }
        // ---- routing / sends
        if (t.startsWith ("route") || t.startsWith ("send"))
        {
            const bool send = t.startsWith ("send");
            const auto from = nameBetween (t, { "route", "send" }, { "to" });
            const auto toName = t.fromFirstOccurrenceOf (" to ", false, false).upToFirstOccurrenceOf (" at ", false, false).replace ("the ", "").trim();
            const int a = track (from), b = track (toName);
            if (a <= 0 || b < 0 || a == b) return "Say it like: route clap to insert 10  /  send vocals to insert 12 at 40%.";
            if (send)
            {
                const float lvl = t.contains (" at ") ? jlimit (0.0f, 100.0f, findNumber (t.fromFirstOccurrenceOf (" at ", false, false), 50)) / 100.0f : 0.5f;
                bool ok = false;
                st.edit ([&] (Project& p) { for (auto& sd : p.mixer[(size_t) a]->sends) if (sd.level <= 0 || sd.target == b) { sd.target = b; sd.level = lvl; ok = true; break; } });
                return ok ? "Sending " + trackLabel (a) + " to " + trackLabel (b) + " at " + String ((int) (lvl * 100)) + "%." : "That track already uses all 4 sends.";
            }
            st.edit ([&] (Project& p) { p.mixer[(size_t) a]->route = b; });
            return "Routed " + trackLabel (a) + " into " + trackLabel (b) + ".";
        }
        // ---- effects
        if (t.startsWith ("add") || t.startsWith ("put") || t.contains (" on "))
        {
            struct FxWord { const char* word; const char* id; };
            const FxWord words[] = { { "reverb", "verb" }, { "verb", "verb" }, { "delay", "delay" }, { "echo", "delay" }, { "eq", "eq" }, { "equal", "eq" },
                                     { "compressor", "comp" }, { "comp", "comp" }, { "limiter", "limiter" }, { "distortion", "venom" }, { "saturation", "venom" },
                                     { "venom", "venom" }, { "gate", "coiltime" }, { "stutter", "coiltime" }, { "coil", "coiltime" }, { "splitter", "fangsplit" }, { "transient", "fangsplit" },
                                     { "chorus", "chorus" }, { "flanger", "chorus" }, { "phaser", "phaser" }, { "widen", "spreader" }, { "stereo", "spreader" }, { "spreader", "spreader" },
                                     { "multiband", "multicomp" }, { "clipper", "softclip" }, { "clip", "softclip" }, { "filter", "filter" }, { "wobble", "filter" },
                                     { "autopan", "autopan" }, { "auto-pan", "autopan" }, { "tremolo", "autopan" }, { "pitch shift", "pitchshift" }, { "octave", "pitchshift" },
                                     { "convolver", "convolver" }, { "convolution", "convolver" }, { "analyzer", "spectrum" }, { "analyser", "spectrum" }, { "spectrum", "spectrum" }, { "tuner", "tuner" } };
            String fx;
            for (auto& w : words) if (t.contains (w.word)) { fx = w.id; break; }
            const bool zt = t.contains ("zonetune") || t.contains ("autotune") || t.contains ("auto-tune") || t.contains ("tune");
            String target = t.contains (" to ") ? t.fromLastOccurrenceOf (" to ", false, false) : t.fromLastOccurrenceOf (" on ", false, false);
            target = target.replace ("the ", "").replace ("my ", "").replace (" track", "").trim();
            const int tr = track (target);
            if (tr < 0) return "Which track? I couldn't find \"" + target + "\".";
            if (zt) { if (addZoneTune) addZoneTune (tr); return "Adding ZoneTune to " + trackLabel (tr) + ". Set its key to " + keyNames()[st.project.key] + " " + scaleNames()[st.project.scale] + "."; }
            if (fx.isEmpty()) return "Which effect? I know reverb, delay, EQ, compressor, multiband, limiter, soft clipper, distortion, filter, chorus, flanger, phaser, stereo widener, auto-pan, pitch shifter, convolver, gate/stutter, transient splitter, spectrum, tuner and ZoneTune.";
            if (st.firstEmptySlot (tr) < 0) return "All 8 effect slots on that track are full.";
            if (addPlugin) addPlugin (tr, zoneFXDescription (fx));
            return "Added " + zoneFXDescription (fx).name + " to " + trackLabel (tr) + ".";
        }
        return "Sorry, I didn't get that. I understand volume, mute/solo, pan, routing, sends, effects, tempo, key, renaming, organizing and making beats. (English only for now.)";
    }

    AppState& st;
    TextEditor log, input;
};

// ------------------------------------------------------------------------------------------------ Audio Logger
struct AudioLogger
{
    // writes the last 60 s of master output to Recorded/, returns the file (or File() if nothing was playing)
    static File save (AppState& st)
    {
        auto buf = st.engine.grabLogger();
        if (buf.getNumSamples() < 4800 || buf.getMagnitude (0, buf.getNumSamples()) < 1e-4f) return {};
        auto f = AppState::recordedDir().getChildFile ("Audio Logger " + Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".wav");
        Packs::writeWav (f, buf, st.engine.getSampleRate(), st.recordBits);
        return f;
    }
};

} // namespace zs
