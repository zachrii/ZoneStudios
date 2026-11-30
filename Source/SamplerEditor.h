// Zone Studios - the Zone Sampler editor (808s, one-shots, loops)
// Waveform with draggable start / end / loop markers, graph editors for the volume, pitch and filter envelopes
// (drag the points), an LFO page and every playback setting. Every control changes the sound immediately.
#pragma once
#include "AppState.h"
#include "Theme.h"

namespace zs
{

// ------------------------------------------------------------------------------------------------ waveform + markers
class SampleWaveView : public Component
{
public:
    std::function<SamplerParams&()> params;            // live params of the channel
    std::function<void (std::function<void (SamplerParams&)>)> change;
    std::function<void()> onPreview, onDragStart;

    void setSample (std::shared_ptr<AudioBuffer<float>> b)
    {
        buffer = std::move (b);
        peaks.clear();
        if (buffer == nullptr || buffer->getNumSamples() == 0) { repaint(); return; }
        const int cols = 1200, len = buffer->getNumSamples();
        peaks.resize (cols);
        for (int c = 0; c < cols; ++c)
        {
            const int a = (int) ((int64) len * c / cols), b2 = jmax (a + 1, (int) ((int64) len * (c + 1) / cols));
            float mx = 0;
            for (int ch = 0; ch < buffer->getNumChannels(); ++ch) mx = jmax (mx, buffer->getMagnitude (ch, a, b2 - a));
            peaks[(size_t) c] = mx;
        }
        repaint();
    }
    bool hasSample() const { return ! peaks.empty(); }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (tok::surface0); g.fillRoundedRectangle (r, 6);
        g.setColour (col::line); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
        if (peaks.empty())
        {
            g.setColour (col::dim); g.setFont (zfont (13));
            g.drawText ("Drop a sound here, or press LOAD", getLocalBounds(), Justification::centred);
            return;
        }
        auto& p = params();
        const float w = r.getWidth(), h = r.getHeight(), mid = h * 0.5f;
        // dim outside the region
        const float xs = p.start * w, xe = p.end * w;
        // loop area
        if (p.loop != SamplerParams::NoLoop)
        {
            g.setColour (col::accent.withAlpha (0.10f));
            g.fillRect (p.loopStart * w, 0.0f, (p.loopEnd - p.loopStart) * w, h);
        }
        Path wave;
        for (int x = 0; x < (int) w; ++x)
        {
            const float pk = peaks[(size_t) jlimit (0, (int) peaks.size() - 1, (int) (x / w * peaks.size()))];
            const float hgt = jmin (1.0f, pk) * (mid - 4);
            const bool inside = x >= xs && x <= xe;
            g.setColour (inside ? col::accent.withAlpha (0.9f) : col::dim.withAlpha (0.35f));
            g.drawVerticalLine (x, mid - hgt, mid + hgt + 1);
        }
        auto marker = [&] (float x, Colour c, const String& label, bool top)
        {
            g.setColour (c); g.drawVerticalLine ((int) x, 0, h);
            g.setFont (zfont (10, true));
            Rectangle<float> tag (x - 1, top ? 0.0f : h - 14, 22, 14);
            if (x > w - 24) tag.setX (x - 21);
            g.fillRoundedRectangle (tag, 3);
            g.setColour (Colours::black); g.drawText (label, tag, Justification::centred);
        };
        marker (xs, col::text, "S", true);
        marker (xe, col::text, "E", true);
        if (p.loop != SamplerParams::NoLoop)
        {
            marker (p.loopStart * w, col::ember, "L", false);
            marker (p.loopEnd * w, col::ember, "L", false);
        }
        if (p.reverse) { g.setColour (col::ember); g.setFont (zfont (11, true)); g.drawText ("REVERSED", getLocalBounds().reduced (8, 4), Justification::topRight); }
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (peaks.empty()) return;
        auto& p = params();
        const float w = (float) getWidth();
        const float cand[] = { p.start * w, p.end * w, p.loopStart * w, p.loopEnd * w };
        dragging = -1;
        float best = 9;
        for (int i = 0; i < 4; ++i)
        {
            if (i >= 2 && p.loop == SamplerParams::NoLoop) continue;
            const bool topHalf = e.y < getHeight() / 2;
            const float d = std::abs (cand[i] - (float) e.x) - ((i < 2) == topHalf ? 3.0f : 0.0f);
            if (d < best) { best = d; dragging = i; }
        }
        if (dragging >= 0) { if (onDragStart) onDragStart(); }
        else if (onPreview) onPreview();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (dragging < 0) return;
        const float f = jlimit (0.0f, 1.0f, (float) e.x / (float) getWidth());
        const int which = dragging;
        change ([which, f] (SamplerParams& p)
        {
            switch (which)
            {
                case 0: p.start = jmin (f, p.end - 0.001f); break;
                case 1: p.end = jmax (f, p.start + 0.001f); break;
                case 2: p.loopStart = jlimit (p.start, p.loopEnd - 0.001f, f); break;
                case 3: p.loopEnd = jlimit (p.loopStart + 0.001f, p.end, f); break;
                default: break;
            }
        });
        repaint();
    }
    void mouseUp (const MouseEvent&) override { dragging = -1; }
    void mouseMove (const MouseEvent& e) override
    {
        if (peaks.empty()) { setMouseCursor (MouseCursor::NormalCursor); return; }
        auto& p = params();
        const float w = (float) getWidth();
        bool near = std::abs (p.start * w - e.x) < 7 || std::abs (p.end * w - e.x) < 7;
        if (p.loop != SamplerParams::NoLoop) near = near || std::abs (p.loopStart * w - e.x) < 7 || std::abs (p.loopEnd * w - e.x) < 7;
        setMouseCursor (near ? MouseCursor::LeftRightResizeCursor : MouseCursor::PointingHandCursor);
    }

private:
    std::shared_ptr<AudioBuffer<float>> buffer;
    std::vector<float> peaks;
    int dragging = -1;
};

// ------------------------------------------------------------------------------------------------ envelope graph
class EnvelopeGraph : public Component
{
public:
    std::function<EnvParams&()> env;
    std::function<void (std::function<void (EnvParams&)>)> change;
    std::function<void()> onDragStart;
    String unitLabel;          // "volume", "+12 st", ...

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (tok::surface0); g.fillRoundedRectangle (r, 6);
        g.setColour (col::line); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
        auto& p = env();
        const auto area = plotArea();
        // grid
        g.setColour (col::line.withAlpha (0.6f));
        for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (area.getY() + area.getHeight() * i / 4), area.getX(), area.getRight());
        const double T = drag >= 0 ? dragT : totalTime (p);
        // grid lines every "nice" time step
        const double stepT = niceStep (T);
        g.setFont (zfont (9.5f));
        for (double t = stepT; t < T; t += stepT)
        {
            const float x = xFor (t, T);
            g.setColour (col::line.withAlpha (0.45f)); g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
            g.setColour (col::dim.withAlpha (0.7f)); g.drawText (fmtTime (t), (int) x + 2, (int) area.getBottom() - 12, 50, 12, Justification::centredLeft);
        }
        // the curve, simulated with the real envelope generator so it shows exactly what you'll hear
        Path path;
        const int N = jmax (60, (int) area.getWidth());
        ZEnvelope sim;
        const double rate = N / T;
        sim.start (p, rate);
        const double relAt = p.delay + p.attack + p.hold + p.decay + sustainShow (T);
        for (int i = 0; i <= N; ++i)
        {
            const double t = i / rate;
            if (t >= relAt && sim.stage != ZEnvelope::Release && sim.stage != ZEnvelope::Idle) sim.release();
            const float v = sim.next();
            const float x = xFor (t, T), y = area.getBottom() - v * area.getHeight();
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        Path fill (path); fill.lineTo (area.getRight(), area.getBottom()); fill.lineTo (area.getX(), area.getBottom()); fill.closeSubPath();
        const Colour c = p.on ? col::accent : col::dim;
        g.setGradientFill (ColourGradient (c.withAlpha (0.35f), 0, area.getY(), c.withAlpha (0.02f), 0, area.getBottom(), false));
        g.fillPath (fill);
        g.setColour (c); g.strokePath (path, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        // handles
        const auto pts = points (p, T);
        for (int i = 0; i < (int) pts.size(); ++i)
        {
            const bool hot = i == drag || i == hover;
            g.setColour (hot ? col::text : c.brighter (0.2f));
            g.fillEllipse (pts[(size_t) i].x - 5, pts[(size_t) i].y - 5, 10, 10);
            g.setColour (Colours::black); g.drawEllipse (pts[(size_t) i].x - 5, pts[(size_t) i].y - 5, 10, 10, 1);
        }
        g.setColour (col::dim); g.setFont (zfont (10, true));
        const char* names[] = { "DELAY", "ATTACK", "HOLD", "DECAY / SUSTAIN", "RELEASE" };
        if (hover >= 0 || drag >= 0) g.drawText (names[drag >= 0 ? drag : hover], getLocalBounds().reduced (8, 4), Justification::topLeft);
        g.drawText (unitLabel + (p.on ? String() : "  (OFF - drag a point to switch it on)"), getLocalBounds().reduced (8, 4), Justification::topRight);
    }

    void mouseMove (const MouseEvent& e) override { const int h = hit (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override
    {
        drag = hit (e.position);
        if (drag >= 0) { dragT = totalTime (env()); if (onDragStart) onDragStart(); }
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (drag < 0) return;
        const auto area = plotArea();
        const double T = dragT;
        const double t = jlimit (0.0, T * 1.5, (double) (e.position.x - area.getX()) / area.getWidth() * T);
        const float lvl = jlimit (0.0f, 1.0f, (area.getBottom() - e.position.y) / area.getHeight());
        const int which = drag;
        const bool fine = e.mods.isShiftDown();
        change ([which, t, lvl, fine, T] (EnvParams& p)
        {
            auto q = [fine] (double v) { return (float) (fine ? v : std::round (v * 1000.0) / 1000.0); };
            switch (which)
            {
                case 0: p.delay = q (jmax (0.0, t)); break;
                case 1: p.attack = q (jmax (0.0, t - p.delay)); break;
                case 2: p.hold = q (jmax (0.0, t - p.delay - p.attack)); break;
                case 3: p.decay = q (jmax (0.0, t - p.delay - p.attack - p.hold)); p.sustain = lvl; break;
                case 4: p.release = q (jmax (0.0, t - (p.delay + p.attack + p.hold + p.decay + sustainShow (T)))); break;
                default: break;
            }
        });
        repaint();
    }
    void mouseUp (const MouseEvent&) override { drag = -1; repaint(); }
    void mouseDoubleClick (const MouseEvent&) override { change ([] (EnvParams& p) { p.on = ! p.on; }); repaint(); }

private:
    Rectangle<float> plotArea() const { return getLocalBounds().toFloat().reduced (12, 18).withTrimmedBottom (-6); }
    static double sustainShow (double T) { return T * 0.18; }
    static double totalTime (const EnvParams& p)
    {
        const double core = p.delay + p.attack + p.hold + p.decay + p.release;
        return jmax (0.05, core / 0.82);        // keep ~18% for the sustain plateau
    }
    float xFor (double t, double T) const { const auto a = plotArea(); return a.getX() + (float) (t / T) * a.getWidth(); }
    std::array<Point<float>, 5> points (const EnvParams& p, double T) const
    {
        const auto a = plotArea();
        const float top = a.getY(), bot = a.getBottom();
        const double t1 = p.delay, t2 = t1 + p.attack, t3 = t2 + p.hold, t4 = t3 + p.decay, t5 = t4 + sustainShow (T) + p.release;
        const float sy = bot - p.sustain * a.getHeight();
        return { Point<float> (xFor (t1, T), bot), Point<float> (xFor (t2, T), top), Point<float> (xFor (t3, T), top), Point<float> (xFor (t4, T), sy), Point<float> (xFor (t5, T), bot) };
    }
    int hit (Point<float> pos) const
    {
        const auto pts = points (env(), totalTime (env()));
        int best = -1; float bd = 12;
        for (int i = (int) pts.size(); --i >= 0;) { const float d = pts[(size_t) i].getDistanceFrom (pos); if (d < bd) { bd = d; best = i; } }
        return best;
    }
    static double niceStep (double T)
    {
        for (double s : { 0.01, 0.025, 0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 5.0 }) if (T / s <= 8) return s;
        return 10.0;
    }
    static String fmtTime (double t) { return t < 1 ? String ((int) std::round (t * 1000)) + " ms" : String (t, 2) + " s"; }

    int drag = -1, hover = -1;
    double dragT = 1;
};

// ------------------------------------------------------------------------------------------------ LFO preview
class LfoView : public Component
{
public:
    std::function<LfoParams&()> lfo;
    std::function<double()> rateHz;
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (tok::surface0); g.fillRoundedRectangle (r, 6);
        g.setColour (col::line); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
        auto a = r.reduced (12, 18);
        auto& p = lfo();
        g.setColour (col::line); g.drawHorizontalLine ((int) a.getCentreY(), a.getX(), a.getRight());
        Path path;
        Random rnd (3); float held = 0;
        const int N = (int) a.getWidth();
        const double delayFrac = 0.0;
        for (int i = 0; i <= N; ++i)
        {
            const float ph = std::fmod ((float) i / N * 2.0f, 1.0f);
            float v;
            switch (p.wave)
            {
                case LfoParams::Triangle: v = 1.0f - 4.0f * std::abs (ph - 0.5f); break;
                case LfoParams::Square:   v = ph < 0.5f ? 1.0f : -1.0f; break;
                case LfoParams::Saw:      v = 2.0f * ph - 1.0f; break;
                case LfoParams::Random:   if (i == 0 || std::fmod ((float) (i - 1) / N * 2.0f, 1.0f) > ph) held = rnd.nextFloat() * 2 - 1; v = held; break;
                default:                  v = std::sin (ph * MathConstants<float>::twoPi); break;
            }
            const float y = a.getCentreY() - v * a.getHeight() * 0.45f;
            if (i == 0) path.startNewSubPath (a.getX(), y); else path.lineTo (a.getX() + (float) i, y);
        }
        ignoreUnused (delayFrac);
        g.setColour (p.on ? col::accent : col::dim); g.strokePath (path, PathStrokeType (2.0f));
        g.setColour (col::dim); g.setFont (zfont (10, true));
        const char* dests[] = { "PITCH", "FILTER", "VOLUME", "PAN" };
        g.drawText (String ("LFO -> ") + dests[jlimit (0, 3, p.dest)] + "   " + String (rateHz(), 2) + " Hz" + (p.on ? String() : "  (OFF)"), getLocalBounds().reduced (8, 4), Justification::topRight);
        g.drawText ("2 cycles", getLocalBounds().reduced (8, 4), Justification::bottomLeft);
    }
};

// ------------------------------------------------------------------------------------------------ the editor
class SamplerEditor : public Component, public FileDragAndDropTarget, private Timer
{
public:
    std::function<void()> onChannelGone;      // the channel was deleted (the window closes itself)
    SamplerEditor (AppState& s, int ch) : st (s), channel (ch)
    {
        addAndMakeVisible (title);
        title.setFont (zfont (16.0f, true)); title.setColour (Label::textColourId, col::accent);
        for (auto* b : { &loadB, &normB, &trimB, &copyB, &pasteB }) addAndMakeVisible (b);
        loadB.setButtonText ("LOAD..."); normB.setButtonText ("NORMALIZE"); trimB.setButtonText ("TRIM SILENCE");
        copyB.setButtonText ("COPY"); pasteB.setButtonText ("PASTE");
        setHelp (loadB, "Load a WAV, AIFF, FLAC, MP3 or OGG file (or drop one on this window)");
        setHelp (normB, "Set the gain so the loudest point of the playing region hits 0 dB");
        setHelp (trimB, "Move the start and end markers past silence at the beginning and end");
        setHelp (copyB, "Copy this page's envelope / LFO settings (paste onto any sampler channel)");
        setHelp (pasteB, "Paste envelope / LFO settings copied from this or another sampler");
        for (auto* t : { &revB, &shotB, &onB, &rtB, &cutB, &invB, &swapB, &declickB }) addAndMakeVisible (t);
        revB.setButtonText ("REVERSE"); shotB.setButtonText ("ONE-SHOT"); onB.setButtonText ("ON"); rtB.setButtonText ("RETRIGGER");
        cutB.setButtonText ("CUT ITSELF"); invB.setButtonText ("POLARITY"); swapB.setButtonText ("SWAP L/R"); declickB.setButtonText ("DECLICK");
        setHelp (shotB, "On: the whole sound plays, note length doesn't matter. Off: the note's end starts the release (same as switching the volume envelope ON, like FL Studio)");
        setHelp (cutB, "A new note stops the previous one (classic 808 behaviour)");
        setHelp (invB, "Flip the polarity (phase) of the sample");
        setHelp (declickB, "Tiny fades at the start, end and when notes are cut, so nothing clicks");
        for (auto* c : { &loopBox, &voiceBox, &filterBox, &waveBox, &syncBox, &destBox }) addAndMakeVisible (c);
        loopBox.addItemList ({ "No loop", "Loop", "Ping-pong loop" }, 1);
        voiceBox.addItemList ({ "Poly", "Mono", "Legato (glide)" }, 1);
        filterBox.addItemList ({ "No filter", "Low-pass", "High-pass", "Band-pass" }, 1);
        waveBox.addItemList ({ "Sine", "Triangle", "Square", "Saw", "Random" }, 1);
        for (auto& d : lfoDivisions()) syncBox.addItem (d.first == "Free" ? String ("Free (Hz)") : "Sync " + d.first, syncBox.getNumItems() + 1);
        destBox.addItemList ({ "-> Pitch", "-> Filter", "-> Volume", "-> Pan" }, 1);
        setHelp (loopBox, "Loop between the two L markers while the note is held");
        setHelp (voiceBox, "Mono / Legato: one note at a time; Legato slides between notes without restarting (use GLIDE)");

        for (auto* t : { &tabVol, &tabPitch, &tabFilt, &tabLfo })
        {
            addAndMakeVisible (t); t->setClickingTogglesState (true); t->setRadioGroupId (771);
            t->setColour (TextButton::buttonOnColourId, col::accent); t->setColour (TextButton::textColourOnId, Colours::white);
            t->onClick = [this] { setTab (tabVol.getToggleState() ? 0 : tabPitch.getToggleState() ? 1 : tabFilt.getToggleState() ? 2 : 3); };
        }
        tabVol.setButtonText ("VOLUME ENVELOPE"); tabPitch.setButtonText ("PITCH ENVELOPE"); tabFilt.setButtonText ("FILTER ENVELOPE"); tabLfo.setButtonText ("LFO");
        tabVol.setToggleState (true, dontSendNotification);

        addAndMakeVisible (wave);
        wave.params = [this] () -> SamplerParams& { return sp(); };
        wave.change = [this] (std::function<void (SamplerParams&)> fn) { apply (fn); };
        wave.onDragStart = [this] { st.checkpoint(); };
        wave.onPreview = [this] { preview(); };
        addAndMakeVisible (graph);
        graph.change = [this] (std::function<void (EnvParams&)> fn) { apply ([this, fn] (SamplerParams& p) { fn (envFor (p, tab)); if (tab == 0) p.setFollowNoteLength (p.volEnv.on); }); switchOnWhenEdited(); refreshValues(); };
        graph.onDragStart = [this] { st.checkpoint(); };
        graph.env = [this] () -> EnvParams& { return envFor (sp(), tab); };
        addChildComponent (lfoView);
        lfoView.lfo = [this] () -> LfoParams& { return sp().lfo; };
        lfoView.rateHz = [this]
        {
            const auto& d = lfoDivisions(); const auto& l = sp().lfo;
            return l.sync > 0 && l.sync < (int) d.size() ? st.project.bpm / 60.0 / d[(size_t) l.sync].second : (double) l.rate;
        };

        // ---- buttons / boxes
        loadB.onClick = [this] { chooseFile(); };
        normB.onClick = [this] { normalize(); };
        trimB.onClick = [this] { trimSilence(); };
        copyB.onClick = [this] { if (tab == 3) lfoClip = sp().lfo, hasLfoClip = true; else envClip = envFor (sp(), tab), hasEnvClip = true; pasteB.setEnabled (true); };
        pasteB.onClick = [this]
        {
            st.checkpoint();
            if (tab == 3 && hasLfoClip) apply ([] (SamplerParams& p) { p.lfo = lfoClip; });
            else if (tab < 3 && hasEnvClip) apply ([this] (SamplerParams& p) { envFor (p, tab) = envClip; });
            refreshAll();
        };
        toggle (revB, [] (SamplerParams& p) -> bool& { return p.reverse; });
        toggle (shotB, [] (SamplerParams& p) -> bool& { return p.oneShot; });
        shotB.onClick = [this] { st.checkpoint(); const bool v = shotB.getToggleState(); apply ([v] (SamplerParams& p) { p.setFollowNoteLength (! v); }); refreshAll(); };
        toggle (cutB, [] (SamplerParams& p) -> bool& { return p.cutItself; });
        toggle (invB, [] (SamplerParams& p) -> bool& { return p.invert; });
        toggle (swapB, [] (SamplerParams& p) -> bool& { return p.swapLR; });
        toggle (declickB, [] (SamplerParams& p) -> bool& { return p.declick; });
        toggle (rtB, [] (SamplerParams& p) -> bool& { return p.lfo.retrigger; });
        onB.onClick = [this] { st.checkpoint(); const bool v = onB.getToggleState(); apply ([this, v] (SamplerParams& p) { if (tab == 3) p.lfo.on = v; else if (tab == 0) p.setFollowNoteLength (v); else envFor (p, tab).on = v; }); refreshAll(); };
        box (loopBox, [] (SamplerParams& p) -> int& { return p.loop; });
        box (voiceBox, [] (SamplerParams& p) -> int& { return p.voiceMode; });
        box (filterBox, [] (SamplerParams& p) -> int& { return p.filterType; });
        box (waveBox, [] (SamplerParams& p) -> int& { return p.lfo.wave; });
        box (syncBox, [] (SamplerParams& p) -> int& { return p.lfo.sync; });
        box (destBox, [] (SamplerParams& p) -> int& { return p.lfo.dest; });

        // ---- the main knobs (two rows)
        auto& c = chan();
        chanKnob ("VOLUME", 0, 1.25f, [] (Channel& cc) -> float& { return cc.volume; });
        chanKnob ("PAN", -1, 1, [] (Channel& cc) -> float& { return cc.pan; }, 0, 0, true);
        mainKnob ("GAIN dB", -24, 24, [] (SamplerParams& p) -> float& { return p.gainDb; }, 0, 0.1f, true);
        mainKnob ("PITCH st", -24, 24, [] (SamplerParams& p) -> float& { return p.pitch; }, 0, 1, true);
        mainKnob ("FINE ct", -100, 100, [] (SamplerParams& p) -> float& { return p.fine; }, 0, 1, true);
        rootKnob = addKnob (mainKnobs, "ROOT", 24, 96, (float) c.rootNote, [this] (float v) { st.edit ([&] (Project& p) { setRoot (p, (int) v); }, true); }, 0, 1, false,
                            [this] { return (float) chan().rootNote; });
        mainKnob ("GLIDE s", 0, 1, [] (SamplerParams& p) -> float& { return p.glide; }, 0.15f);
        mainKnob ("CUTOFF", 20, 20000, [] (SamplerParams& p) -> float& { return p.cutoff; }, 1000);
        mainKnob ("RESO", 0, 1, [] (SamplerParams& p) -> float& { return p.resonance; });
        mainKnob ("KEY TRACK", 0, 1, [] (SamplerParams& p) -> float& { return p.keyTrack; });
        mainKnob ("VEL>VOL", 0, 1, [] (SamplerParams& p) -> float& { return p.velToVolume; });
        mainKnob ("VEL>FILT", 0, 1, [] (SamplerParams& p) -> float& { return p.velToFilter; });
        mainKnob ("VEL>PITCH", -12, 12, [] (SamplerParams& p) -> float& { return p.velToPitch; }, 0, 0.1f, true);
        mainKnob ("WIDTH", 0, 2, [] (SamplerParams& p) -> float& { return p.width; }, 1);
        mainKnob ("BEND st", 0, 24, [] (SamplerParams& p) -> float& { return p.bendRange; }, 0, 1);
        intKnob ("VOICES", 1, 64, [] (SamplerParams& p) -> int& { return p.maxVoices; });
        intKnob ("CHOKE GRP", 0, 16, [] (SamplerParams& p) -> int& { return p.chokeGroup; });
        mainKnob ("LOOP XFADE", 0, 0.5f, [] (SamplerParams& p) -> float& { return p.crossfade; });
        setHelp (*mainKnobs[16]->k, "Choke group: channels with the same number cut each other off (e.g. closed hat stops open hat). 0 = off");
        setHelp (*mainKnobs[6]->k, "Glide time for Mono / Legato (and slide notes): how long it takes to slide an octave");

        setTab (0);
        setWantsKeyboardFocus (false);
        setSize (900, 640);
        loadSampleForDisplay();
        refreshAll();
        startTimerHz (12);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (col::bg);
        ColourGradient gr (tok::surface3, 0, 0, col::bg, 0, 60, false); g.setGradientFill (gr); g.fillRect (0, 0, getWidth(), 60);
        g.setColour (col::dim); g.setFont (zfont (11.5f));
        g.drawText (File (chan().samplePath).getFileName() + infoText, 14, 40, getWidth() - 28, 16, Justification::centredLeft);
        if (dropping) { g.setColour (col::accent); g.drawRect (getLocalBounds(), 3); }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 8);
        auto top = r.removeFromTop (30);
        title.setBounds (top.removeFromLeft (170));
        for (auto* b : std::initializer_list<Component*> { &loadB, &revB, &shotB, &normB, &trimB })
        { b->setBounds (top.removeFromLeft (b == &trimB ? 104 : (b == &normB ? 92 : 80))); top.removeFromLeft (4); }
        loopBox.setBounds (top.removeFromLeft (118)); top.removeFromLeft (4);
        voiceBox.setBounds (top.removeFromLeft (118));
        r.removeFromTop (22);
        wave.setBounds (r.removeFromTop (112));
        r.removeFromTop (4);
        auto opts = r.removeFromTop (24);
        for (auto* b : std::initializer_list<Component*> { &cutB, &invB, &swapB, &declickB }) { b->setBounds (opts.removeFromLeft (100)); opts.removeFromLeft (4); }
        filterBox.setBounds (opts.removeFromRight (120));
        r.removeFromTop (6);
        auto tabs = r.removeFromTop (26);
        for (auto* t : { &tabVol, &tabPitch, &tabFilt, &tabLfo }) { t->setBounds (tabs.removeFromLeft (t == &tabLfo ? 70 : 140)); tabs.removeFromLeft (3); }
        pasteB.setBounds (tabs.removeFromRight (62)); tabs.removeFromRight (4);
        copyB.setBounds (tabs.removeFromRight (56)); tabs.removeFromRight (8);
        onB.setBounds (tabs.removeFromRight (52));
        r.removeFromTop (4);
        auto graphRow = r.removeFromTop (132);
        graph.setBounds (graphRow); lfoView.setBounds (graphRow);
        r.removeFromTop (4);
        auto tabRow = r.removeFromTop (80);
        if (tab == 3)
        {
            auto bx = tabRow.removeFromLeft (150);
            waveBox.setBounds (bx.removeFromTop (24)); bx.removeFromTop (3);
            syncBox.setBounds (bx.removeFromTop (24)); bx.removeFromTop (3);
            destBox.setBounds (bx.removeFromTop (24));
            tabRow.removeFromLeft (8);
            rtB.setBounds (tabRow.removeFromRight (110).withSizeKeepingCentre (110, 24));
        }
        layoutKnobs (tabKnobs, tabRow, 10);
        r.removeFromTop (4);
        auto row1 = r.removeFromTop (r.getHeight() / 2), row2 = r;
        const int half = (mainKnobs.size() + 1) / 2;
        layoutKnobs (mainKnobs, row1, 9, 0, half);
        layoutKnobs (mainKnobs, row2, 9, half, mainKnobs.size());
    }

    // drop audio files straight onto the editor
    bool isInterestedInFileDrag (const StringArray& files) override { return files.size() == 1 && isAudio (File (files[0])); }
    void fileDragEnter (const StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const StringArray&) override { dropping = false; repaint(); }
    void filesDropped (const StringArray& files, int, int) override { dropping = false; setSampleFile (File (files[0])); }

private:
    struct KnobCell { MiniKnob* k; Label* name; Label* value; std::function<float()> get; };
    // a project can have no channels at all (Empty template): hand out a spare one until this window closes
    Channel& chan() { if (st.project.channels.empty()) { static Channel none; return none; } return st.project.channels[(size_t) jlimit (0, (int) st.project.channels.size() - 1, channel)]; }
    SamplerParams& sp() { return chan().sampler; }
    static EnvParams& envFor (SamplerParams& p, int t) { return t == 1 ? p.pitchEnv : t == 2 ? p.filterEnv : p.volEnv; }
    static bool isAudio (const File& f) { return f.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"); }

    void apply (std::function<void (SamplerParams&)> fn)
    {
        if (! isPositiveAndBelow (channel, (int) st.project.channels.size())) return;
        st.edit ([&] (Project& p) { fn (p.channels[(size_t) channel].sampler); });
        st.engine.updateSynthParams (channel);
        wave.repaint(); graph.repaint(); lfoView.repaint();
    }
    void setRoot (Project& p, int v)
    {
        auto& cc = p.channels[(size_t) channel];
        cc.rootNote = v;
    }
    void preview() { st.engine.previewNote (channel, chan().rootNote, 0.9f, sp().oneShot ? 4.0 : 0.6); }

    MiniKnob* addKnob (OwnedArray<KnobCell>& into, const String& name, float lo, float hi, float v, std::function<void (float)> fn,
                       float skewCentre, float interval, bool bip, std::function<float()> get)
    {
        auto* k = new MiniKnob (bip || (lo < 0 && hi > 0));
        k->setRange (lo, hi, interval);
        if (skewCentre > lo && skewCentre < hi) k->setSkewFactorFromMidPoint (skewCentre);
        k->setValue (v, dontSendNotification);
        k->onValueChange = [k, fn] { fn ((float) k->getValue()); };
        k->onDragStart = [this] { st.checkpoint(); };
        addAndMakeVisible (k);
        auto* l = new Label ({}, name); l->setJustificationType (Justification::centred); l->setFont (zfont (10.5f, true)); l->setColour (Label::textColourId, col::dim); addAndMakeVisible (l);
        auto* vl = new Label(); vl->setJustificationType (Justification::centred); vl->setFont (zfont (10.5f)); addAndMakeVisible (vl);
        vl->setEditable (false, true);
        vl->onTextChange = [k, vl] { k->setValue (vl->getText().retainCharacters ("-0123456789.").getDoubleValue(), sendNotificationSync); };
        setHelp (*vl, "Double-click to type an exact value");
        owned.add (k); ownedLabels.add (l); ownedLabels.add (vl);
        into.add (new KnobCell { k, l, vl, get });
        return k;
    }
    void mainKnob (const String& name, float lo, float hi, std::function<float& (SamplerParams&)> ref, float skew = 0, float interval = 0, bool bip = false)
    {
        addKnob (mainKnobs, name, lo, hi, ref (sp()), [this, ref] (float v) { apply ([&] (SamplerParams& p) { ref (p) = v; }); }, skew, interval, bip,
                 [this, ref] { return ref (sp()); });
    }
    void intKnob (const String& name, int lo, int hi, std::function<int& (SamplerParams&)> ref)
    {
        addKnob (mainKnobs, name, (float) lo, (float) hi, (float) ref (sp()), [this, ref] (float v) { apply ([&] (SamplerParams& p) { ref (p) = (int) v; }); }, 0, 1, false,
                 [this, ref] { return (float) ref (sp()); });
    }
    void chanKnob (const String& name, float lo, float hi, std::function<float& (Channel&)> ref, float skew = 0, float interval = 0, bool bip = false)
    {
        addKnob (mainKnobs, name, lo, hi, ref (chan()), [this, ref] (float v) { st.edit ([&] (Project& p) { ref (p.channels[(size_t) channel]) = v; }); }, skew, interval, bip,
                 [this, ref] { return ref (chan()); });
    }
    void toggle (ToggleButton& b, std::function<bool& (SamplerParams&)> ref)
    {
        b.onClick = [this, &b, ref] { st.checkpoint(); const bool v = b.getToggleState(); apply ([&] (SamplerParams& p) { ref (p) = v; }); };
        toggles.push_back ({ &b, ref });
    }
    void box (ComboBox& c, std::function<int& (SamplerParams&)> ref)
    {
        c.onChange = [this, &c, ref] { st.checkpoint(); const int v = c.getSelectedId() - 1; apply ([&] (SamplerParams& p) { ref (p) = v; }); if (&c == &loopBox) wave.repaint(); };
        boxes.push_back ({ &c, ref });
    }

    void setTab (int t)
    {
        tab = t;
        for (auto* cell : tabKnobs) { removeChildComponent (cell->k); removeChildComponent (cell->name); removeChildComponent (cell->value); }
        tabKnobs.clear();
        graph.setVisible (t < 3); lfoView.setVisible (t == 3);
        for (auto* c : std::initializer_list<Component*> { &waveBox, &syncBox, &destBox, &rtB }) c->setVisible (t == 3);
        if (t < 3)
        {
            graph.unitLabel = t == 0 ? "VOLUME (on = stops where the note stops)" : t == 1 ? "PITCH (amount in semitones)" : "FILTER CUTOFF (amount in octaves)";
            envKnob ("DELAY", 0, 2, [] (EnvParams& e) -> float& { return e.delay; }, 0.2f);
            envKnob ("ATTACK", 0, 5, [] (EnvParams& e) -> float& { return e.attack; }, 0.2f);
            envKnob ("HOLD", 0, 10, [] (EnvParams& e) -> float& { return e.hold; }, 0.4f);
            envKnob ("DECAY", 0, 10, [] (EnvParams& e) -> float& { return e.decay; }, 0.5f);
            envKnob ("SUSTAIN", 0, 1, [] (EnvParams& e) -> float& { return e.sustain; });
            envKnob ("RELEASE", 0, 10, [] (EnvParams& e) -> float& { return e.release; }, 0.5f);
            if (t == 0) envKnob ("DEPTH", 0, 1, [] (EnvParams& e) -> float& { return e.amount; });
            else if (t == 1) envKnob ("AMOUNT st", -48, 48, [] (EnvParams& e) -> float& { return e.amount; }, 0, 0.1f, true);
            else envKnob ("AMOUNT oct", -8, 8, [] (EnvParams& e) -> float& { return e.amount; }, 0, 0.05f, true);
            envKnob ("A CURVE", -1, 1, [] (EnvParams& e) -> float& { return e.attackCurve; }, 0, 0, true);
            envKnob ("D CURVE", -1, 1, [] (EnvParams& e) -> float& { return e.decayCurve; }, 0, 0, true);
            envKnob ("R CURVE", -1, 1, [] (EnvParams& e) -> float& { return e.releaseCurve; }, 0, 0, true);
            setHelp (graph, "Drag the points to shape the envelope (Shift = fine). Double-click to switch it on / off");
        }
        else
        {
            lfoKnob ("RATE Hz", 0.05f, 30, [] (LfoParams& l) -> float& { return l.rate; }, 4);
            lfoKnob ("AMOUNT", 0, 1, [] (LfoParams& l) -> float& { return l.amount; });
            lfoKnob ("DELAY s", 0, 4, [] (LfoParams& l) -> float& { return l.delay; }, 0.5f);
            lfoKnob ("FADE IN s", 0, 4, [] (LfoParams& l) -> float& { return l.fade; }, 0.5f);
        }
        refreshAll();
        resized();
    }
    // shaping an envelope that is switched off would do nothing, so editing it switches it on (and says so)
    void switchOnWhenEdited()
    {
        if (tab > 2 || envFor (sp(), tab).on) return;
        apply ([this] (SamplerParams& p) { if (tab == 0) p.setFollowNoteLength (true); else envFor (p, tab).on = true; });
        refreshAll();
        if (st.notify) st.notify (tab == 0 ? "Volume envelope switched on: the sound now stops where the note stops (like FL Studio)." : "Envelope switched on.");
    }
    void envKnob (const String& name, float lo, float hi, std::function<float& (EnvParams&)> ref, float skew = 0, float interval = 0, bool bip = false)
    {
        const int t = tab;
        addKnob (tabKnobs, name, lo, hi, ref (envFor (sp(), t)), [this, ref, t] (float v) { apply ([&] (SamplerParams& p) { ref (envFor (p, t)) = v; }); switchOnWhenEdited(); }, skew, interval, bip,
                 [this, ref, t] { return ref (envFor (sp(), t)); });
    }
    void lfoKnob (const String& name, float lo, float hi, std::function<float& (LfoParams&)> ref, float skew = 0)
    {
        addKnob (tabKnobs, name, lo, hi, ref (sp().lfo), [this, ref] (float v) { apply ([&] (SamplerParams& p) { ref (p.lfo) = v; }); }, skew, 0, false,
                 [this, ref] { return ref (sp().lfo); });
    }
    void layoutKnobs (OwnedArray<KnobCell>& cells, Rectangle<int> area, int perRow, int from = 0, int to = -1)
    {
        if (to < 0) to = cells.size();
        const int cw = area.getWidth() / jmax (1, perRow);
        for (int i = from; i < to; ++i)
        {
            Rectangle<int> cell (area.getX() + (i - from) * cw, area.getY(), cw, area.getHeight());
            cells[i]->name->setBounds (cell.removeFromTop (14));
            cells[i]->value->setBounds (cell.removeFromBottom (14));
            cells[i]->k->setBounds (cell.withSizeKeepingCentre (jmin (46, cell.getHeight()), jmin (46, cell.getHeight())));
        }
    }

    void refreshValues()
    {
        for (auto* arr : { &mainKnobs, &tabKnobs })
            for (auto* c : *arr)
            {
                const float v = c->get();
                if (! c->k->isMouseButtonDown() && std::abs (c->k->getValue() - v) > 1e-6) c->k->setValue (v, dontSendNotification);
                const double a = std::abs (v);
                String txt;
                if (c->k == rootKnob) txt = MidiMessage::getMidiNoteName (roundToInt (v), true, true, 4);
                else if (c->k->getInterval() == 1.0) txt = String (roundToInt (v));
                if (txt.isNotEmpty()) { if (! c->value->isBeingEdited()) c->value->setText (txt, dontSendNotification); continue; }
                if (! c->value->isBeingEdited()) c->value->setText (a >= 1000 ? String ((int) v) : (a >= 100 ? String (v, 0) : String (v, a < 1 ? 3 : 2)), dontSendNotification);
            }
    }
    void refreshAll()
    {
        auto& p = sp();
        title.setText (chan().name.toUpperCase(), dontSendNotification);
        for (auto& t : toggles) t.first->setToggleState (t.second (p), dontSendNotification);
        for (auto& b : boxes) b.first->setSelectedId (b.second (p) + 1, dontSendNotification);
        if (tab == 3 && tabKnobs.size() > 0) { const bool free = p.lfo.sync == 0; tabKnobs[0]->k->setEnabled (free); tabKnobs[0]->k->setAlpha (free ? 1.0f : 0.35f); }
        onB.setToggleState (tab == 3 ? p.lfo.on : envFor (p, tab).on, dontSendNotification);
        pasteB.setEnabled (tab == 3 ? hasLfoClip : hasEnvClip);
        refreshValues();
        wave.repaint(); graph.repaint(); lfoView.repaint();
    }
    void timerCallback() override
    {
        // follow undo / collaborators / channel changes
        if (! isPositiveAndBelow (channel, (int) st.project.channels.size()) || chan().type != InstType::Sampler)
        {
            if (auto* cb = findParentComponentOfClass<CallOutBox>()) cb->dismiss();
            else if (onChannelGone) { stopTimer(); MessageManager::callAsync (onChannelGone); }
            return;
        }
        if (chan().samplePath != shownPath) loadSampleForDisplay();
        refreshAll();
    }

    void chooseFile()
    {
        chooser = std::make_unique<FileChooser> ("Choose a sound", File (chan().samplePath).existsAsFile() ? File (chan().samplePath).getParentDirectory() : Packs::root(),
                                                 "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            if (fc.getResult().existsAsFile()) setSampleFile (fc.getResult());
        });
    }
    void setSampleFile (const File& f)
    {
        if (! isAudio (f)) return;
        st.checkpoint();
        st.edit ([&] (Project& p)
        {
            auto& cc = p.channels[(size_t) channel];
            cc.samplePath = f.getFullPathName(); cc.name = f.getFileNameWithoutExtension();
            cc.sampler.start = 0; cc.sampler.end = 1; cc.sampler.loopStart = 0; cc.sampler.loopEnd = 1;
        }, true);
        loadSampleForDisplay();
        preview();
    }
    void loadSampleForDisplay()
    {
        shownPath = chan().samplePath;
        std::shared_ptr<AudioBuffer<float>> b; double rate = 44100;
        Engine::loadSample (shownPath, b, rate);
        display = b; displayRate = rate;
        wave.setSample (b);
        infoText = b != nullptr ? "   |   " + String (b->getNumSamples() / rate, 2) + " s, " + String ((int) rate) + " Hz" : String();
        repaint();
    }
    void normalize()
    {
        if (display == nullptr) return;
        const auto& p = sp();
        const int len = display->getNumSamples();
        const int a = (int) (p.start * (len - 1)), b = jmax (a + 1, (int) (p.end * (len - 1)));
        float pk = 0; for (int c = 0; c < display->getNumChannels(); ++c) pk = jmax (pk, display->getMagnitude (c, a, b - a));
        if (pk < 1.0e-5f) return;
        st.checkpoint();
        const float db = jlimit (-24.0f, 24.0f, -Decibels::gainToDecibels (pk));
        apply ([db] (SamplerParams& sp2) { sp2.gainDb = db; });
        if (st.notify) st.notify ("Normalized: gain set to " + String (db, 1) + " dB so the peak hits 0 dB.");
    }
    void trimSilence()
    {
        if (display == nullptr) return;
        const int len = display->getNumSamples(), chs = display->getNumChannels();
        const float thr = Decibels::decibelsToGain (-60.0f);
        auto loud = [&] (int i) { for (int c = 0; c < chs; ++c) if (std::abs (display->getSample (c, i)) > thr) return true; return false; };
        int a = 0; while (a < len - 1 && ! loud (a)) ++a;
        int b = len - 1; while (b > a && ! loud (b)) --b;
        if (b <= a) return;
        st.checkpoint();
        const float fa = (float) jmax (0, a - (int) (displayRate * 0.001)) / (float) (len - 1), fb = (float) jmin (len - 1, b + (int) (displayRate * 0.005)) / (float) (len - 1);
        apply ([fa, fb] (SamplerParams& sp2) { sp2.start = fa; sp2.end = jmax (fa + 0.001f, fb); });
        if (st.notify) st.notify ("Trimmed " + String (roundToInt (a / displayRate * 1000.0)) + " ms of silence at the start and " + String (roundToInt ((len - 1 - b) / displayRate * 1000.0)) + " ms at the end.");
    }

    AppState& st; int channel;
    Label title;
    TextButton loadB, normB, trimB, copyB, pasteB;
    ToggleButton revB, shotB, onB, rtB, cutB, invB, swapB, declickB;
    TextButton tabVol, tabPitch, tabFilt, tabLfo;
    ComboBox loopBox, voiceBox, filterBox, waveBox, syncBox, destBox;
    SampleWaveView wave;
    EnvelopeGraph graph;
    LfoView lfoView;
    OwnedArray<KnobCell> mainKnobs, tabKnobs;
    OwnedArray<MiniKnob> owned;
    OwnedArray<Label> ownedLabels;
    MiniKnob* rootKnob = nullptr;
    std::vector<std::pair<ToggleButton*, std::function<bool& (SamplerParams&)>>> toggles;
    std::vector<std::pair<ComboBox*, std::function<int& (SamplerParams&)>>> boxes;
    std::unique_ptr<FileChooser> chooser;
    std::shared_ptr<AudioBuffer<float>> display; double displayRate = 44100;
    String shownPath, infoText;
    int tab = 0;
    bool dropping = false;
    inline static EnvParams envClip; inline static bool hasEnvClip = false;
    inline static LfoParams lfoClip; inline static bool hasLfoClip = false;
};

} // namespace zs
