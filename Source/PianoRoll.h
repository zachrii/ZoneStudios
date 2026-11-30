// Zone Studios - Piano Roll: notes, chord detection, chord stamps with voice leading, progression + bassline
// generator, note & key labels, velocity lane, slides, quantize
#pragma once
#include "AppState.h"
#include "TypingKeyboard.h"
#include "Art.h"

namespace zs
{

// build chords from the project's key and scale
struct Harmony
{
    // diatonic chord on scale degree (0-based), as pitch classes relative to C, with 3 or 4 notes
    static std::vector<int> degreeChord (int key, int scale, int degree, bool seventh)
    {
        auto iv = scaleIntervals (scale == 0 ? 1 : scale);
        if (iv.size() < 7) iv = scaleIntervals (scale == 4 || scale == 6 ? 2 : 1);   // pentatonic/blues -> use minor/major
        std::vector<int> out;
        for (int k = 0; k < (seventh ? 4 : 3); ++k)
        {
            const int idx = degree + k * 2;
            out.push_back (key + iv[(size_t) (idx % 7)] + 12 * (idx / 7));
        }
        return out;
    }
    struct Prog { const char* name; std::vector<int> degrees; };
    static const std::vector<Prog>& progressions()
    {
        static const std::vector<Prog> p {
            { "Dark: i - VI - III - VII", { 0, 5, 2, 6 } }, { "Sad: i - iv - VI - v", { 0, 3, 5, 4 } }, { "Drill: i - VI - iv - v", { 0, 5, 3, 4 } },
            { "Haunted: i - ii - v - i", { 0, 1, 4, 0 } }, { "Pop: I - V - vi - IV", { 0, 4, 5, 3 } }, { "Emotional: vi - IV - I - V", { 5, 3, 0, 4 } },
            { "R&B: ii - V - I - vi", { 1, 4, 0, 5 } }, { "Anthem: I - IV - vi - V", { 0, 3, 5, 4 } }, { "Two-chord loop: i - VI", { 0, 5, 0, 5 } } };
        return p;
    }
    // move a chord's notes by octaves so it sits close to the previous chord
    static std::vector<int> voiceLead (std::vector<int> chord, const std::vector<int>& prev, bool topDown)
    {
        if (prev.empty() || chord.empty()) return chord;
        std::sort (chord.begin(), chord.end());
        std::vector<int> best = chord; int bestCost = 1 << 30;
        // try every inversion over a few octaves
        for (int inv = 0; inv < (int) chord.size(); ++inv)
            for (int oct = -2; oct <= 2; ++oct)
            {
                std::vector<int> v;
                for (int i = 0; i < (int) chord.size(); ++i) v.push_back (chord[(size_t) i] + (i < inv ? 12 : 0) + oct * 12);
                std::sort (v.begin(), v.end());
                const int anchor = topDown ? std::abs (v.back() - *std::max_element (prev.begin(), prev.end()))
                                           : std::abs (v.front() - *std::min_element (prev.begin(), prev.end()));
                int total = 0; for (int a : v) { int m = 99; for (int b : prev) m = jmin (m, std::abs (a - b)); total += m; }
                const int cost = anchor * 4 + total;
                if (cost < bestCost) { bestCost = cost; best = v; }
            }
        return best;
    }
};

class PianoRollView : public Component, private ChangeListener, private Timer, private ScrollBar::Listener
{
public:
    explicit PianoRollView (AppState& s) : st (s)
    {
        addAndMakeVisible (hbar); addAndMakeVisible (vbar);
        hbar.addListener (this); vbar.addListener (this);
        hbar.setAutoHide (false); vbar.setAutoHide (false);
        setHelp (hbar, "Scroll through the pattern (or Shift + mouse wheel, or drag with the middle mouse button)");
        setHelp (vbar, "Scroll up and down the keyboard (mouse wheel)");
        for (auto* b : { &drawB, &selB, &slideB }) addAndMakeVisible (b);
        drawB.onClick = [this] { tool = 0; updateTools(); }; selB.onClick = [this] { tool = 1; updateTools(); };
        slideB.setClickingTogglesState (true);
        addAndMakeVisible (chanBox); chanBox.setComponentID ("prChannel");
        setHelp (chanBox, "Which sound you're writing notes for");
        chanBox.onChange = [this] { if (chanBox.getSelectedId() > 0) st.selectChannel (chanBox.getSelectedId() - 1); scrollToNotes(); };
        addAndMakeVisible (keyBox); keyBox.setComponentID ("prKey");
        keyBox.addItemList (keyNames(), 1);
        keyBox.onChange = [this] { st.edit ([this] (Project& p) { p.key = keyBox.getSelectedId() - 1; }); };
        setHelp (keyBox, "Your song's key - notes in the key light up");
        addAndMakeVisible (scaleBox); scaleBox.setComponentID ("prScale");
        scaleBox.addItemList (scaleNames(), 1);
        scaleBox.onChange = [this] { st.edit ([this] (Project& p) { p.scale = scaleBox.getSelectedId() - 1; }); };
        setHelp (scaleBox, "Scale (Major = happy/bright, Minor = dark/sad)");
        addAndMakeVisible (snapKey); snapKey.setButtonText ("SNAP TO KEY"); snapKey.setToggleState (true, dontSendNotification);
        setHelp (snapKey, "When on, every note you draw lands in your key");
        addAndMakeVisible (snapBox);
        snapBox.addItemList ({ "1/16 (step)", "1/8", "1/4 (beat)", "1/32", "None" }, 1); snapBox.setSelectedId (1, dontSendNotification);
        setHelp (snapBox, "Note grid size");
        addAndMakeVisible (chordBox);
        chordBox.addItem ("Chord: off", 1);
        for (int i = 0; i < (int) chordTypes().size(); ++i) chordBox.addItem (chordTypes()[(size_t) i].name, i + 2);
        chordBox.addItem ("In-key triad (auto)", 100); chordBox.addItem ("In-key 7th (auto)", 101);
        chordBox.setSelectedId (1, dontSendNotification);
        setHelp (chordBox, "Chord stamp: each click places a whole chord");
        addAndMakeVisible (voiceBox);
        voiceBox.addItemList ({ "Root position", "Voice lead: top-down", "Voice lead: bottom-up" }, 1); voiceBox.setSelectedId (1, dontSendNotification);
        setHelp (voiceBox, "Voice leading moves each stamped chord to sit close to the one before it so chords flow smoothly");
        addAndMakeVisible (progB); progB.setButtonText ("PROGRESSION...");
        setHelp (progB, "Write a whole chord progression in your key - with an optional bassline");
        progB.onClick = [this] { showProgressionTool(); };
        addAndMakeVisible (toolsB); toolsB.setButtonText ("TOOLS");
        setHelp (toolsB, "Note tools: arpeggiate, strum, flam, chop, flip, humanize, legato, randomize, riff generator, MIDI import/export...");
        toolsB.onClick = [this] { toolsMenu(); };
        addAndMakeVisible (quantB); quantB.setButtonText ("QUANTIZE");
        setHelp (quantB, "Snap selected notes (or all) to the grid (Cmd+Q)");
        quantB.onClick = [this] { quantize(); };
        addAndMakeVisible (laneBox);
        laneBox.onChange = [this] { laneMode = jmax (0, laneBox.getSelectedId() - 1); laneHover = -1; repaint(); };
        setHelp (laneBox, "What the bottom lane edits: a value per note (velocity, pan, fine pitch...) or a controller you draw over time (mod wheel, pitch bend, expression, plugin knobs). Lanes marked * have drawing in them.");
        addAndMakeVisible (laneClearB); laneClearB.setButtonText ("CLEAR");
        setHelp (laneClearB, "Reset this lane: per-note values go back to default, a drawn controller is removed");
        laneClearB.onClick = [this]
        {
            st.checkpoint();
            const int ch = st.selectedChannel;
            st.edit ([&] (Project&)
            {
                if (laneIsCC()) { auto& ls = st.currentPattern().lanes; ls.erase (std::remove_if (ls.begin(), ls.end(), [&] (const CCLane& l) { return l.same (ch, laneKind(), laneParam()); }), ls.end()); }
                else for (auto& n : notes()) setNoteLaneValue (n, laneMode, 0, true);
            });
            rebuildLaneBox(); repaint();
        };
        updateTools();
        setWantsKeyboardFocus (true);
        st.addChangeListener (this);
        changeListenerCallback (nullptr);
        startTimerHz (30);
    }
    ~PianoRollView() override { st.removeChangeListener (this); }

    void scrollToNotes()
    {
        int lo = 127, hi = 0;
        if (auto* v = st.currentPattern().channelNotes (st.selectedChannel)) for (auto& n : *v) { lo = jmin (lo, n.pitch); hi = jmax (hi, n.pitch); }
        if (hi < lo) { lo = st.project.channels.empty() ? 60 : st.project.channels[(size_t) jlimit (0, (int) st.project.channels.size() - 1, st.selectedChannel)].rootNote; hi = lo + 12; }
        topPitch = jlimit (24, 108, (lo + hi) / 2 + visibleRows() / 2);
        repaint();
    }

    // ------------------------------------------------------------ painting
    void paint (Graphics& g) override
    {
        g.fillAll (tok::surface0);
        auto tb = getLocalBounds().removeFromTop (toolH * 2);
        ColourGradient tg (tok::surface3, 0, 0, tok::surface1, 0, (float) toolH * 2, false);
        g.setGradientFill (tg); g.fillRect (tb);
        // detected chord readout
        g.setColour (col::dim); g.setFont (zfont (10.5f, true));
        g.drawText ("CHORD", getWidth() - 160, toolH + 4, 60, toolH - 8, Justification::centredRight);
        g.setColour (col::accent); g.setFont (zfont (18.0f, true));
        g.drawText (currentChord.isEmpty() ? "-" : currentChord, getWidth() - 96, toolH, 92, toolH, Justification::centredLeft);

        const auto grid = gridArea();
        const int mask = scaleMask (st.project.key, st.project.scale);
        // ruler + chord strip
        g.setColour (tok::surface1); g.fillRect (grid.getX(), toolH * 2, grid.getWidth(), rulerH + chordH);
        const auto& pat = st.currentPattern();
        for (int s = 0; s <= pat.lengthSteps; s += 4)
        {
            const float x = stepToX (s);
            g.setColour (s % 16 == 0 ? col::dim : col::line);
            g.setFont (zfont (10.5f, s % 16 == 0));
            if (s < pat.lengthSteps) g.drawText (s % 16 == 0 ? String (s / 16 + 1) : String (s / 16 + 1) + "." + String ((s % 16) / 4 + 1), (int) x + 3, toolH * 2, 40, rulerH, Justification::centredLeft);
        }
        for (auto& seg : chordSegments)
        {
            const float x0 = stepToX (seg.start), x1 = stepToX (seg.end);
            auto r = Rectangle<float> (x0 + 1, (float) (toolH * 2 + rulerH + 2), x1 - x0 - 2, (float) chordH - 4);
            g.setColour (col::accent.withAlpha (0.18f)); g.fillRoundedRectangle (r, 3);
            g.setColour (col::bone); g.setFont (zfont (11.5f, true)); g.drawText (seg.name, r.reduced (4, 0).toNearestInt(), Justification::centredLeft, true);
        }

        // rows
        g.saveState(); g.reduceClipRegion (grid);
        for (int row = 0; row <= visibleRows(); ++row)
        {
            const int pitch = topPitch - row;
            const float y = pitchToY (pitch);
            const bool black = MidiMessage::isMidiNoteBlack (pitch);
            Colour c = black ? tok::surface1 : tok::surface2;
            if (st.project.scale != 0 && ! inScale (pitch, mask)) c = c.darker (0.25f);                         // out of key: recessed
            if (((pitch % 12) + 12) % 12 == st.project.key && st.project.scale != 0) c = c.interpolatedWith (col::accent, 0.08f);   // the key's root
            g.setColour (c); g.fillRect ((float) grid.getX(), y, (float) grid.getWidth(), (float) rowH);
            g.setColour (tok::gridLine); g.drawHorizontalLine ((int) (y + rowH) - 1, (float) grid.getX(), (float) grid.getRight());
        }
        const double q = jmax (0.25, gridStep());
        for (double s = 0; s <= pat.lengthSteps; s += q)
        {
            const float x = stepToX (s);
            if (x < grid.getX() || x > grid.getRight()) continue;
            g.setColour (std::fmod (s, 16.0) == 0 ? tok::borderStrong : (std::fmod (s, 4.0) == 0 ? tok::surface4 : tok::surface2));
            g.drawVerticalLine ((int) x, (float) grid.getY(), (float) grid.getBottom());
        }
        // pattern end
        g.setColour (Colours::black.withAlpha (0.5f)); g.fillRect (stepToX (pat.lengthSteps), (float) grid.getY(), (float) getWidth(), (float) grid.getHeight());
        // ghost notes of other channels
        for (int c = 0; c < (int) pat.notes.size(); ++c)
        {
            if (c == st.selectedChannel) continue;
            for (auto& n : pat.notes[(size_t) c])
            {
                g.setColour (Colours::white.withAlpha (0.06f));
                g.fillRect (noteRect (n));
            }
        }
        // notes
        const Colour chanCol = st.project.channels.empty() ? col::accent : st.project.channels[(size_t) jlimit (0, (int) st.project.channels.size() - 1, st.selectedChannel)].colour;
        if (auto* v = pat.channelNotes (st.selectedChannel))
            for (int i = 0; i < (int) v->size(); ++i)
            {
                const auto& n = (*v)[(size_t) i];
                auto r = noteRect (n);
                const bool sel = selected.count (i) > 0;
                const Colour base = chanCol.interpolatedWith (Colours::black, 0.45f * (1.0f - n.velocity));
                ColourGradient ng (base.brighter (0.3f), r.getX(), r.getY(), base.darker (0.3f), r.getX(), r.getBottom(), false);
                g.setGradientFill (ng);
                if (tok::coil)
                {
                    // a little snake: a rounded head with an eye where the note starts, a tail that tapers at its end
                    const float rad = r.getHeight() * 0.5f, tail = jmin (rad * 1.6f, r.getWidth() * 0.35f); Path b; b.startNewSubPath (r.getX() + rad, r.getY()); b.lineTo (r.getRight() - tail, r.getY()); b.quadraticTo (r.getRight() - tail * 0.3f, r.getY() + 1, r.getRight(), r.getCentreY()); b.quadraticTo (r.getRight() - tail * 0.3f, r.getBottom() - 1, r.getRight() - tail, r.getBottom()); b.lineTo (r.getX() + rad, r.getBottom()); b.addArc (r.getX(), r.getY(), rad * 2, rad * 2, MathConstants<float>::pi, MathConstants<float>::twoPi); b.closeSubPath();
                    g.fillPath (b); g.setColour (sel ? Colours::white : tok::surface0.withAlpha (0.85f)); g.strokePath (b, PathStrokeType (sel ? 1.8f : 1.0f));
                    if (rad > 3.5f) { g.setColour (tok::surface0); g.fillEllipse (r.getX() + rad * 0.62f, r.getY() + rad * 0.5f, rad * 0.5f, rad * 0.5f); }
                }
                else { g.fillRoundedRectangle (r, 2.5f); g.setColour (sel ? Colours::white : Colours::black.withAlpha (0.8f)); g.drawRoundedRectangle (r, 2.5f, sel ? 1.6f : 1.0f); }
                if (n.slide) { Path t; t.addTriangle (r.getX() + 2, r.getBottom() - 2, r.getX() + 2, r.getY() + 2, r.getX() + jmin (12.0f, r.getWidth() * 0.5f), r.getCentreY()); g.setColour (Colours::white.withAlpha (0.8f)); g.fillPath (t); }
                if (r.getWidth() > 24 && rowH >= 10)
                {
                    g.setColour (Colours::white.withAlpha (0.85f)); g.setFont (zfont (jmin (11.0f, rowH - 2.0f), true));
                    g.drawText (n.label.isNotEmpty() ? n.label : noteName (n.pitch), r.reduced (n.slide ? 13.0f : 3.0f, 0).withTrimmedLeft (tok::coil ? r.getHeight() * 0.7f : 0.0f).toNearestInt(), Justification::centredLeft, true);
                }
            }
        // box selection
        if (! boxSel.isEmpty()) { g.setColour (col::accent.withAlpha (0.15f)); g.fillRect (boxSel); g.setColour (col::accent); g.drawRect (boxSel, 1); }
        // playhead
        if (st.engine.playing && ! st.engine.songMode)
        {
            const float x = stepToX (st.engine.position.load());
            g.setColour (col::accent); g.drawLine (x, (float) grid.getY(), x, (float) grid.getBottom(), 2.0f);
        }
        g.restoreState();

        paintKeys (g);
        paintVelocity (g);
    }

    void paintKeys (Graphics& g)
    {
        const auto grid = gridArea();
        g.saveState(); g.reduceClipRegion (0, grid.getY(), keysW, grid.getHeight());
        for (int row = 0; row <= visibleRows(); ++row)
        {
            const int pitch = topPitch - row;
            const float y = pitchToY (pitch);
            const bool black = MidiMessage::isMidiNoteBlack (pitch);
            const bool down = pitch == heldKey;
            auto r = Rectangle<float> (0, y, (float) keysW - 1, (float) rowH);
            const Colour ivory = tok::coil ? tok::bone : Colour (0xffd9dde2);
            g.setColour (down ? col::accent : (black ? tok::surface1 : ivory));
            g.fillRect (black ? r.withWidth (keysW * 0.62f) : r);
            if (black) { g.setColour (ivory); g.fillRect (r.withTrimmedLeft (keysW * 0.62f)); }
            g.setColour (Colours::black.withAlpha (0.5f)); g.drawHorizontalLine ((int) (y + rowH) - 1, 0, (float) keysW);
            auto it = st.project.keyLabels.find (pitch);
            const bool isC = pitch % 12 == 0;
            if (it != st.project.keyLabels.end() || isC || rowH >= 14)
            {
                g.setColour (it != st.project.keyLabels.end() ? col::accent : tok::border); g.setFont (zfont (jmin (11.0f, rowH - 1.0f), it != st.project.keyLabels.end() || isC));
                g.drawText (it != st.project.keyLabels.end() ? it->second : noteName (pitch), r.reduced (3, 0).toNearestInt(), Justification::centredRight, true);
            }
        }
        g.restoreState();
    }

    // ------------------------------------------------------------ event lane (velocity, pan, fine pitch... and controller lanes)
    // laneMode < 100: a value per note.  100 mod wheel, 101 pitch bend, 102 expression, 200+i plugin parameter i (drawn over time)
    bool laneIsCC() const { return laneMode >= 100; }
    int laneKind() const { return laneMode >= 200 ? (int) CCLane::PluginParam : laneMode - 100; }
    int laneParam() const { return laneMode >= 200 ? laneMode - 200 : 0; }
    static float noteLaneValue (const Note& n, int mode)
    {
        switch (mode)
        {
            case 1: return (n.pan + 1) * 0.5f;
            case 2: return jlimit (0.0f, 1.0f, (n.fine + 100.0f) / 200.0f);
            case 3: return n.modX;
            case 4: return n.modY;
            case 5: return n.probability;
            default: return n.velocity;
        }
    }
    static void setNoteLaneValue (Note& n, int mode, float v, bool reset)
    {
        switch (mode)
        {
            case 1: n.pan = reset ? 0.0f : v * 2 - 1; break;
            case 2: n.fine = reset ? 0.0f : std::round (v * 200.0f - 100.0f); break;
            case 3: n.modX = reset ? 0.5f : v; break;
            case 4: n.modY = reset ? 0.0f : v; break;
            case 5: n.probability = reset ? 1.0f : jmax (0.05f, std::round (v * 20) / 20.0f); break;
            default: n.velocity = reset ? 0.8f : jmax (0.05f, v); break;
        }
    }
    String laneValueText (float v) const
    {
        switch (laneMode)
        {
            case 1: return std::abs (v - 0.5f) < 0.01f ? String ("C") : (v < 0.5f ? String (roundToInt ((0.5f - v) * 200)) + "% L" : String (roundToInt ((v - 0.5f) * 200)) + "% R");
            case 2: return String (roundToInt (v * 200 - 100)) + " ct";
            case 101: return String ((v - 0.5f) * 4.0f, 2) + " st";
            default: return String (roundToInt (v * 100)) + "%";
        }
    }
    void rebuildLaneBox()
    {
        const int keep = laneMode;
        laneBox.clear (dontSendNotification);
        laneBox.addSectionHeading ("Per note");
        laneBox.addItem ("Velocity", 1); laneBox.addItem ("Pan", 2); laneBox.addItem ("Fine pitch", 3);
        const bool smp = isPositiveAndBelow (st.selectedChannel, (int) st.project.channels.size()) && st.project.channels[(size_t) st.selectedChannel].type != InstType::Plugin;
        if (smp) { laneBox.addItem ("Mod X (cutoff)", 4); laneBox.addItem ("Mod Y (resonance)", 5); }
        laneBox.addItem ("Probability", 6);
        laneBox.addSectionHeading ("Controllers (draw over time)");
        const auto type = isPositiveAndBelow (st.selectedChannel, (int) st.project.channels.size()) ? st.project.channels[(size_t) st.selectedChannel].type : InstType::Drum;
        if (type != InstType::Drum) { laneBox.addItem ("Mod wheel", 101); laneBox.addItem ("Pitch bend", 102); }
        laneBox.addItem ("Expression (volume)", 103);
        if (type == InstType::Plugin)
            if (auto* pl = st.project.channels[(size_t) st.selectedChannel].plugin.get())
            {
                auto params = pl->getParameters();
                for (int i = 0; i < jmin (400, params.size()); ++i) laneBox.addItem ("Plugin: " + params[i]->getName (40), 201 + i);
            }
        // lanes that already have points get a marker
        for (auto& l : st.currentPattern().lanes)
            if (l.channel == st.selectedChannel && ! l.points.empty())
            {
                const int id = l.kind == CCLane::PluginParam ? 201 + l.param : 101 + l.kind;
                for (int i = 0; i < laneBox.getNumItems(); ++i) if (laneBox.getItemId (i) == id) laneBox.changeItemText (id, laneBox.getItemText (i) + "  *");
            }
        const int want = keep >= 100 ? keep + 1 : keep + 1;
        bool found = false; for (int i = 0; i < laneBox.getNumItems(); ++i) if (laneBox.getItemId (i) == want) found = true;
        laneMode = found ? keep : 0;
        laneBox.setSelectedId (laneMode + 1, dontSendNotification);
    }

    void paintVelocity (Graphics& g)
    {
        auto vr = velArea();
        g.setColour (tok::surface0); g.fillRect (vr);
        g.setColour (col::line); g.drawHorizontalLine (vr.getY(), 0, (float) getWidth());
        const auto plot = lanePlot();
        const bool bip = laneMode == 1 || laneMode == 2 || laneMode == 3 || laneMode == 101;
        if (bip) { g.setColour (col::line); g.drawHorizontalLine ((int) plot.getCentreY(), (float) keysW, (float) getWidth()); }
        g.saveState(); g.reduceClipRegion (keysW, vr.getY() + 1, getWidth() - keysW, vr.getHeight() - 1);
        if (! laneIsCC())
        {
            if (auto* v = st.currentPattern().channelNotes (st.selectedChannel))
                for (int i = 0; i < (int) v->size(); ++i)
                {
                    const auto& n = (*v)[(size_t) i];
                    const float x = stepToX (n.start);
                    const float y = plot.getBottom() - noteLaneValue (n, laneMode) * plot.getHeight();
                    const float base = bip ? plot.getCentreY() : plot.getBottom();
                    g.setColour (selected.count (i) ? col::bone : col::accent);
                    g.drawLine (x + 1, base, x + 1, y, 2.0f);
                    g.fillEllipse (x - 2, y - 3, 6, 6);
                }
        }
        else
        {
            const auto& pat = st.currentPattern();
            const CCLane* lane = nullptr;
            for (auto& l : pat.lanes) if (l.same (st.selectedChannel, laneKind(), laneParam())) lane = &l;
            if (lane == nullptr || lane->points.empty())
            {
                CCLane tmp; tmp.kind = laneKind();
                const float y = plot.getBottom() - tmp.neutral() * plot.getHeight();
                g.setColour (col::dim.withAlpha (0.6f));
                const float dashes[] = { 4, 4 };
                g.drawDashedLine (Line<float> ((float) keysW, y, (float) getWidth(), y), dashes, 2);
                g.setFont (zfont (11)); g.drawText ("Drag here to draw " + laneBox.getText().upToFirstOccurrenceOf ("  *", false, false).toLowerCase() + ". Right-drag erases.", keysW + 8, (int) plot.getY(), 400, 16, Justification::centredLeft);
            }
            else
            {
                Path p, fill;
                const float x0 = stepToX (0), xEnd = stepToX (pat.lengthSteps);
                p.startNewSubPath (x0, plot.getBottom() - lane->points.front().second * plot.getHeight());
                for (auto& pt : lane->points) p.lineTo (stepToX (pt.first), plot.getBottom() - pt.second * plot.getHeight());
                p.lineTo (xEnd, plot.getBottom() - lane->points.back().second * plot.getHeight());
                fill = p; fill.lineTo (xEnd, plot.getBottom()); fill.lineTo (x0, plot.getBottom()); fill.closeSubPath();
                g.setColour (col::accent.withAlpha (0.18f)); g.fillPath (fill);
                g.setColour (col::accent); g.strokePath (p, PathStrokeType (1.8f));
                if (lane->points.size() < 400)
                    for (auto& pt : lane->points) { g.setColour (col::bone); g.fillEllipse (stepToX (pt.first) - 2, plot.getBottom() - pt.second * plot.getHeight() - 2, 4, 4); }
            }
        }
        g.restoreState();
        if (laneHover >= 0.0f) { g.setColour (col::text); g.setFont (zfont (10.5f, true)); g.drawText (laneValueText (laneHover), getWidth() - 90, vr.getY() + 4, 84, 14, Justification::centredRight); }
    }
    Rectangle<float> lanePlot() const { auto vr = velArea().toFloat(); return { (float) keysW, vr.getY() + 26, vr.getWidth() - keysW, vr.getHeight() - 30 }; }

    void resized() override
    {
        { const auto ga = gridArea(); hbar.setBounds (ga.getX(), ga.getBottom(), ga.getWidth(), sbW); vbar.setBounds (ga.getRight(), ga.getY(), sbW, ga.getHeight()); updateScrollbars(); }
        auto r1 = getLocalBounds().removeFromTop (toolH).reduced (4, 3);
        for (auto* b : { &drawB, &selB, &slideB }) { b->setBounds (r1.removeFromLeft (toolH - 2)); r1.removeFromLeft (2); }
        r1.removeFromLeft (8);
        chanBox.setBounds (r1.removeFromLeft (170)); r1.removeFromLeft (8);
        keyBox.setBounds (r1.removeFromLeft (60)); r1.removeFromLeft (4);
        scaleBox.setBounds (r1.removeFromLeft (140)); r1.removeFromLeft (8);
        snapKey.setBounds (r1.removeFromLeft (120)); r1.removeFromLeft (8);
        snapBox.setBounds (r1.removeFromLeft (100));
        auto r2 = getLocalBounds().withTrimmedTop (toolH).removeFromTop (toolH).reduced (4, 3);
        r2.removeFromLeft (keysW - 4);
        chordBox.setBounds (r2.removeFromLeft (160)); r2.removeFromLeft (4);
        voiceBox.setBounds (r2.removeFromLeft (170)); r2.removeFromLeft (8);
        progB.setBounds (r2.removeFromLeft (120)); r2.removeFromLeft (6);
        quantB.setBounds (r2.removeFromLeft (90)); r2.removeFromLeft (6);
        toolsB.setBounds (r2.removeFromLeft (80));
        laneBox.setBounds (4, velArea().getY() + 3, 210, 20);
        laneClearB.setBounds (220, velArea().getY() + 3, 70, 20);
    }

    // ------------------------------------------------------------ mouse
    void mouseDown (const MouseEvent& e) override
    {
        grabKeyboardFocus();
        // middle button drags the view around
        if (e.mods.isMiddleButtonDown())
        { panning = true; panFrom = e.position; panScrollX = scrollX; panTop = topPitch; setMouseCursor (MouseCursor::DraggingHandCursor); return; }
        const auto grid = gridArea();
        if (velArea().contains (e.getPosition()) && e.y > velArea().getY() + 24) { st.checkpoint(); lastLaneX = -1; lastLaneV = -1; velDrag (e); return; }
        if (e.x < keysW && e.y > grid.getY())
        {
            const int pitch = yToPitch (e.y);
            if (e.mods.isPopupMenu()) { keyMenu (pitch); return; }
            heldKey = pitch; st.engine.previewNote (st.selectedChannel, pitch, 0.8f, 0.4); repaint(); return;
        }
        if (! grid.contains (e.getPosition()) || st.project.channels.empty()) return;
        const int ni = noteAt (e.position);
        const double s = xToStep (e.position.x);
        const int pitch = yToPitch (e.y);
        drag = {};
        if (e.mods.isPopupMenu()) { if (ni >= 0) deleteNotes ({ ni }); else erasing = true; return; }
        if (e.mods.isAltDown() && ni >= 0) { st.edit ([&] (Project&) { auto& n = notes()[(size_t) ni]; n.slide = ! n.slide; }); return; }
        if (tool == 1 || e.mods.isCommandDown() || e.mods.isCtrlDown())
        {
            if (ni >= 0) { if (! selected.count (ni)) { if (! e.mods.isShiftDown()) selected.clear(); selected.insert (ni); } beginMove (ni, e); }
            else { if (! e.mods.isShiftDown()) selected.clear(); boxStart = e.position; }
            repaint(); return;
        }
        if (ni >= 0)
        {
            const auto r = noteRect (notes()[(size_t) ni]);
            if (e.mods.isShiftDown()) { if (selected.count (ni)) selected.erase (ni); else selected.insert (ni); repaint(); return; }
            if (! selected.count (ni)) selected.clear();
            lastLength = notes()[(size_t) ni].length;
            st.engine.previewNote (st.selectedChannel, notes()[(size_t) ni].pitch);
            if (e.position.x > r.getRight() - 6) { st.checkpoint(); drag.mode = 2; drag.note = ni; drag.origLen = notes()[(size_t) ni].length; return; }
            beginMove (ni, e);
            return;
        }
        // place a note or a chord
        const double start = snapDown (s);
        std::vector<int> pitches = chordPitches (pitch, start);
        st.checkpoint();
        st.edit ([&] (Project&)
        {
            auto& v = notes();
            for (int p : pitches) { Note n; n.pitch = jlimit (0, 127, p); n.start = start; n.length = lastLength; n.velocity = 0.8f; n.slide = slideB.getToggleState() && pitches.size() == 1; v.push_back (n); }
        });
        for (int p : pitches) st.engine.previewNote (st.selectedChannel, p);
        selected.clear();
        if (pitches.size() == 1) beginMove ((int) notes().size() - 1, e);
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (panning)
        {
            scrollX = jmax (0.0, panScrollX - (e.position.x - panFrom.x) / pxPerStep); xGlide.jump (scrollX);
            topPitch = jlimit (visibleRows(), 127, panTop + (int) std::round ((e.position.y - panFrom.y) / rowH));
            updateScrollbars(); repaint(); return;
        }
        if (velArea().contains (e.getMouseDownPosition()) && e.getMouseDownY() > velArea().getY() + 24) { velDrag (e); return; }
        if (erasing) { const int ni = noteAt (e.position); if (ni >= 0) deleteNotes ({ ni }); return; }
        if (boxStart.x > 0)
        {
            boxSel = Rectangle<float> (boxStart, e.position).toNearestInt();
            selected.clear();
            for (int i = 0; i < (int) notes().size(); ++i) if (noteRect (notes()[(size_t) i]).intersects (boxSel.toFloat())) selected.insert (i);
            repaint(); return;
        }
        if (drag.mode == 2)
        {
            const double end = jmax (drag.origLen > 0 ? 0.25 : 0.25, snapUp (xToStep (e.position.x)) - notes()[(size_t) drag.note].start);
            st.edit ([&] (Project&)
            {
                auto& v = notes();
                const double delta = end - drag.origLen;
                if (selected.count (drag.note)) for (int i : selected) v[(size_t) i].length = jmax (0.25, drag.origLens[(size_t) i] + delta);
                else v[(size_t) drag.note].length = end;
                lastLength = v[(size_t) drag.note].length;
            });
            return;
        }
        if (drag.mode == 1)
        {
            const double ds = snapRound (drag.anchorStart + (e.position.x - e.mouseDownPosition.x) / pxPerStep) - drag.anchorStart;
            int dp = yToPitch (e.y) - yToPitch (e.getMouseDownY());
            st.edit ([&] (Project&)
            {
                auto& v = notes();
                for (auto& [i, orig] : drag.moving)
                {
                    if (! isPositiveAndBelow (i, (int) v.size())) continue;
                    v[(size_t) i].start = jmax (0.0, orig.start + ds);
                    int np = jlimit (0, 127, orig.pitch + dp);
                    if (snapKey.getToggleState() && st.project.scale != 0 && drag.moving.size() == 1) np = snapToScale (np, scaleMask (st.project.key, st.project.scale));
                    v[(size_t) i].pitch = np;
                }
            });
            const int newTop = notes()[(size_t) drag.note].pitch;
            if (newTop != drag.lastPitch) { drag.lastPitch = newTop; st.engine.previewNote (st.selectedChannel, newTop, 0.7f, 0.15); }
        }
    }
    void mouseUp (const MouseEvent&) override { if (panning) { panning = false; setMouseCursor (MouseCursor::NormalCursor); } drag = {}; erasing = false; boxStart = {}; boxSel = {}; heldKey = -1; repaint(); }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        const int ni = noteAt (e.position);
        if (ni < 0) return;
        auto* aw = new AlertWindow ("Label this note", "Give the note a name (shown inside it). Leave empty to show the note name.", MessageBoxIconType::NoIcon);
        aw->addTextEditor ("n", notes()[(size_t) ni].label);
        aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
        aw->enterModalState (true, ModalCallbackFunction::create ([this, ni, aw] (int r)
        {
            if (r == 1 && isPositiveAndBelow (ni, (int) notes().size()))
            {
                const auto t = aw->getTextEditorContents ("n").trim();
                st.edit ([&] (Project&) { if (selected.count (ni)) for (int i : selected) notes()[(size_t) i].label = t; else notes()[(size_t) ni].label = t; });
            }
        }), true);
    }

    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        {
            // zoom towards the mouse, animated
            zoomAnchorX = jmax ((float) keysW, e.position.x); zoomAnchorStep = xToStep (zoomAnchorX);
            if (! zoomGlide.active) zoomGlide.jump (pxPerStep);
            zoomGlide.to (jlimit (6.0, 90.0, zoomGlide.target * (w.deltaY > 0 ? 1.2 : 1 / 1.2)));
            if (! zoomGlide.active) applyZoom();
            startTimerHz (60); return;
        }
        if (e.mods.isAltDown()) { rowH = jlimit (5, 28, rowH + (w.deltaY > 0 ? 1 : -1)); repaint(); return; }
        if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
        {
            if (! xGlide.active) xGlide.jump (scrollX);
            xGlide.to (jmax (0.0, xGlide.target - (w.deltaX != 0 ? w.deltaX : w.deltaY) * 160 / pxPerStep));
            if (! xGlide.active) { scrollX = xGlide.value; repaint(); }
            startTimerHz (60); return;
        }
        topPitch = jlimit (visibleRows(), 127, topPitch + (w.deltaY > 0 ? 2 : -2));
        repaint();
    }

    bool keyPressed (const KeyPress& k) override
    {
        if (TypingKeyboard::owns (st, k)) return false;      // typing keyboard is on: these keys play notes
        const bool cmd = k.getModifiers().isCommandDown();
        if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { deleteNotes (std::vector<int> (selected.begin(), selected.end())); return true; }
        if (cmd && k.getKeyCode() == 'A') { selected.clear(); for (int i = 0; i < (int) notes().size(); ++i) selected.insert (i); repaint(); return true; }
        if (cmd && k.getKeyCode() == 'C') { clip.clear(); for (int i : selected) clip.push_back (notes()[(size_t) i]); return true; }
        if (cmd && k.getKeyCode() == 'V') { pasteNotes(); return true; }
        if (cmd && k.getKeyCode() == 'D') { duplicateNotes(); return true; }
        if (cmd && k.getKeyCode() == 'Q') { quantize(); return true; }
        if (k.getKeyCode() == KeyPress::upKey || k.getKeyCode() == KeyPress::downKey)
        {
            const int d = (k.getKeyCode() == KeyPress::upKey ? 1 : -1) * (k.getModifiers().isShiftDown() ? 12 : 1);
            st.checkpoint();
            st.edit ([&] (Project&) { auto& v = notes(); if (selected.empty()) for (auto& n : v) n.pitch = jlimit (0, 127, n.pitch + d); else for (int i : selected) v[(size_t) i].pitch = jlimit (0, 127, v[(size_t) i].pitch + d); });
            return true;
        }
        if (! cmd && k.getKeyCode() == 'P') { tool = 0; updateTools(); return true; }
        if (! cmd && k.getKeyCode() == 'E') { tool = 1; updateTools(); return true; }
        return false;
    }

private:
    // ------------------------------------------------------------ geometry
    static constexpr int toolH = 32, rulerH = 18, chordH = 20, keysW = 70, velH = 104, sbW = 12;
    Rectangle<int> gridArea() const { return { keysW, toolH * 2 + rulerH + chordH, getWidth() - keysW - sbW, getHeight() - toolH * 2 - rulerH - chordH - velH - sbW }; }
public:
    // ------------------------------------------------------------ navigation (scrollbars, follow, fit)
    // how far right there is something to scroll to: the pattern, every note, and a bit of room after
    double contentSteps()
    {
        double end = (double) st.currentPattern().lengthSteps;
        if (isPositiveAndBelow (st.selectedChannel, (int) st.project.channels.size()))
            for (auto& n : notes()) end = jmax (end, n.start + n.length);
        return jmax (end + 16.0, (double) gridArea().getWidth() / pxPerStep + scrollX);
    }
    void updateScrollbars()
    {
        const auto ga = gridArea();
        hbar.setRangeLimits (0, contentSteps(), dontSendNotification);
        hbar.setCurrentRange (scrollX, ga.getWidth() / pxPerStep, dontSendNotification);
        vbar.setRangeLimits (0, 128, dontSendNotification);
        vbar.setCurrentRange (127 - topPitch, ga.getHeight() / (double) rowH, dontSendNotification);
    }
    void scrollBarMoved (ScrollBar* b, double v) override
    {
        if (b == &hbar) { scrollX = jmax (0.0, v); xGlide.jump (scrollX); }
        else topPitch = jlimit (visibleRows(), 127, 127 - (int) std::round (v));
        repaint();
    }
    // zoom so every note of this channel (or the whole pattern) is in view
    void fitNotes()
    {
        const auto ga = gridArea();
        double s0 = 0, s1 = jmax (16, st.currentPattern().lengthSteps); int lo = 127, hi = 0;
        if (isPositiveAndBelow (st.selectedChannel, (int) st.project.channels.size()))
            for (auto& n : notes()) { s1 = jmax (s1, n.start + n.length); lo = jmin (lo, n.pitch); hi = jmax (hi, n.pitch); }
        pxPerStep = (float) jlimit (6.0, 90.0, ga.getWidth() / jmax (1.0, s1 - s0));
        zoomGlide.jump (pxPerStep);
        scrollX = 0; xGlide.jump (0);
        if (hi >= lo)
        {
            rowH = jlimit (5, 28, (ga.getHeight() - 4) / jmax (1, hi - lo + 3));       // shrink the rows if the range is tall
            topPitch = jlimit (visibleRows(), 127, hi + 1 + jmax (0, (visibleRows() - (hi - lo + 3)) / 2));
        }
        updateScrollbars(); repaint();
    }
    void scrollToPlayhead()
    {
        const double pos = std::fmod (st.engine.position.load(), (double) jmax (1, st.currentPattern().lengthSteps));
        const double visible = gridArea().getWidth() / pxPerStep;
        if (pos < scrollX || pos > scrollX + visible * 0.92) { scrollX = jmax (0.0, pos - visible * 0.1); xGlide.jump (scrollX); updateScrollbars(); repaint(); }
    }
    ScrollBar hbar { false }, vbar { true };
private:
    bool panning = false; Point<float> panFrom; double panScrollX = 0; int panTop = 0;
    Rectangle<int> velArea() const { return { 0, getHeight() - velH, getWidth(), velH }; }
    int visibleRows() const { return gridArea().getHeight() / rowH + 1; }
    float pitchToY (int pitch) const { return (float) (gridArea().getY() + (topPitch - pitch) * rowH); }
    int yToPitch (int y) const { return jlimit (0, 127, topPitch - (y - gridArea().getY()) / rowH); }
    float stepToX (double s) const { return (float) (keysW + (s - scrollX) * pxPerStep); }
    double xToStep (float x) const { return (x - keysW) / pxPerStep + scrollX; }
    Rectangle<float> noteRect (const Note& n) const { return { stepToX (n.start) + 0.5f, pitchToY (n.pitch) + 0.5f, jmax (3.0f, (float) (n.length * pxPerStep) - 1), (float) rowH - 1 }; }
    double gridStep() const { switch (snapBox.getSelectedId()) { case 2: return 2; case 3: return 4; case 4: return 0.5; case 5: return 0; default: return 1; } }
    double snapDown (double s) const { const double q = gridStep(); return q > 0 ? std::floor (s / q) * q : s; }
    double snapRound (double s) const { const double q = gridStep(); return q > 0 ? std::round (s / q) * q : s; }
    double snapUp (double s) const { const double q = gridStep(); return q > 0 ? jmax (q, std::round (s / q) * q) : s; }

    std::vector<Note>& notes() { return st.currentPattern().forChannel (jmax (0, st.selectedChannel)); }
    int noteAt (Point<float> p)
    {
        auto* v = st.currentPattern().channelNotes (st.selectedChannel);
        if (v == nullptr) return -1;
        for (int i = (int) v->size() - 1; i >= 0; --i) if (noteRect ((*v)[(size_t) i]).contains (p)) return i;
        return -1;
    }

    void updateTools()
    {
        drawB.setToggleState (tool == 0, dontSendNotification); selB.setToggleState (tool == 1, dontSendNotification);
        setMouseCursor (tool == 0 ? MouseCursor::NormalCursor : MouseCursor::CrosshairCursor);
    }

    void beginMove (int ni, const MouseEvent& e)
    {
        st.checkpoint();
        drag.mode = 1; drag.note = ni; drag.anchorStart = notes()[(size_t) ni].start; drag.lastPitch = notes()[(size_t) ni].pitch;
        drag.moving.clear();
        if (selected.count (ni)) for (int i : selected) drag.moving.push_back ({ i, notes()[(size_t) i] });
        else drag.moving.push_back ({ ni, notes()[(size_t) ni] });
        drag.origLens.clear(); for (auto& n : notes()) drag.origLens.push_back (n.length);
        ignoreUnused (e);
    }

    void velDrag (const MouseEvent& e)
    {
        const auto plot = lanePlot();
        const float v = jlimit (0.0f, 1.0f, (plot.getBottom() - e.position.y) / plot.getHeight());
        laneHover = v;
        const bool reset = e.mods.isPopupMenu();
        if (! laneIsCC())
        {
            st.edit ([&] (Project&)
            {
                auto& ns = notes();
                for (int i = 0; i < (int) ns.size(); ++i)
                {
                    const float x = stepToX (ns[(size_t) i].start);
                    const bool sweep = e.getDistanceFromDragStart() > 3 && x >= jmin (lastLaneX, e.position.x) - 2 && x <= jmax (lastLaneX, e.position.x) + 2;
                    if (std::abs (x - e.position.x) < 6 || sweep || (selected.count (i) && e.mods.isShiftDown())) setNoteLaneValue (ns[(size_t) i], laneMode, v, reset);
                }
            });
        }
        else
        {
            const double res = 0.25;                                       // a point every 1/64 note
            const double s1 = jlimit (0.0, (double) st.currentPattern().lengthSteps, std::round (xToStep (e.position.x) / res) * res);
            const double s0 = lastLaneX < 0 ? s1 : jlimit (0.0, (double) st.currentPattern().lengthSteps, std::round (xToStep (lastLaneX) / res) * res);
            const float v0 = lastLaneV < 0 ? v : lastLaneV;
            const int ch = st.selectedChannel, kind = laneKind(), param = laneParam();
            st.edit ([&] (Project&)
            {
                auto* l = st.currentPattern().lane (ch, kind, param, true);
                if (reset) { l->eraseRange (jmin (s0, s1) - res * 0.5, jmax (s0, s1) + res * 0.5); }
                else
                {
                    const double a = jmin (s0, s1), b = jmax (s0, s1);
                    for (double s = a; s <= b + 1e-9; s += res)
                    {
                        const float t = b > a ? (float) ((s - s0) / (s1 - s0)) : 1.0f;
                        l->setAt (s, v0 + (v - v0) * jlimit (0.0f, 1.0f, t), res);
                    }
                }
                auto& ls = st.currentPattern().lanes;
                ls.erase (std::remove_if (ls.begin(), ls.end(), [] (const CCLane& x) { return x.points.empty(); }), ls.end());
            });
            if (laneBox.getText().endsWith ("*") == false) rebuildLaneBox();
        }
        lastLaneX = e.position.x; lastLaneV = v;
        repaint();
    }

    std::vector<int> chordPitches (int clicked, double start)
    {
        const int mask = scaleMask (st.project.key, st.project.scale);
        int root = clicked;
        if (snapKey.getToggleState() && st.project.scale != 0) root = snapToScale (root, mask);
        const int id = chordBox.getSelectedId();
        if (id <= 1) return { root };
        std::vector<int> chord;
        if (id >= 100)
        {
            // diatonic chord whose root is the clicked scale degree
            const auto& iv = scaleIntervals (st.project.scale == 0 ? 1 : st.project.scale);
            int degree = 0;
            for (int d = 0; d < (int) iv.size(); ++d) if ((st.project.key + iv[(size_t) d]) % 12 == ((root % 12) + 12) % 12) degree = d;
            for (int pc : Harmony::degreeChord (st.project.key, st.project.scale, degree, id == 101)) chord.push_back (pc - (st.project.key + iv[(size_t) degree]) + root);
        }
        else for (int i : chordTypes()[(size_t) (id - 2)].iv) chord.push_back (root + i);
        const int vmode = voiceBox.getSelectedId();
        if (vmode > 1)
        {
            // previous chord = notes starting at the latest start before this one
            double prevStart = -1; std::vector<int> prev;
            for (auto& n : notes()) if (n.start < start - 1e-6 && n.start > prevStart) prevStart = n.start;
            for (auto& n : notes()) if (std::abs (n.start - prevStart) < 1e-6) prev.push_back (n.pitch);
            chord = Harmony::voiceLead (chord, prev, vmode == 2);
        }
        return chord;
    }

    void deleteNotes (std::vector<int> idx)
    {
        if (idx.empty()) return;
        std::sort (idx.begin(), idx.end(), std::greater<int>());
        st.checkpoint();
        st.edit ([&] (Project&) { auto& v = notes(); for (int i : idx) if (isPositiveAndBelow (i, (int) v.size())) v.erase (v.begin() + i); });
        selected.clear();
    }
    void pasteNotes()
    {
        if (clip.empty()) return;
        double first = 1e9; for (auto& n : clip) first = jmin (first, n.start);
        const double at = snapDown (jmax (0.0, scrollX));
        st.checkpoint();
        st.edit ([&] (Project&) { auto& v = notes(); selected.clear(); for (auto n : clip) { n.start = n.start - first + at; v.push_back (n); selected.insert ((int) v.size() - 1); } });
    }
    void duplicateNotes()
    {
        if (selected.empty()) return;
        double a = 1e9, b = 0; auto& v = notes();
        for (int i : selected) { a = jmin (a, v[(size_t) i].start); b = jmax (b, v[(size_t) i].start + v[(size_t) i].length); }
        const double len = std::ceil ((b - a) / 4.0) * 4.0;
        st.checkpoint();
        st.edit ([&] (Project&) { auto& vv = notes(); std::set<int> fresh; for (int i : selected) { auto n = vv[(size_t) i]; n.start += len; vv.push_back (n); fresh.insert ((int) vv.size() - 1); } selected = fresh; });
    }
    void quantize()
    {
        const double q = gridStep() > 0 ? gridStep() : 1.0;
        st.checkpoint();
        st.edit ([&] (Project&)
        {
            auto& v = notes();
            for (int i = 0; i < (int) v.size(); ++i)
                if (selected.empty() || selected.count (i)) { v[(size_t) i].start = std::round (v[(size_t) i].start / q) * q; v[(size_t) i].length = jmax (q, std::round (v[(size_t) i].length / q) * q); }
        });
        if (st.notify) st.notify ("Notes quantized to the grid.");
    }

    // ------------------------------------------------------------ note tools
    void toolsMenu()
    {
        PopupMenu m, arp, strum, chop, hum, gen;
        arp.addItem (10, "Up (1/16)"); arp.addItem (11, "Down (1/16)"); arp.addItem (12, "Up-down (1/16)"); arp.addItem (13, "Random (1/16)"); arp.addItem (14, "Up (1/8)"); arp.addItem (15, "Up, 2 octaves (1/16)");
        m.addSubMenu ("Arpeggiate chords", arp);
        strum.addItem (20, "Strum down (fast)"); strum.addItem (21, "Strum down (slow)"); strum.addItem (22, "Strum up (fast)");
        m.addSubMenu ("Strum chords", strum);
        m.addItem (25, "Flam (ghost hit before each note)");
        chop.addItem (30, "Chop into 1/16s"); chop.addItem (31, "Chop into 1/32s (rolls)"); chop.addItem (32, "Chop into 1/8s"); chop.addItem (33, "Chop into triplets");
        m.addSubMenu ("Chop", chop);
        m.addItem (40, "Flip horizontally (reverse)"); m.addItem (41, "Flip vertically (mirror pitches)");
        hum.addItem (50, "Humanize timing + velocity (subtle)"); hum.addItem (51, "Humanize (loose)"); hum.addItem (52, "Velocity: LFO wave"); hum.addItem (53, "Velocity: fade in"); hum.addItem (54, "Velocity: fade out"); hum.addItem (55, "Velocity: all the same");
        m.addSubMenu ("Humanize / velocity", hum);
        m.addItem (60, "Legato (stretch notes to the next one)");
        m.addItem (61, "Merge touching notes of the same pitch");
        m.addItem (62, "Remove overlaps");
        m.addItem (63, "Key limiter (force every note into the key)");
        gen.addItem (70, "Riff: melody in key"); gen.addItem (71, "Riff: 808 line"); gen.addItem (72, "Random notes in key");
        m.addSubMenu ("Generate (riff machine)", gen);
        m.addSeparator();
        m.addItem (80, "Import MIDI file into this channel...");
        m.addItem (81, "Export this pattern as a MIDI file...");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&toolsB), [this] (int r) { if (r > 0) applyTool (r); });
    }

    void applyTool (int id)
    {
        if (id == 80) { importMidi(); return; }
        if (id == 81) { exportMidi(); return; }
        if (st.project.channels.empty()) return;
        Random rnd;
        const int mask = scaleMask (st.project.key, st.project.scale);
        st.checkpoint();
        st.edit ([&] (Project& p)
        {
            auto& v = notes();
            const int len = st.currentPattern().lengthSteps;
            // the notes we act on: selection, or everything
            std::vector<Note> sel, keep;
            for (int i = 0; i < (int) v.size(); ++i) (selected.empty() || selected.count (i) ? sel : keep).push_back (v[(size_t) i]);
            std::sort (sel.begin(), sel.end(), [] (const Note& a, const Note& b) { return a.start < b.start || (a.start == b.start && a.pitch < b.pitch); });
            auto groups = [&]
            {   // notes that start together = one chord
                std::vector<std::vector<Note>> g;
                for (auto& n : sel) { if (g.empty() || std::abs (g.back().front().start - n.start) > 1e-6) g.push_back ({}); g.back().push_back (n); }
                return g;
            };
            std::vector<Note> out;
            switch (id)
            {
                case 10: case 11: case 12: case 13: case 14: case 15:
                    for (auto& ch : groups())
                    {
                        std::vector<int> ps; for (auto& n : ch) ps.push_back (n.pitch);
                        std::sort (ps.begin(), ps.end());
                        if (id == 15) { const auto base = ps; for (int x : base) ps.push_back (x + 12); }
                        if (id == 11) std::reverse (ps.begin(), ps.end());
                        if (id == 12) { auto down = ps; std::reverse (down.begin(), down.end()); for (size_t k = 1; k + 1 < down.size(); ++k) ps.push_back (down[k]); }
                        const double stepLen = id == 14 ? 2.0 : 1.0, total = ch.front().length;
                        int k = 0;
                        for (double t = 0; t < total - 1e-6; t += stepLen, ++k)
                        {
                            Note n = ch.front(); n.start = ch.front().start + t; n.length = jmin (stepLen, total - t);
                            n.pitch = id == 13 ? ps[(size_t) rnd.nextInt ((int) ps.size())] : ps[(size_t) (k % (int) ps.size())];
                            out.push_back (n);
                        }
                    }
                    break;
                case 20: case 21: case 22:
                    for (auto& ch : groups())
                    {
                        auto c = ch;
                        std::sort (c.begin(), c.end(), [id] (const Note& a, const Note& b) { return id == 22 ? a.pitch > b.pitch : a.pitch < b.pitch; });
                        const double gap = id == 21 ? 0.25 : 0.1;
                        for (size_t k = 0; k < c.size(); ++k) { c[k].start += gap * (double) k; c[k].length = jmax (0.25, c[k].length - gap * (double) k); out.push_back (c[k]); }
                    }
                    break;
                case 25:
                    for (auto n : sel) { out.push_back (n); Note f = n; f.start = jmax (0.0, n.start - 0.25); f.length = 0.25; f.velocity = n.velocity * 0.45f; if (n.start >= 0.25) out.push_back (f); }
                    break;
                case 30: case 31: case 32: case 33:
                {
                    const double piece = id == 30 ? 1.0 : (id == 31 ? 0.5 : (id == 32 ? 2.0 : 4.0 / 3.0));
                    for (auto& n : sel) for (double t = 0; t < n.length - 1e-6; t += piece) { Note c = n; c.start = n.start + t; c.length = jmin (piece, n.length - t) * 0.9; out.push_back (c); }
                    break;
                }
                case 40:
                {
                    double a = 1e9, b = 0; for (auto& n : sel) { a = jmin (a, n.start); b = jmax (b, n.start + n.length); }
                    for (auto n : sel) { n.start = a + (b - (n.start + n.length)); out.push_back (n); }
                    break;
                }
                case 41:
                {
                    int lo = 127, hi = 0; for (auto& n : sel) { lo = jmin (lo, n.pitch); hi = jmax (hi, n.pitch); }
                    for (auto n : sel) { n.pitch = lo + hi - n.pitch; if (p.scale != 0) n.pitch = snapToScale (n.pitch, mask); out.push_back (n); }
                    break;
                }
                case 50: case 51:
                {
                    const double tAmt = id == 50 ? 0.08 : 0.2; const float vAmt = id == 50 ? 0.1f : 0.25f;
                    for (auto n : sel) { n.start = jmax (0.0, n.start + (rnd.nextDouble() - 0.5) * 2 * tAmt); n.velocity = jlimit (0.05f, 1.0f, n.velocity + (rnd.nextFloat() - 0.5f) * 2 * vAmt); out.push_back (n); }
                    break;
                }
                case 52: case 53: case 54: case 55:
                {
                    double a = 1e9, b = 0; for (auto& n : sel) { a = jmin (a, n.start); b = jmax (b, n.start); }
                    for (auto n : sel)
                    {
                        const double t = b > a ? (n.start - a) / (b - a) : 0.0;
                        n.velocity = id == 52 ? (float) (0.55 + 0.4 * std::sin (t * MathConstants<double>::twoPi * 2)) : (id == 53 ? (float) (0.2 + 0.75 * t) : (id == 54 ? (float) (0.95 - 0.75 * t) : 0.8f));
                        out.push_back (n);
                    }
                    break;
                }
                case 60:
                    for (size_t k = 0; k < sel.size(); ++k)
                    {
                        Note n = sel[k]; double next = len;
                        for (size_t q = k + 1; q < sel.size(); ++q) if (sel[q].start > n.start + 1e-6) { next = sel[q].start; break; }
                        n.length = jmax (0.25, next - n.start); out.push_back (n);
                    }
                    break;
                case 61:
                {
                    auto c = sel; std::sort (c.begin(), c.end(), [] (const Note& a, const Note& b) { return a.pitch < b.pitch || (a.pitch == b.pitch && a.start < b.start); });
                    for (auto& n : c) { if (! out.empty() && out.back().pitch == n.pitch && std::abs (out.back().start + out.back().length - n.start) < 0.01) out.back().length += n.length; else out.push_back (n); }
                    break;
                }
                case 62:
                {
                    auto c = sel; std::sort (c.begin(), c.end(), [] (const Note& a, const Note& b) { return a.pitch < b.pitch || (a.pitch == b.pitch && a.start < b.start); });
                    for (size_t k = 0; k < c.size(); ++k) { if (k + 1 < c.size() && c[k + 1].pitch == c[k].pitch && c[k].start + c[k].length > c[k + 1].start) c[k].length = jmax (0.1, c[k + 1].start - c[k].start); out.push_back (c[k]); }
                    break;
                }
                case 63: for (auto n : sel) { n.pitch = p.scale == 0 ? n.pitch : snapToScale (n.pitch, mask); out.push_back (n); } break;
                case 70: case 71: case 72:
                {
                    keep.clear();                    // generators replace this channel's notes
                    const auto& iv = scaleIntervals (p.scale == 0 ? 1 : p.scale);
                    const int base = id == 71 ? 36 + p.key - (p.key > 6 ? 12 : 0) : 60 + p.key - (p.key > 6 ? 12 : 0);
                    int deg = 0;
                    for (double t = 0; t < len; )
                    {
                        const double durs[] = { 1, 1, 2, 2, 3, 4 };
                        double d = id == 72 ? 1 : durs[rnd.nextInt (id == 71 ? 6 : 5)];
                        if (id == 71 && rnd.nextFloat() < 0.3f) { t += 2; continue; }
                        deg = id == 72 ? rnd.nextInt (14) - 3 : jlimit (-3, 9, deg + rnd.nextInt (5) - 2);
                        const int oct = (int) std::floor (deg / (double) iv.size());
                        const int idx = ((deg % (int) iv.size()) + (int) iv.size()) % (int) iv.size();
                        Note n; n.start = t; n.length = jmin (d, (double) len - t); n.pitch = base + oct * 12 + iv[(size_t) idx];
                        n.velocity = 0.65f + 0.3f * rnd.nextFloat(); n.slide = id == 71 && rnd.nextFloat() < 0.2f;
                        if (rnd.nextFloat() > 0.12f) out.push_back (n);
                        t += d;
                    }
                    break;
                }
                default: out = sel;
            }
            v = keep; v.insert (v.end(), out.begin(), out.end());
        });
        selected.clear();
        repaint();
    }

    void importMidi()
    {
        midiChooser = std::make_unique<FileChooser> ("Import a MIDI file", File::getSpecialLocation (File::userMusicDirectory), "*.mid;*.midi");
        midiChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            FileInputStream in (fc.getResult());
            MidiFile mf;
            if (! in.openedOk() || ! mf.readFrom (in)) return;
            const double tpq = mf.getTimeFormat() > 0 ? mf.getTimeFormat() : 96;
            std::vector<Note> fresh; double end = 0;
            for (int t = 0; t < mf.getNumTracks(); ++t)
            {
                MidiMessageSequence seq (*mf.getTrack (t));
                seq.updateMatchedPairs();
                for (auto* e : seq)
                    if (e->message.isNoteOn() && e->noteOffObject != nullptr)
                    {
                        Note n; n.pitch = e->message.getNoteNumber(); n.velocity = e->message.getFloatVelocity();
                        n.start = e->message.getTimeStamp() / tpq * kStepsPerBeat;
                        n.length = jmax (0.25, (e->noteOffObject->message.getTimeStamp() - e->message.getTimeStamp()) / tpq * kStepsPerBeat);
                        fresh.push_back (n); end = jmax (end, n.start + n.length);
                    }
            }
            if (fresh.empty()) return;
            st.checkpoint();
            st.edit ([&] (Project&)
            {
                auto& pat = st.currentPattern();
                pat.lengthSteps = jmax (pat.lengthSteps, (int) std::ceil (end / 16.0) * 16);
                auto& v = notes(); v.insert (v.end(), fresh.begin(), fresh.end());
            });
            if (st.notify) st.notify ("Imported " + String ((int) fresh.size()) + " notes from " + fc.getResult().getFileName());
            scrollToNotes();
        });
    }
    void exportMidi()
    {
        midiChooser = std::make_unique<FileChooser> ("Export MIDI", AppState::renderedDir().getChildFile (st.currentPattern().name + ".mid"), "*.mid");
        midiChooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
        {
            if (fc.getResult() == File()) return;
            MidiFile mf; mf.setTicksPerQuarterNote (96);
            const auto& pat = st.currentPattern();
            for (int c = 0; c < (int) pat.notes.size() && c < (int) st.project.channels.size(); ++c)
            {
                if (pat.notes[(size_t) c].empty()) continue;
                MidiMessageSequence seq;
                auto nameEv = MidiMessage::textMetaEvent (3, st.project.channels[(size_t) c].name); nameEv.setTimeStamp (0); seq.addEvent (nameEv);
                if (c == 0) { auto tempo = MidiMessage::tempoMetaEvent ((int) (60000000.0 / st.project.bpm)); tempo.setTimeStamp (0); seq.addEvent (tempo); }
                for (auto& n : pat.notes[(size_t) c])
                {
                    seq.addEvent (MidiMessage::noteOn (1, n.pitch, n.velocity).withTimeStamp (n.start / kStepsPerBeat * 96));
                    seq.addEvent (MidiMessage::noteOff (1, n.pitch).withTimeStamp ((n.start + n.length) / kStepsPerBeat * 96));
                }
                seq.updateMatchedPairs();
                mf.addTrack (seq);
            }
            auto f = fc.getResult().withFileExtension ("mid");
            f.deleteFile();
            FileOutputStream out (f);
            if (out.openedOk() && mf.writeTo (out)) { if (st.notify) st.notify ("Exported " + f.getFileName()); }
        });
    }

    void keyMenu (int pitch)
    {
        PopupMenu m, load;
        m.addSectionHeader ("Key " + noteName (pitch));
        m.addItem (1, "Rename this key...");
        m.addItem (2, "Clear this key's label");
        m.addItem (3, "Clear all key labels");
        m.addSeparator();
        m.addItem (4, "Save key labels as preset...");
        presetFiles.clear(); int id = 100;
        auto dir = AppState::keyLabelDir();
        for (auto& sub : dir.findChildFiles (File::findDirectories, false))
        {
            PopupMenu sm;
            for (auto& f : sub.findChildFiles (File::findFiles, false, "*.xml")) { sm.addItem (id, f.getFileNameWithoutExtension()); presetFiles[id++] = f; }
            load.addSubMenu (sub.getFileName(), sm);
        }
        for (auto& f : dir.findChildFiles (File::findFiles, false, "*.xml")) { load.addItem (id, f.getFileNameWithoutExtension()); presetFiles[id++] = f; }
        m.addSubMenu ("Load key-label preset", load, ! presetFiles.empty());
        m.addItem (5, "Label drum keys (kick, snare, hats...)");
        m.showMenuAsync (PopupMenu::Options(), [this, pitch] (int r)
        {
            if (r == 1)
            {
                auto* aw = new AlertWindow ("Rename key", "Name for " + noteName (pitch) + " (e.g. Kick, Hook note, Verse root)", MessageBoxIconType::NoIcon);
                auto it = st.project.keyLabels.find (pitch);
                aw->addTextEditor ("n", it != st.project.keyLabels.end() ? it->second : String());
                aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
                aw->enterModalState (true, ModalCallbackFunction::create ([this, pitch, aw] (int res)
                { if (res == 1) { const auto t = aw->getTextEditorContents ("n").trim(); st.edit ([&] (Project& p) { if (t.isEmpty()) p.keyLabels.erase (pitch); else p.keyLabels[pitch] = t; }); } }), true);
            }
            else if (r == 2) st.edit ([&] (Project& p) { p.keyLabels.erase (pitch); });
            else if (r == 3) st.edit ([&] (Project& p) { p.keyLabels.clear(); });
            else if (r == 4)
            {
                auto* aw = new AlertWindow ("Save key labels", "Preset name. Use Folder/Name to put it in a folder.", MessageBoxIconType::NoIcon);
                aw->addTextEditor ("n", "My labels");
                aw->addButton ("Save", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
                aw->enterModalState (true, ModalCallbackFunction::create ([this, aw] (int res)
                {
                    if (res != 1) return;
                    const auto name = aw->getTextEditorContents ("n").trim();
                    if (name.isEmpty()) return;
                    auto f = AppState::keyLabelDir();
                    if (name.contains ("/")) f = f.getChildFile (File::createLegalFileName (name.upToFirstOccurrenceOf ("/", false, false)));
                    f.createDirectory();
                    XmlElement x ("KeyLabels");
                    for (auto& [k, v] : st.project.keyLabels) { auto* e = x.createNewChildElement ("Key"); e->setAttribute ("pitch", k); e->setAttribute ("label", v); }
                    x.writeTo (f.getChildFile (File::createLegalFileName (name.fromLastOccurrenceOf ("/", false, false)) + ".xml"));
                }), true);
            }
            else if (r == 5)
                st.edit ([] (Project& p) { p.keyLabels[36] = "Kick"; p.keyLabels[38] = "Snare"; p.keyLabels[39] = "Clap"; p.keyLabels[42] = "Hat"; p.keyLabels[46] = "Open Hat"; p.keyLabels[37] = "Rim"; p.keyLabels[49] = "Crash"; });
            else if (presetFiles.count (r))
                if (auto x = XmlDocument::parse (presetFiles[r]))
                    st.edit ([&] (Project& p) { p.keyLabels.clear(); for (auto* e : x->getChildWithTagNameIterator ("Key")) p.keyLabels[e->getIntAttribute ("pitch")] = e->getStringAttribute ("label"); });
        });
    }

    // ------------------------------------------------------------ progression tool
    struct ProgressionTool : public Component
    {
        ProgressionTool (PianoRollView& o) : owner (o)
        {
            addAndMakeVisible (prog); for (int i = 0; i < (int) Harmony::progressions().size(); ++i) prog.addItem (Harmony::progressions()[(size_t) i].name, i + 1);
            prog.setSelectedId (o.st.project.scale == 1 ? 5 : 1, dontSendNotification);
            addAndMakeVisible (len); len.addItemList ({ "Half bar per chord", "1 bar per chord", "2 bars per chord" }, 1); len.setSelectedId (2, dontSendNotification);
            addAndMakeVisible (sevenths); sevenths.setButtonText ("7th chords");
            addAndMakeVisible (lead); lead.setButtonText ("Voice leading"); lead.setToggleState (true, dontSendNotification);
            addAndMakeVisible (bass); bass.setButtonText ("Bassline mode");
            addAndMakeVisible (bassChan);
            for (int i = 0; i < (int) o.st.project.channels.size(); ++i) bassChan.addItem (o.st.project.channels[(size_t) i].name, i + 1);
            for (int i = 0; i < (int) o.st.project.channels.size(); ++i)
                if (o.st.project.channels[(size_t) i].drum == DrumKind::Bass808 && o.st.project.channels[(size_t) i].type == InstType::Drum) bassChan.setSelectedId (i + 1, dontSendNotification);
            if (bassChan.getSelectedId() == 0 && o.st.project.channels.size() > 0) bassChan.setSelectedId (1, dontSendNotification);
            addAndMakeVisible (bassStyle); bassStyle.addItemList ({ "Roots on the beat", "Trap 808 bounce", "Octave jumps", "Held roots" }, 1); bassStyle.setSelectedId (2, dontSendNotification);
            addAndMakeVisible (write); write.setButtonText ("WRITE IT");
            write.onClick = [this] { owner.writeProgression (prog.getSelectedId() - 1, len.getSelectedId(), sevenths.getToggleState(), lead.getToggleState(), bass.getToggleState(), bassChan.getSelectedId() - 1, bassStyle.getSelectedId()); };
            setSize (380, 300);
        }
        void paint (Graphics& g) override
        {
            g.fillAll (col::bg);
            g.setColour (col::accent); g.setFont (zfont (16.0f, true)); g.drawText ("CHORD PROGRESSION", 14, 8, 300, 24, Justification::centredLeft);
            g.setColour (col::dim); g.setFont (zfont (12.0f)); g.drawText ("In " + keyNames()[owner.st.project.key] + " " + scaleNames()[owner.st.project.scale] + " - fills the whole pattern", 14, 30, 350, 18, Justification::centredLeft);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14).withTrimmedTop (42);
            prog.setBounds (r.removeFromTop (28)); r.removeFromTop (6);
            len.setBounds (r.removeFromTop (28)); r.removeFromTop (6);
            auto row = r.removeFromTop (26); sevenths.setBounds (row.removeFromLeft (170)); lead.setBounds (row);
            r.removeFromTop (10);
            row = r.removeFromTop (26); bass.setBounds (row.removeFromLeft (150)); bassChan.setBounds (row);
            r.removeFromTop (6); bassStyle.setBounds (r.removeFromTop (28));
            write.setBounds (r.removeFromBottom (32));
        }
        PianoRollView& owner;
        ComboBox prog, len, bassChan, bassStyle; ToggleButton sevenths, lead, bass; TextButton write;
    };

    void showProgressionTool()
    {
        if (st.project.channels.empty()) return;
        CallOutBox::launchAsynchronously (std::make_unique<ProgressionTool> (*this), progB.getScreenBounds(), nullptr);
    }

public:
    void writeProgression (int progIndex, int lenMode, bool sevenths, bool lead, bool bass, int bassChannel, int bassStyle)
    {
        const auto& pr = Harmony::progressions()[(size_t) jlimit (0, (int) Harmony::progressions().size() - 1, progIndex)];
        const double chordLen = lenMode == 1 ? 8 : (lenMode == 2 ? 16 : 32);
        const int key = st.project.key, scale = st.project.scale;
        const int ch = st.selectedChannel;
        const int baseOct = 60;
        st.checkpoint();
        st.edit ([&] (Project& p)
        {
            auto& pat = st.currentPattern();
            const int total = pat.lengthSteps;
            auto& v = pat.forChannel (ch);
            v.clear();
            std::vector<int> prev;
            std::vector<int> roots;
            int k = 0;
            for (double s = 0; s < total; s += chordLen, ++k)
            {
                const int degree = pr.degrees[(size_t) (k % (int) pr.degrees.size())];
                auto chord = Harmony::degreeChord (key, scale, degree, sevenths);
                for (auto& n : chord) n += baseOct - 12 * (key >= 7 ? 1 : 0);
                roots.push_back (chord.front());
                if (lead) chord = Harmony::voiceLead (chord, prev, true);
                prev = chord;
                for (int pitch : chord) { Note n; n.pitch = pitch; n.start = s; n.length = jmin (chordLen, (double) total - s); n.velocity = 0.72f; v.push_back (n); }
            }
            if (bass && isPositiveAndBelow (bassChannel, (int) p.channels.size()) && bassChannel != ch)
            {
                auto& b = pat.forChannel (bassChannel);
                b.clear();
                const auto& bc = p.channels[(size_t) bassChannel];
                const int bassBase = bc.type == InstType::Drum ? 36 : 36;
                k = 0;
                for (double s = 0; s < total; s += chordLen, ++k)
                {
                    int r = roots[(size_t) k % roots.size()] % 12 + bassBase;
                    if (r > bassBase + 7) r -= 12;
                    auto add = [&] (double at, double len, int pitch, bool slide = false)
                    { if (at < s + chordLen && at < total) { Note n; n.pitch = pitch; n.start = at; n.length = jmin (len, s + chordLen - at); n.velocity = 0.85f; n.slide = slide; b.push_back (n); } };
                    switch (bassStyle)
                    {
                        case 1: for (double t = 0; t < chordLen; t += 4) add (s + t, 3, r); break;
                        case 2: add (s, 3, r); add (s + 3, 1, r); add (s + 6, 2, r); add (s + 10, 2, r + 12, true); add (s + 12, 4, r, true); break;
                        case 3: for (double t = 0; t < chordLen; t += 2) add (s + t, 1.5, r + ((int) (t / 2) % 2) * 12); break;
                        default: add (s, chordLen, r); break;
                    }
                }
            }
        });
        if (st.notify) st.notify (String ("Wrote ") + pr.name + (bass ? " with a bassline" : "") + ". Press PLAY to hear it.");
        scrollToNotes();
    }

private:
    // ------------------------------------------------------------ chord detection
    struct ChordSeg { double start, end; String name; };
    void detectChords()
    {
        chordSegments.clear();
        auto* v = st.currentPattern().channelNotes (st.selectedChannel);
        if (v == nullptr || v->empty()) { currentChord = {}; return; }
        std::set<double> starts;
        for (auto& n : *v) starts.insert (n.start);
        std::vector<double> pts (starts.begin(), starts.end());
        for (size_t i = 0; i < pts.size(); ++i)
        {
            const double t = pts[i] + 0.01;
            std::vector<int> sounding;
            for (auto& n : *v) if (n.start <= t && n.start + n.length > t) sounding.push_back (n.pitch);
            const auto name = detectChord (sounding);
            if (name.isEmpty()) continue;
            double end = i + 1 < pts.size() ? pts[i + 1] : 0;
            for (auto& n : *v) if (n.start <= t && n.start + n.length > t) end = jmax (end, n.start + n.length);
            if (! chordSegments.empty() && chordSegments.back().name == name && chordSegments.back().end >= pts[i] - 0.01) { chordSegments.back().end = jmax (chordSegments.back().end, end); continue; }
            if (! chordSegments.empty() && chordSegments.back().end > pts[i]) chordSegments.back().end = pts[i];
            chordSegments.push_back ({ pts[i], end, name });
        }
        updateCurrentChord();
    }
    void updateCurrentChord()
    {
        String c;
        auto* v = st.currentPattern().channelNotes (st.selectedChannel);
        if (v != nullptr && ! selected.empty())
        {
            std::vector<int> ps; for (int i : selected) if (isPositiveAndBelow (i, (int) v->size())) ps.push_back ((*v)[(size_t) i].pitch);
            c = detectChord (ps);
        }
        else
        {
            const double t = st.engine.playing && ! st.engine.songMode ? st.engine.position.load() : -1;
            for (auto& seg : chordSegments) if (t >= seg.start && t < seg.end) c = seg.name;
            if (t < 0 && ! chordSegments.empty()) c = chordSegments.front().name;
        }
        if (c != currentChord) { currentChord = c; repaint (getWidth() - 170, toolH, 170, toolH); }
    }

    void changeListenerCallback (ChangeBroadcaster*) override
    {
        chanBox.clear (dontSendNotification);
        for (int i = 0; i < (int) st.project.channels.size(); ++i) chanBox.addItem (st.project.channels[(size_t) i].name, i + 1);
        chanBox.setSelectedId (st.selectedChannel + 1, dontSendNotification);
        keyBox.setSelectedId (st.project.key + 1, dontSendNotification);
        scaleBox.setSelectedId (st.project.scale + 1, dontSendNotification);
        if (st.selectedChannel != lastChannel) { lastChannel = st.selectedChannel; selected.clear(); }
        rebuildLaneBox();
        if (st.remoteEpoch != seenEpoch) { seenEpoch = st.remoteEpoch; selected.clear(); }   // a collaborator changed notes
        detectChords();
        repaint();
    }
    void applyZoom() { pxPerStep = (float) zoomGlide.value; scrollX = jmax (0.0, zoomAnchorStep - (zoomAnchorX - keysW) / pxPerStep); xGlide.jump (scrollX); repaint(); }
    Glide xGlide, zoomGlide; float zoomAnchorX = 0; double zoomAnchorStep = 0;
    void timerCallback() override
    {
        bool moving = false;
        if (zoomGlide.step()) { applyZoom(); moving = true; }
        if (xGlide.step()) { scrollX = xGlide.value; repaint(); moving = true; }
        if (! moving && getTimerInterval() < 30) startTimerHz (30);
        if (st.engine.playing && ! st.engine.songMode) { updateCurrentChord(); if (st.followPlayback) scrollToPlayhead(); repaint(); }
        else if (wasPlaying) repaint();
        wasPlaying = st.engine.playing;
        updateScrollbars();
    }

    ComboBox laneBox; TextButton laneClearB;
    int laneMode = 0; float laneHover = -1, lastLaneX = -1, lastLaneV = -1;
    struct Drag { int mode = 0, note = -1, lastPitch = -1; double anchorStart = 0, origLen = 0; std::vector<std::pair<int, Note>> moving; std::vector<double> origLens; };

    AppState& st;
    IconButton drawB { art::Pencil, "Draw (P): click to add notes, drag to move, drag the right edge to lengthen, right-click deletes. Alt-click makes a slide note." },
               selB { art::Select, "Select (E): drag a box to select notes. Arrow keys move them up/down (Shift = octave)." },
               slideB { art::Automation, "Slide notes: new notes glide from the previous note (great for 808s)" };
    ComboBox chanBox, keyBox, scaleBox, snapBox, chordBox, voiceBox;
    ToggleButton snapKey;
    TextButton progB, quantB, toolsB;
    std::unique_ptr<FileChooser> midiChooser;
    int tool = 0, topPitch = 72, rowH = 14, heldKey = -1, lastChannel = -1;
    float pxPerStep = 26.0f;
    double scrollX = 0, lastLength = 1;
    std::set<int> selected;
    uint32 seenEpoch = 0;
    std::vector<Note> clip;
    Drag drag;
    bool erasing = false, wasPlaying = false;
    Point<float> boxStart; Rectangle<int> boxSel;
    std::vector<ChordSeg> chordSegments;
    String currentChord;
    std::map<int, File> presetFiles;
};

} // namespace zs
