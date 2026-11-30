// Zone Studios - Playlist: the arrangement with pattern, audio and automation clips
#pragma once
#include "AppState.h"
#include "TypingKeyboard.h"
#include "Takes.h"
#include "Art.h"

namespace zs
{

// cached waveform peaks for audio assets
struct PeakCache
{
    const std::vector<float>& get (const AudioAsset& a)
    {
        auto& v = cache[&a];
        if (v.empty() && a.buffer.getNumSamples() > 0)
        {
            const int n = a.buffer.getNumSamples(), blocks = jmax (1, n / 256);
            v.resize ((size_t) blocks);
            for (int b = 0; b < blocks; ++b)
            {
                float m = 0;
                for (int c = 0; c < a.buffer.getNumChannels(); ++c)
                    m = jmax (m, a.buffer.getMagnitude (c, b * 256, jmin (256, n - b * 256)));
                v[(size_t) b] = m;
            }
        }
        return v;
    }
    std::map<const AudioAsset*, std::vector<float>> cache;
};

class PlaylistView : public Component, public FileDragAndDropTarget, public DragAndDropTarget, private ChangeListener, private Timer, private ScrollBar::Listener
{
public:
    enum Tool { Draw = 0, SelectT, SliceT, MuteT, DeleteT };
    std::function<void (int)> onOpenPattern;                 // double-click a pattern clip
    std::function<void (const File&, int, double)> onImportAudio;
    std::function<void()> onStateChanged;
    std::function<void (int)> onEditAudio;

    std::vector<float>* liveTake = nullptr; int liveTrack = 0; double liveStart = 0;

    explicit PlaylistView (AppState& s) : st (s)
    {
        setComponentID ("arrangeGrid");
        for (auto* b : { &drawB, &selB, &sliceB, &muteB, &delB }) { addAndMakeVisible (b); b->setClickingTogglesState (false); }
        drawB.onClick = [this] { setTool (Draw); }; selB.onClick = [this] { setTool (SelectT); }; sliceB.onClick = [this] { setTool (SliceT); };
        muteB.onClick = [this] { setTool (MuteT); }; delB.onClick = [this] { setTool (DeleteT); };
        addAndMakeVisible (snap);
        snap.addItemList ({ "Line (auto)", "Bar", "Beat", "1/2 Beat", "Step", "None" }, 1);
        snap.setSelectedId (1, dontSendNotification);
        setHelp (snap, "Snap: where clips land when you place or move them");
        addAndMakeVisible (zoomIn); addAndMakeVisible (zoomOut);
        zoomIn.onClick = [this] { setZoom (pxPerStep * 1.4f); }; zoomOut.onClick = [this] { setZoom (pxPerStep / 1.4f); };
        addAndMakeVisible (hbar); addAndMakeVisible (vbar);
        hbar.addListener (this); vbar.addListener (this);
        hbar.setAutoHide (false); vbar.setAutoHide (false);
        setTool (Draw);
        setWantsKeyboardFocus (true);
        st.addChangeListener (this);
        startTimerHz (30);
    }
    ~PlaylistView() override { st.removeChangeListener (this); }

    // brush = what a click in empty space places
    struct Brush { Clip::Kind kind = Clip::PatternClip; int index = 0; Clip automation; };
    Brush brush;
    String brushName() const
    {
        if (brush.kind == Clip::PatternClip) return isPositiveAndBelow (st.engine.currentPattern.load(), (int) st.project.patterns.size()) ? st.project.patterns[(size_t) st.engine.currentPattern.load()].name : String();
        if (brush.kind == Clip::AudioClip) return isPositiveAndBelow (brush.index, (int) st.project.assets.size()) ? st.project.assets[(size_t) brush.index]->name : String ("Audio");
        return brush.automation.name;
    }

    void setTool (Tool t)
    {
        tool = t;
        IconButton* bs[] = { &drawB, &selB, &sliceB, &muteB, &delB };
        for (int i = 0; i < 5; ++i) bs[i]->setToggleState (i == (int) t, dontSendNotification);
        setMouseCursor (t == Draw ? MouseCursor::NormalCursor : (t == SliceT ? MouseCursor::IBeamCursor : MouseCursor::CrosshairCursor));
    }

    // ------------------------------------------------------------ painting
    void paint (Graphics& g) override
    {
        auto full = getLocalBounds();
        // toolbar strip
        auto tb = full.removeFromTop (toolH);
        ColourGradient tg (tok::surface3, 0, 0, tok::surface1, 0, (float) toolH, false);
        g.setGradientFill (tg); g.fillRect (tb);
        g.setColour (col::text); g.setFont (zfont (13.0f, true));
        g.drawText ("Playlist - Arrangement", toolTextX, 0, 200, toolH, Justification::centredLeft);
        g.setColour (col::accent); g.setFont (zfont (13.0f));
        g.drawText (">  " + brushName(), toolTextX + 168, 0, 260, toolH, Justification::centredLeft);
        g.setColour (tok::border); g.drawHorizontalLine (toolH - 1, 0, (float) getWidth());

        const auto gridArea = gridBounds();
        // ruler
        auto ruler = Rectangle<int> (gridArea.getX(), toolH, gridArea.getWidth(), rulerH);
        g.setColour (tok::surface1); g.fillRect (ruler);
        g.setColour (tok::surface1); g.fillRect (0, toolH, headerW, rulerH);
        // loop region
        if (st.engine.loopEnd > st.engine.loopStart)
        {
            const float a = stepToX (st.engine.loopStart), b = stepToX (st.engine.loopEnd);
            g.setColour (col::accent.withAlpha (0.25f)); g.fillRect (a, (float) toolH, b - a, (float) rulerH);
            g.setColour (col::accent); g.drawLine (a, (float) toolH, a, (float) (toolH + rulerH), 2); g.drawLine (b, (float) toolH, b, (float) (toolH + rulerH), 2);
        }
        if (st.engine.punchOut > st.engine.punchIn)
        {
            const float a = stepToX (st.engine.punchIn), b = stepToX (st.engine.punchOut);
            g.setColour (col::ember.withAlpha (0.22f)); g.fillRect (a, (float) toolH + rulerH - 6, b - a, 6.0f);
            g.setColour (col::ember); g.fillRect (a, (float) toolH + rulerH - 6, 2.0f, 6.0f); g.fillRect (b - 2, (float) toolH + rulerH - 6, 2.0f, 6.0f);
            g.setFont (zfont (9.5f, true)); g.drawText ("PUNCH", (int) a + 3, toolH + rulerH - 16, 50, 10, Justification::centredLeft);
        }
        for (auto& mk : st.project.markers)
        {
            const float x = stepToX (mk.pos);
            if (x < headerW || x > getWidth()) continue;
            Path flag; flag.addTriangle (x, (float) toolH, x + 9, (float) toolH + 5, x, (float) toolH + 10);
            g.setColour (col::ember); g.fillPath (flag); g.drawVerticalLine ((int) x, (float) toolH, (float) getHeight() - sbH);
            g.setFont (zfont (11.0f, true)); g.drawText (mk.name, (int) x + 11, toolH, 120, 12, Justification::centredLeft);
        }
        const int barEvery = pxPerStep * 16 < 40 ? 4 : (pxPerStep * 16 < 80 ? 2 : 1);
        for (int bar = (int) (scrollX / 16); ; ++bar)
        {
            const float x = stepToX (bar * 16.0);
            if (x > getWidth()) break;
            if (bar % barEvery != 0) continue;
            g.setColour (col::dim);
            fastText (g, String (bar + 1), { (int) x + 3, toolH + 2, 40, rulerH - 4 }, 11.5f, true);
            g.setColour (col::line); g.drawVerticalLine ((int) x, (float) toolH + rulerH * 0.55f, (float) (toolH + rulerH));
        }

        // grid
        g.saveState();
        g.reduceClipRegion (gridArea);
        g.setColour (Colours::black.withAlpha (0.45f)); g.fillRect (gridArea);
        for (int t = firstVisibleTrack(); t < kNumPlaylistTracks; ++t)
        {
            const auto row = trackRect (t);
            if (row.getY() > getHeight()) break;
            if (t % 2) { g.setColour (Colours::white.withAlpha (0.018f)); g.fillRect (row.withX (gridArea.getX()).withWidth (gridArea.getWidth())); }
            g.setColour (tok::surface3); g.drawHorizontalLine (row.getBottom() - 1, (float) gridArea.getX(), (float) gridArea.getRight());
        }
        const double stepLines = pxPerStep >= 10 ? 1 : (pxPerStep >= 3 ? 4 : 16);
        for (double s = std::floor (scrollX / stepLines) * stepLines; ; s += stepLines)
        {
            const float x = stepToX (s);
            if (x > gridArea.getRight()) break;
            const bool isBar = std::fmod (s, 16.0) == 0, isBeat = std::fmod (s, 4.0) == 0;
            g.setColour (isBar ? tok::borderStrong : (isBeat ? tok::surface3 : tok::surface2));
            g.drawVerticalLine ((int) x, (float) gridArea.getY(), (float) gridArea.getBottom());
        }
        // clips
        for (int i = 0; i < (int) st.project.clips.size(); ++i) if (! hiddenTake (i)) paintClip (g, st.project.clips[(size_t) i], selected.count (i) > 0);
        // live recording preview
        if (liveTake != nullptr && liveTrack >= 0 && ! liveTake->empty())
        {
            const double secs = liveTake->size() / st.engine.getSampleRate();
            const double steps = secs * st.project.bpm / 60.0 * kStepsPerBeat;
            auto r = Rectangle<float> (stepToX (liveStart), (float) trackRect (liveTrack).getY() + 1, (float) (steps * pxPerStep), (float) trackRect (liveTrack).getHeight() - 2);
            g.setColour (col::ember.withAlpha (0.35f)); g.fillRoundedRectangle (r, 3);
            g.setColour (col::ember); g.drawRoundedRectangle (r, 3, 1.2f);
            g.setFont (zfont (11.0f, true)); g.drawText ("RECORDING...", r.reduced (4, 2).toNearestInt(), Justification::topLeft);
        }
        // selection box
        if (! boxSel.isEmpty()) { g.setColour (col::accent.withAlpha (0.15f)); g.fillRect (boxSel); g.setColour (col::accent); g.drawRect (boxSel, 1); }
        g.restoreState();

        // playhead
        if (st.engine.songMode || st.engine.playing)
        {
            const float x = stepToX (st.engine.position.load());
            if (x >= gridArea.getX())
            {
                g.setColour (col::accent.withAlpha (0.25f)); g.fillRect (x - 3, (float) toolH, 6.0f, (float) (getHeight() - toolH - sbH));
                g.setColour (col::accent); g.drawLine (x, (float) toolH, x, (float) (getHeight() - sbH), 2.0f);
                Path tri; tri.addTriangle (x - 6, (float) toolH + 2, x + 6, (float) toolH + 2, x, (float) toolH + 12); g.fillPath (tri);
            }
        }
        paintHeaders (g);
    }

    void paintHeaders (Graphics& g)
    {
        g.saveState();
        g.reduceClipRegion (0, toolH + rulerH, headerW, getHeight() - toolH - rulerH - sbH);
        g.setColour (tok::surface0); g.fillRect (0, toolH + rulerH, headerW, getHeight());
        const int armed = st.engine.armedTrack.load();
        for (int t = firstVisibleTrack(); t < kNumPlaylistTracks; ++t)
        {
            auto row = trackRect (t).withX (0).withWidth (headerW).reduced (3, 2);
            if (row.getY() > getHeight()) break;
            auto& tr = st.project.tracks[(size_t) t];
            const Colour c = tr.colour.getARGB() != 0 ? tr.colour : trackAutoColour (t);
            auto rf = row.toFloat();
            if (tok::anaconda)
            {
                ColourGradient gr (c.withMultipliedBrightness (t == hoverHeader ? 0.75f : 0.55f), rf.getX(), rf.getY(), Colour (0xff160406), rf.getRight(), rf.getBottom(), false);
                g.setGradientFill (gr); g.fillRoundedRectangle (rf, 4);
                g.saveState(); Path rp; rp.addRoundedRectangle (rf, 4); g.reduceClipRegion (rp);
                art::tiledFill (g, 1, 0.35f); g.fillRect (rf);
                g.restoreState();
                g.setColour (Colours::black.withAlpha (0.6f)); g.drawRoundedRectangle (rf, 4, 1);
                g.setColour (c.brighter (0.4f)); g.fillRect (rf.getX() + 1, rf.getY() + 3, 3.0f, rf.getHeight() - 6);
            }
            else if (tok::coil)
            {
                auto shape = coil::leaf (rf, 14.0f); g.setColour (t == hoverHeader ? tok::surface3 : tok::surface2); g.fillPath (shape);
                Graphics::ScopedSaveState ss (g); g.reduceClipRegion (shape);
                ColourGradient cg (c.withAlpha (0.45f), rf.getX(), 0, c.withAlpha (0.0f), rf.getX() + rf.getWidth() * 0.55f, 0, false); g.setGradientFill (cg); g.fillRect (rf);
                g.setColour (c); for (float y = rf.getY() - 4; y < rf.getBottom(); y += 8) g.fillPath (coil::scale ({ rf.getX() - 1, y, 7, 10 }));
            }
            else
            {
                g.setColour (t == hoverHeader ? tok::surface3 : tok::surface2); g.fillRoundedRectangle (rf, tok::radiusSm);
                g.setColour (tok::border); g.drawRoundedRectangle (rf.reduced (0.5f), tok::radiusSm, 1);
                g.setColour (c); g.fillRoundedRectangle (rf.getX() + 1, rf.getY() + 4, 3.0f, rf.getHeight() - 8, 1.5f);
            }
            // name
            g.setColour (tr.mute ? col::dim : col::text);
            fastText (g, tr.name, (tok::coil ? row.withTrimmedLeft (4).translated (0, 2) : row).reduced (10, 0).withTrimmedRight (30), std::round (jmin (14.0f, rf.getHeight() * 0.36f) * 2) / 2, true, Justification::topLeft);
            // mute LED + rec dot
            const auto led = Rectangle<float> (rf.getRight() - 16, rf.getBottom() - 16, 10, 10);
            const bool silent = ! st.project.trackPlays (t);
            g.setColour (tr.mute ? tok::border : (silent ? tok::borderStrong : tok::good)); g.fillEllipse (led);
            g.setColour (tr.solo ? col::good : Colours::black); g.drawEllipse (led, tr.solo ? 2.0f : 1.0f);
            const int ins = tr.insert;
            const auto rec = Rectangle<float> (rf.getRight() - 16, rf.getY() + 5, 10, 10);
            g.setColour (armed > 0 && armed == ins ? col::ember : tok::border); g.fillEllipse (rec);
            if (rf.getHeight() > 34) { g.setColour (col::dim); fastText (g, ins > 0 ? "Insert " + String (ins) : "Master", row.reduced (10, 3), 10.0f, false, Justification::bottomLeft); }
        }
        g.restoreState();
        g.setColour (tok::border); g.drawVerticalLine (headerW - 1, (float) toolH, (float) getHeight());
    }

    void paintClip (Graphics& g, const Clip& c, bool isSel)
    {
        const auto r = clipRect (c);
        if (r.getRight() < headerW || r.getX() > getWidth() || r.getBottom() < toolH + rulerH || r.getY() > getHeight()) return;
        Colour base = c.colour.getARGB() != 0 ? c.colour : (tok::anaconda ? (c.kind == Clip::AudioClip ? Colour (0xffc0302a) : (c.kind == Clip::AutomationClip ? Colour (0xff9a1830) : Colour (0xffb3122b)))
                                                               : (c.kind == Clip::AudioClip ? Colour (0xff3fb5c4) : (c.kind == Clip::AutomationClip ? Colour (0xff9d7bff) : Colour (0xffe5484d))));
        if (c.kind == Clip::PatternClip && isPositiveAndBelow (c.pattern, (int) st.project.patterns.size()) && c.colour.getARGB() == 0) base = st.project.patterns[(size_t) c.pattern].colour;
        const float alpha = c.muted ? 0.35f : 1.0f;
        auto body = r;
        auto head = body.removeFromTop (jmin (15.0f, r.getHeight() * 0.35f));
        if (tok::coil)
        {
            // one soft body lit from the left by its colour, with a tab for the name, instead of a header strip
            auto shape = coil::leaf (r.reduced (0.5f), 9.0f); g.setColour (tok::surface1.withAlpha (0.94f * alpha)); g.fillPath (shape);
            ColourGradient bg (base.withAlpha (0.46f * alpha), r.getX(), r.getY(), base.withAlpha (0.16f * alpha), r.getRight(), r.getBottom(), false); g.setGradientFill (bg); g.fillPath (shape);
            auto tabR = head.withWidth (jmin (head.getWidth(), head.getHeight() + 14 + GlyphArrangement::getStringWidth (tok::font (11.0f, true), clipName (c)))).reduced (0.5f); g.setColour (base.withAlpha (alpha)); g.fillPath (coil::leaf (tabR, 9.0f));
            g.setColour (base.brighter (0.3f).withAlpha ((isSel ? 1.0f : 0.75f) * alpha)); g.strokePath (shape, PathStrokeType (isSel ? 2.0f : 1.0f));
        }
        else
        {
            g.setColour (base.withMultipliedBrightness (0.22f).withAlpha (0.9f * alpha)); g.fillRect (r);
            ColourGradient hg (base.withAlpha (alpha), 0, head.getY(), base.darker (0.5f).withAlpha (alpha), 0, head.getBottom(), false);
            g.setGradientFill (hg); g.fillRect (head);
        }
        // header icon + name
        g.setColour (Colours::black.withAlpha (0.8f * alpha));
        art::drawIcon (g, c.kind == Clip::AudioClip ? art::Wave : (c.kind == Clip::AutomationClip ? art::Automation : art::ChannelRack), head.withWidth (head.getHeight()), Colours::black.withAlpha (0.8f));
        g.setColour ((tok::coil && tok::luminance (base) > 0.28 ? tok::surface0 : Colours::white).withAlpha (0.92f * alpha));
        fastText (g, clipName (c), head.withTrimmedLeft (head.getHeight() + 1).toNearestInt(), std::round (jmin (11.5f, head.getHeight() * 0.85f) * 2) / 2, true);
        // content
        const Colour ink = base.brighter (0.5f).withAlpha (alpha);
        if (c.kind == Clip::PatternClip && isPositiveAndBelow (c.pattern, (int) st.project.patterns.size()))
        {
            const auto& p = st.project.patterns[(size_t) c.pattern];
            // fast path: the pattern's notes are drawn once into an image and reused by every clip of it
            const int repW = (int) std::ceil (jmax (1, p.lengthSteps) * pxPerStep), bodyH = (int) body.getHeight();
            if (repW > 0 && repW <= 4096 && bodyH > 2)
                if (auto* img = patternThumb (c.pattern, repW, bodyH, ink, g.getInternalContext().getPhysicalPixelScaleFactor()))
                {
                    g.saveState();
                    g.reduceClipRegion (body.toNearestInt());
                    const double plen = jmax (1, p.lengthSteps);
                    const double first = -std::fmod (c.offsetSec, plen);
                    for (double rep = first; rep < c.length; rep += plen)
                        g.drawImage (*img, Rectangle<float> ((float) (body.getX() + rep * pxPerStep), body.getY(), (float) repW, (float) bodyH), RectanglePlacement::stretchToFit);
                    g.restoreState();
                    goto patternDone;
                }
            {
            int lo = 127, hi = 0;
            for (auto& v : p.notes) for (auto& n : v) { lo = jmin (lo, n.pitch); hi = jmax (hi, n.pitch); }
            if (hi >= lo)
            {
                const float range = (float) jmax (6, hi - lo + 1);
                const double plen = jmax (1, p.lengthSteps);
                g.setColour (ink);
                for (double rep = 0; rep < c.length; rep += plen)
                    for (auto& v : p.notes)
                        for (auto& n : v)
                        {
                            const double s = rep + n.start - c.offsetSec;
                            if (s < 0 || s >= c.length) continue;
                            const float x = body.getX() + (float) (s * pxPerStep);
                            const float y = body.getY() + 2 + (body.getHeight() - 5) * (1.0f - (n.pitch - lo + 0.5f) / range);
                            g.fillRect (x, y, jmax (2.0f, (float) (jmin (n.length, c.length - s) * pxPerStep) - 1), jmax (1.5f, (body.getHeight() - 4) / range * 0.8f));
                        }
            }
            }
            patternDone:;
        }
        else if (c.kind == Clip::AudioClip && isPositiveAndBelow (c.asset, (int) st.project.assets.size()))
        {
            auto& a = *st.project.assets[(size_t) c.asset];
            const auto& pk = peaks.get (a);
            if (! pk.empty())
            {
                const double secPerPx = 1.0 / (pxPerStep * st.project.bpm / 60.0 * kStepsPerBeat);
                const double rate = std::pow (2.0, c.pitch / 12.0);
                const float mid = body.getCentreY(), hh = body.getHeight() * 0.46f;
                g.setColour (ink);
                const int x0 = (int) jmax ((float) headerW, body.getX()), x1 = (int) jmin ((float) getWidth(), body.getRight());
                const double totalSec = a.buffer.getNumSamples() / a.sampleRate;
                for (int x = x0; x < x1; ++x)
                {
                    double sec = (x - body.getX()) * secPerPx * rate + c.offsetSec;
                    if (c.reverse) sec = totalSec - sec;
                    const int b = (int) (sec * a.sampleRate / 256);
                    if (! isPositiveAndBelow (b, (int) pk.size())) continue;
                    const float v = jmin (1.0f, pk[(size_t) b] * c.gain) * hh;
                    g.drawVerticalLine (x, mid - v, mid + v);
                }
            }
            if (std::abs (c.gain - 1.0f) > 0.01f || std::abs (c.pitch) > 0.01f || c.reverse)
            {
                String tags; if (std::abs (c.gain - 1.0f) > 0.01f) tags << String (Decibels::gainToDecibels (c.gain), 1) << " dB  ";
                if (std::abs (c.pitch) > 0.01f) tags << (c.pitch > 0 ? "+" : "") << String (c.pitch, 0) << " st  ";
                if (c.reverse) tags << "REV";
                g.setColour (Colours::white.withAlpha (0.7f)); g.setFont (zfont (10.0f));
                g.drawText (tags, body.reduced (3, 1).toNearestInt(), Justification::bottomRight);
            }
            // fades
            const double pxPerSec = pxPerStep * st.project.bpm / 60.0 * kStepsPerBeat;
            g.setColour (Colours::black.withAlpha (0.45f));
            if (c.fadeIn > 0) { Path p; p.addTriangle (body.getX(), body.getY(), body.getX(), body.getBottom(), body.getX() + (float) (c.fadeIn * pxPerSec), body.getY()); g.fillPath (p); }
            if (c.fadeOut > 0) { Path p; p.addTriangle (body.getRight(), body.getY(), body.getRight(), body.getBottom(), body.getRight() - (float) (c.fadeOut * pxPerSec), body.getY()); g.fillPath (p); }
        }
        else if (c.kind == Clip::AutomationClip)
        {
            Path curve; bool first = true;
            for (float x = body.getX(); x <= body.getRight(); x += 2)
            {
                const float v = c.valueAt ((x - body.getX()) / pxPerStep);
                const float y = body.getBottom() - 2 - v * (body.getHeight() - 4);
                if (first) { curve.startNewSubPath (x, y); first = false; } else curve.lineTo (x, y);
            }
            Path fill (curve); fill.lineTo (body.getRight(), body.getBottom()); fill.lineTo (body.getX(), body.getBottom()); fill.closeSubPath();
            g.setColour (ink.withAlpha (0.18f * alpha)); g.fillPath (fill);
            g.setColour (ink); g.strokePath (curve, PathStrokeType (1.6f));
            for (auto& p : c.points)
            {
                const float x = body.getX() + (float) (p.pos * pxPerStep), y = body.getBottom() - 2 - p.value * (body.getHeight() - 4);
                g.setColour (Colours::black); g.fillEllipse (x - 4, y - 4, 8, 8);
                g.setColour (ink); g.drawEllipse (x - 4, y - 4, 8, 8, 1.5f);
            }
        }
        if (c.takeGroup > 0)
        {
            const String badge = "TAKE " + String (c.take) + "/" + String (Takes::numTakes (st.project, c.takeGroup));
            const float bw = 62;
            auto br = Rectangle<float> (r.getRight() - bw - 3, r.getY() + 2, bw, jmin (13.0f, r.getHeight() - 4));
            if (br.getX() > r.getX() + 40)
            {
                g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (br, 3);
                g.setColour (col::ember); g.setFont (zfont (9.5f, true)); g.drawText (badge, br, Justification::centred);
            }
        }
        g.setColour (isSel ? Colours::white : Colours::black.withAlpha (0.7f));
        g.drawRect (r, isSel ? 1.5f : 1.0f);
    }
    // one repetition of a pattern's notes, cached as an image (rebuilt when the notes, zoom or colour change)
    struct PatternThumb { int64 sig = 0; int w = 0, h = 0; uint32 ink = 0; Image img; float scale = 1; };
    std::map<int, PatternThumb> thumbs;
    static int64 patternSignature (const Pattern& p)
    {
        int64 h = (int64) p.lengthSteps * 1000003;
        for (size_t c = 0; c < p.notes.size(); ++c)
            for (auto& n : p.notes[c]) h = h * 31 + (int64) c * 7919 + n.pitch * 131 + (int64) std::llround (n.start * 64) * 17 + (int64) std::llround (n.length * 64);
        return h;
    }
    // drawn at the screen's real pixel density so the notes in clips stay sharp on Retina / scaled displays
    const Image* patternThumb (int index, int w, int h, Colour ink, float scale = 1.0f)
    {
        scale = jlimit (1.0f, 3.0f, scale);
        const auto& p = st.project.patterns[(size_t) index];
        auto& t = thumbs[index];
        const auto sig = patternSignature (p);
        if (t.sig == sig && t.w == w && t.h == h && t.ink == ink.getARGB() && t.img.isValid() && std::abs (t.scale - scale) < 0.01f) return &t.img;
        int lo = 127, hi = 0;
        for (auto& v : p.notes) for (auto& n : v) { lo = jmin (lo, n.pitch); hi = jmax (hi, n.pitch); }
        t = PatternThumb { sig, w, h, ink.getARGB(), Image (Image::ARGB, jmax (1, (int) std::ceil (w * scale)), jmax (1, (int) std::ceil (h * scale)), true), scale };
        if (hi < lo) return &t.img;
        Graphics g (t.img);
        g.addTransform (AffineTransform::scale (scale));
        const float range = (float) jmax (6, hi - lo + 1);
        g.setColour (ink);
        for (auto& v : p.notes)
            for (auto& n : v)
            {
                if (n.start < 0 || n.start >= p.lengthSteps) continue;
                const float x = (float) (n.start * pxPerStep);
                const float y = 2 + (h - 5) * (1.0f - (n.pitch - lo + 0.5f) / range);
                g.fillRect (x, y, jmax (2.0f, (float) (n.length * pxPerStep) - 1), jmax (1.5f, (h - 4) / range * 0.8f));
            }
        return &t.img;
    }

    // a muted take hidden behind the take that plays in the same spot (comping)
    bool hiddenTake (int i) const
    {
        const auto& c = st.project.clips[(size_t) i];
        if (c.takeGroup <= 0 || ! c.muted) return false;
        for (auto& o : st.project.clips)
            if (&o != &c && o.takeGroup == c.takeGroup && o.track == c.track && ! o.muted && o.start < c.start + c.length - 1e-6 && c.start < o.start + o.length - 1e-6) return true;
        return false;
    }

    void resized() override
    {
        auto tb = getLocalBounds().removeFromTop (toolH).reduced (4, 3);
        for (auto* b : { &drawB, &selB, &sliceB, &muteB, &delB }) { b->setBounds (tb.removeFromLeft (toolH - 2)); tb.removeFromLeft (2); }
        tb.removeFromLeft (8);
        snap.setBounds (tb.removeFromLeft (110));
        toolTextX = snap.getRight() + 14;
        zoomIn.setBounds (tb.removeFromRight (toolH - 2)); zoomOut.setBounds (tb.removeFromRight (toolH - 2));
        hbar.setBounds (headerW, getHeight() - sbH, getWidth() - headerW - sbH, sbH);
        vbar.setBounds (getWidth() - sbH, toolH + rulerH, sbH, getHeight() - toolH - rulerH - sbH);
        updateScrollbars();
    }

    // ------------------------------------------------------------ geometry
    Rectangle<int> gridBounds() const { return { headerW, toolH + rulerH, getWidth() - headerW - sbH, getHeight() - toolH - rulerH - sbH }; }
    float stepToX (double s) const { return (float) (headerW + (s - scrollX) * pxPerStep); }
    double xToStep (float x) const { return (x - headerW) / pxPerStep + scrollX; }
    int trackH (int t) const { return (int) (baseTrackH * st.project.tracks[(size_t) t].height); }
    Rectangle<int> trackRect (int t) const
    {
        int y = toolH + rulerH - (int) scrollY;
        for (int i = 0; i < t; ++i) y += trackH (i);
        return { headerW, y, getWidth() - headerW, trackH (t) };
    }
    int trackAt (int y) const
    {
        int yy = toolH + rulerH - (int) scrollY;
        for (int t = 0; t < kNumPlaylistTracks; ++t) { if (y < yy + trackH (t)) return t; yy += trackH (t); }
        return kNumPlaylistTracks - 1;
    }
    int firstVisibleTrack() const { return jmax (0, trackAt (toolH + rulerH)); }
    Rectangle<float> clipRect (const Clip& c) const
    {
        const auto row = trackRect (jlimit (0, kNumPlaylistTracks - 1, c.track));
        return { stepToX (c.start), (float) row.getY() + 1, (float) (c.length * pxPerStep), (float) row.getHeight() - 2 };
    }
    double snapStep() const
    {
        switch (snap.getSelectedId())
        {
            case 2: return 16; case 3: return 4; case 4: return 2; case 5: return 1; case 6: return 0;
            default: return pxPerStep * 4 < 12 ? 16 : (pxPerStep < 6 ? 4 : 1);
        }
    }
    double snapped (double s) const { const double q = snapStep(); return q > 0 ? std::round (s / q) * q : s; }
    double snappedDown (double s) const { const double q = snapStep(); return q > 0 ? std::floor (s / q) * q : s; }
    static Colour trackAutoColour (int t)
    {
        static const Colour snake[] = { Colour (0xffd0142f), Colour (0xff9e1020), Colour (0xffb8202e), Colour (0xff7a0c18), Colour (0xffc43a2a) };
        return tok::anaconda ? snake[t % 5] : col::channelColour (t);
    }
    String clipName (const Clip& c) const
    {
        if (c.name.isNotEmpty()) return c.name;
        if (c.kind == Clip::PatternClip && isPositiveAndBelow (c.pattern, (int) st.project.patterns.size())) return st.project.patterns[(size_t) c.pattern].name;
        if (c.kind == Clip::AudioClip && isPositiveAndBelow (c.asset, (int) st.project.assets.size())) return st.project.assets[(size_t) c.asset]->name;
        return "Automation";
    }
    int clipAt (Point<float> p) const
    {
        for (int i = (int) st.project.clips.size() - 1; i >= 0; --i) if (! hiddenTake (i) && clipRect (st.project.clips[(size_t) i]).contains (p)) return i;
        return -1;
    }

    void setZoom (float z)
    {
        const double centre = xToStep (headerW + gridBounds().getWidth() * 0.5f);
        pxPerStep = jlimit (0.6f, 60.0f, z);
        scrollX = jmax (0.0, centre - gridBounds().getWidth() * 0.5 / pxPerStep);
        zoomGlide.jump (pxPerStep); xGlide.jump (scrollX); yGlide.jump (scrollY);
        updateScrollbars(); repaint();
    }
    // zoom towards the mouse: the bar under the cursor stays under the cursor while it animates
    void zoomAt (float factor, float mouseX)
    {
        zoomAnchorX = jlimit ((float) gridBounds().getX(), (float) gridBounds().getRight(), mouseX);
        zoomAnchorStep = xToStep (zoomAnchorX);
        if (! zoomGlide.active) zoomGlide.jump (pxPerStep);
        zoomGlide.to (jlimit (0.6, 60.0, zoomGlide.target * factor));
        if (! zoomGlide.active) applyZoom();
        if (! isTimerRunning() || animating == false) { animating = true; startTimerHz (60); }
    }
    void applyZoom()
    {
        pxPerStep = (float) zoomGlide.value;
        scrollX = jmax (0.0, zoomAnchorStep - (zoomAnchorX - gridBounds().getX()) / pxPerStep);
        xGlide.jump (scrollX);
        updateScrollbars(); repaint();
    }
    void scrollBy (double dxSteps, double dyPx)
    {
        const double maxY = jmax (0.0, (double) totalTracksHeight() - gridBounds().getHeight());
        if (dxSteps != 0) { if (! xGlide.active) xGlide.jump (scrollX); xGlide.to (jmax (0.0, xGlide.target + dxSteps)); if (! xGlide.active) scrollX = xGlide.value; }
        if (dyPx != 0) { if (! yGlide.active) yGlide.jump (scrollY); yGlide.to (jlimit (0.0, maxY, yGlide.target + dyPx)); if (! yGlide.active) scrollY = yGlide.value; }
        animating = true; startTimerHz (60);
        updateScrollbars(); repaint();
    }
    Glide xGlide, yGlide, zoomGlide;
    float zoomAnchorX = 0; double zoomAnchorStep = 0; bool animating = false; float lastHeadX = -1;

    // ------------------------------------------------------------ mouse
    void mouseMove (const MouseEvent& e) override
    {
        const int hh = e.x < headerW && e.y > toolH + rulerH ? trackAt (e.y) : -1;
        if (hh != hoverHeader) { hoverHeader = hh; repaint (0, 0, headerW, getHeight()); }
        if (e.x < headerW || e.y < toolH + rulerH) { setMouseCursor (MouseCursor::NormalCursor); return; }
        const int ci = clipAt (e.position);
        if (ci >= 0 && tool == Draw)
        {
            const auto r = clipRect (st.project.clips[(size_t) ci]);
            setMouseCursor (e.position.x > r.getRight() - 7 || e.position.x < r.getX() + 5 ? MouseCursor::LeftRightResizeCursor : MouseCursor::DraggingHandCursor);
        }
        else setTool (tool);
    }
    void mouseExit (const MouseEvent&) override { hoverHeader = -1; repaint(); }

    void mouseDown (const MouseEvent& e) override
    {
        grabKeyboardFocus();
        drag = {};
        if (e.mods.isMiddleButtonDown())       // middle button drags the view around
        { panning = true; panFrom = e.position; panX = scrollX; panY = scrollY; setMouseCursor (MouseCursor::DraggingHandCursor); return; }
        if (e.y < toolH) return;
        if (e.y < toolH + rulerH && e.x >= headerW) { rulerDown (e); return; }
        if (e.x < headerW) { headerDown (e); return; }
        const int ci = clipAt (e.position);
        const double s = xToStep (e.position.x);
        const int track = trackAt (e.y);
        if (e.mods.isPopupMenu())
        {
            if (ci >= 0) { if (e.mods.isCtrlDown() || e.mods.isCommandDown() || ! selected.count (ci)) showClipMenu (ci); else showClipMenu (ci); }
            else rightDrag = true;          // right-drag deletes like an eraser
            return;
        }
        if (tool == DeleteT) { if (ci >= 0) deleteClips ({ ci }); return; }
        if (tool == MuteT) { if (ci >= 0) st.edit ([&] (Project& p) { p.clips[(size_t) ci].muted = ! p.clips[(size_t) ci].muted; }); return; }
        if (tool == SliceT) { if (ci >= 0) sliceClip (ci, snapped (s)); return; }
        if (tool == SelectT || e.mods.isCommandDown() || e.mods.isCtrlDown())
        {
            if (ci >= 0) { if (! selected.count (ci)) { if (! e.mods.isShiftDown()) selected.clear(); selected.insert (ci); } startMove (ci, e); }
            else { if (! e.mods.isShiftDown()) selected.clear(); boxStart = e.position; boxSel = {}; }
            repaint(); return;
        }
        // ---- draw tool
        if (ci >= 0)
        {
            auto& c = st.project.clips[(size_t) ci];
            const auto r = clipRect (c);
            // clicking a clip makes it the brush (like grabbing a paint colour)
            if (c.kind == Clip::PatternClip) { brush.kind = Clip::PatternClip; st.engine.currentPattern = c.pattern; }
            else if (c.kind == Clip::AudioClip) { brush.kind = Clip::AudioClip; brush.index = c.asset; }
            else { brush.kind = Clip::AutomationClip; brush.automation = c; }
            if (onStateChanged) onStateChanged();
            // header click = clip menu (like the little arrow on a clip)
            if (e.position.y < r.getY() + 14 && e.position.x < r.getX() + 16) { showClipMenu (ci); return; }
            if (c.kind == Clip::AutomationClip && e.position.y > r.getY() + 15 && autoPointDown (ci, e)) return;
            if (! selected.count (ci)) selected.clear();
            if (e.position.x > r.getRight() - 7) { drag.mode = Drag::ResizeR; drag.clip = ci; drag.orig = c; st.checkpoint(); return; }
            if (e.position.x < r.getX() + 5) { drag.mode = Drag::ResizeL; drag.clip = ci; drag.orig = c; st.checkpoint(); return; }
            if (e.mods.isShiftDown())      // shift-drag duplicates
            {
                st.edit ([&] (Project& p) { p.clips.push_back (p.clips[(size_t) ci]); });
                startMove ((int) st.project.clips.size() - 1, e);
                return;
            }
            startMove (ci, e);
            return;
        }
        // empty space: place the brush
        placeBrush (track, snappedDown (s));
        selected.clear();
        startMove ((int) st.project.clips.size() - 1, e);
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (panning)
        {
            const double maxY = jmax (0.0, (double) totalTracksHeight() - gridBounds().getHeight());
            scrollX = jmax (0.0, panX - (e.position.x - panFrom.x) / pxPerStep); xGlide.jump (scrollX);
            scrollY = jlimit (0.0, maxY, panY - (e.position.y - panFrom.y)); yGlide.jump (scrollY);
            updateScrollbars(); repaint(); return;
        }
        if (rightDrag) { const int ci = clipAt (e.position); if (ci >= 0) deleteClips ({ ci }); return; }
        if (drag.mode == Drag::Loop)
        {
            const double a = snapped (drag.anchor), b = snapped (xToStep (e.position.x));
            st.engine.loopStart = jmax (0.0, jmin (a, b)); st.engine.loopEnd = jmax (a, b);
            repaint(); return;
        }
        if (drag.mode == Drag::Scrub) { st.engine.position = jmax (0.0, snapped (xToStep (e.position.x))); repaint(); return; }
        if (drag.mode == Drag::AutoPoint)
        {
            st.edit ([&] (Project& p)
            {
                auto& c = p.clips[(size_t) drag.clip];
                const auto r = clipRect (c);
                auto& pt = c.points[(size_t) drag.point];
                double pos = snapped (xToStep (e.position.x)) - c.start;
                const double lo = drag.point > 0 ? c.points[(size_t) drag.point - 1].pos : 0.0;
                const double hi = drag.point + 1 < (int) c.points.size() ? c.points[(size_t) drag.point + 1].pos : c.length;
                pt.pos = jlimit (lo, hi, pos);
                pt.value = jlimit (0.0f, 1.0f, (r.getBottom() - 2 - e.position.y) / (r.getHeight() - 17));
            });
            return;
        }
        if (drag.mode == Drag::AutoTension)
        {
            st.edit ([&] (Project& p) { auto& c = p.clips[(size_t) drag.clip]; c.points[(size_t) drag.point].tension = jlimit (-1.0f, 1.0f, drag.orig.points[(size_t) drag.point].tension - e.getDistanceFromDragStartY() / 80.0f); });
            return;
        }
        if (drag.mode == Drag::ResizeR || drag.mode == Drag::ResizeL)
        {
            const double s = snapped (xToStep (e.position.x));
            st.edit ([&] (Project& p)
            {
                auto& c = p.clips[(size_t) drag.clip];
                if (drag.mode == Drag::ResizeR) c.length = jmax (1.0, s - c.start);
                else
                {
                    const double end = drag.orig.start + drag.orig.length;
                    const double ns = jlimit (0.0, end - 1, s);
                    const double delta = ns - drag.orig.start;
                    c.start = ns; c.length = end - ns;
                    if (c.kind == Clip::AudioClip) c.offsetSec = jmax (0.0, drag.orig.offsetSec + delta / (p.bpm / 60.0 * kStepsPerBeat));
                    else if (c.kind == Clip::PatternClip) c.offsetSec = jmax (0.0, drag.orig.offsetSec + delta);
                }
            });
            return;
        }
        if (drag.mode == Drag::Move)
        {
            const double ds = snapped (drag.anchor + (e.position.x - e.mouseDownPosition.x) / pxPerStep) - snapped (drag.anchor);
            const int dt = trackAt (e.y) - drag.anchorTrack;
            st.edit ([&] (Project& p)
            {
                for (auto& [i, orig] : drag.moving)
                {
                    if (! isPositiveAndBelow (i, (int) p.clips.size())) continue;
                    auto& c = p.clips[(size_t) i];
                    c.start = jmax (0.0, orig.start + ds);
                    c.track = jlimit (0, kNumPlaylistTracks - 1, orig.track + dt);
                }
            });
            return;
        }
        if (boxStart.x > 0)
        {
            boxSel = Rectangle<float> (boxStart, e.position).toNearestInt();
            selected.clear();
            for (int i = 0; i < (int) st.project.clips.size(); ++i) if (clipRect (st.project.clips[(size_t) i]).intersects (boxSel.toFloat())) selected.insert (i);
            repaint();
        }
    }
    void mouseUp (const MouseEvent&) override
    {
        if (panning) { panning = false; setMouseCursor (MouseCursor::NormalCursor); }
        drag = {}; rightDrag = false; boxStart = {}; boxSel = {};
        repaint();
    }
    void mouseDoubleClick (const MouseEvent& e) override
    {
        if (e.x < headerW && e.y > toolH + rulerH) { renameTrack (trackAt (e.y)); return; }
        const int ci = clipAt (e.position);
        if (ci < 0) return;
        auto& c = st.project.clips[(size_t) ci];
        if (c.kind == Clip::PatternClip && onOpenPattern) onOpenPattern (c.pattern);
        if (c.kind == Clip::AutomationClip)
        {
            const auto r = clipRect (c);
            if (e.position.y > r.getY() + 15)
                st.edit ([&] (Project& p)
                {
                    auto& cc = p.clips[(size_t) ci];
                    AutoPoint pt; pt.pos = jlimit (0.0, cc.length, snapped (xToStep (e.position.x)) - cc.start);
                    pt.value = jlimit (0.0f, 1.0f, (r.getBottom() - 2 - e.position.y) / (r.getHeight() - 17));
                    cc.points.push_back (pt);
                    std::sort (cc.points.begin(), cc.points.end(), [] (const AutoPoint& a, const AutoPoint& b) { return a.pos < b.pos; });
                });
        }
    }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (e.mods.isCommandDown() || e.mods.isCtrlDown()) { zoomAt (w.deltaY > 0 ? 1.2f : 1 / 1.2f, e.position.x); return; }
        if (e.mods.isAltDown()) { baseTrackH = jlimit (24, 140, baseTrackH + (w.deltaY > 0 ? 6 : -6)); updateScrollbars(); repaint(); return; }
        if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY)) scrollBy (-(w.deltaX != 0 ? w.deltaX : w.deltaY) * 200 / pxPerStep, 0);
        else scrollBy (0, -w.deltaY * 300);
    }

    bool keyPressed (const KeyPress& k) override
    {
        if (TypingKeyboard::owns (st, k)) return false;      // typing keyboard is on: these keys play notes
        const bool cmd = k.getModifiers().isCommandDown();
        if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { std::vector<int> v (selected.begin(), selected.end()); deleteClips (v); return true; }
        if (cmd && k.getKeyCode() == 'A') { selected.clear(); for (int i = 0; i < (int) st.project.clips.size(); ++i) selected.insert (i); repaint(); return true; }
        if (cmd && k.getKeyCode() == 'C') { copySelection(); return true; }
        if (cmd && k.getKeyCode() == 'V') { paste (st.engine.position.load()); return true; }
        if (cmd && k.getKeyCode() == 'D') { duplicateSelection(); return true; }
        if (! cmd && k.getKeyCode() == 'P') { setTool (Draw); return true; }
        if (! cmd && k.getKeyCode() == 'E') { setTool (SelectT); return true; }
        if (! cmd && k.getKeyCode() == 'C') { setTool (SliceT); return true; }
        if (! cmd && k.getKeyCode() == 'T') { setTool (MuteT); return true; }
        if (! cmd && k.getKeyCode() == 'D') { setTool (DeleteT); return true; }
        return false;
    }

    // ------------------------------------------------------------ external drops
    bool isInterestedInFileDrag (const StringArray& files) override { for (auto& f : files) if (isAudio (File (f))) return true; return false; }
    void filesDropped (const StringArray& files, int x, int y) override
    {
        double start = snappedDown (xToStep ((float) x));
        int track = trackAt (y);
        for (auto& f : files) if (isAudio (File (f)) && onImportAudio) { onImportAudio (File (f), track, jmax (0.0, start)); track = jmin (kNumPlaylistTracks - 1, track + 1); }
    }
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("file:"); }
    void itemDropped (const SourceDetails& d) override
    {
        const File f (d.description.toString().fromFirstOccurrenceOf ("file:", false, false));
        st.useSound (f);
        if (onImportAudio) onImportAudio (f, trackAt (d.localPosition.y), jmax (0.0, snappedDown (xToStep ((float) d.localPosition.x))));
    }

    // zoom out so the whole song fits the window
    void fitSong()
    {
        const double len = jmax ((double) kStepsPerBar * 4, st.project.songLengthSteps());
        pxPerStep = (float) jlimit (0.6, 60.0, gridBounds().getWidth() / (len * 1.02));
        zoomGlide.jump (pxPerStep);
        scrollX = 0; xGlide.jump (0);
        updateScrollbars(); repaint();
    }
    // centre the view on the playhead now
    void jumpToPlayhead()
    {
        const double visible = gridBounds().getWidth() / pxPerStep;
        scrollX = jmax (0.0, st.engine.position.load() - visible * 0.3); xGlide.jump (scrollX);
        updateScrollbars(); repaint();
    }
    bool panning = false; Point<float> panFrom; double panX = 0, panY = 0;
    void scrollToPlayhead()
    {
        const double pos = st.engine.position.load();
        const double visible = gridBounds().getWidth() / pxPerStep;
        if (pos < scrollX || pos > scrollX + visible * 0.92) { scrollX = jmax (0.0, pos - visible * 0.1); updateScrollbars(); }
    }

    // make an automation clip for a target on the first empty track below the music
    void addAutomationClip (AutoTarget target, const String& name, float current)
    {
        int track = 0;
        for (auto& c : st.project.clips) track = jmax (track, c.track + 1);
        track = jmin (track, kNumPlaylistTracks - 1);
        const double len = jmax (16.0, std::ceil (st.project.songLengthSteps() / 16.0) * 16.0);
        Clip c; c.kind = Clip::AutomationClip; c.track = track; c.start = 0; c.length = len; c.target = target; c.name = name;
        c.points = { { 0, current, 0 }, { len, current, 0 } };
        st.edit ([&] (Project& p) { p.clips.push_back (c); p.tracks[(size_t) track].name = name; });
        brush.kind = Clip::AutomationClip; brush.automation = c;
        if (st.notify) st.notify ("Automation clip added on track " + String (track + 1) + ". Double-click inside it to add points, drag points to shape the curve.");
    }

    std::set<int> selected;

private:
    struct Drag
    {
        enum Mode { None, Move, ResizeL, ResizeR, Loop, Scrub, AutoPoint, AutoTension } mode = None;
        int clip = -1, point = -1; Clip orig; double anchor = 0; int anchorTrack = 0;
        std::vector<std::pair<int, Clip>> moving;
    };

    static bool isAudio (const File& f) { return f.hasFileExtension ("wav;aif;aiff;mp3;flac;ogg;m4a"); }

    void startMove (int ci, const MouseEvent& e)
    {
        if (! isPositiveAndBelow (ci, (int) st.project.clips.size())) return;
        st.checkpoint();
        drag.mode = Drag::Move; drag.clip = ci;
        drag.anchor = st.project.clips[(size_t) ci].start + (e.mouseDownPosition.x - clipRect (st.project.clips[(size_t) ci]).getX()) / pxPerStep * 0.0;
        drag.anchor = st.project.clips[(size_t) ci].start;
        drag.anchorTrack = trackAt (e.getMouseDownY());
        drag.moving.clear();
        if (selected.count (ci)) for (int i : selected) drag.moving.push_back ({ i, st.project.clips[(size_t) i] });
        else drag.moving.push_back ({ ci, st.project.clips[(size_t) ci] });
    }

    bool autoPointDown (int ci, const MouseEvent& e)
    {
        auto& c = st.project.clips[(size_t) ci];
        const auto r = clipRect (c);
        for (int i = 0; i < (int) c.points.size(); ++i)
        {
            const auto& p = c.points[(size_t) i];
            const Point<float> pp (r.getX() + (float) (p.pos * pxPerStep), r.getBottom() - 2 - p.value * (r.getHeight() - 17));
            if (pp.getDistanceFrom (e.position) < 8)
            {
                if (e.mods.isPopupMenu() || e.mods.isAltDown()) { if (c.points.size() > 1) st.edit ([&] (Project& pr) { auto& cc = pr.clips[(size_t) ci]; cc.points.erase (cc.points.begin() + i); }); return true; }
                st.checkpoint(); drag.mode = Drag::AutoPoint; drag.clip = ci; drag.point = i; return true;
            }
        }
        // drag between points bends the curve
        for (int i = 1; i < (int) c.points.size(); ++i)
        {
            const double mid = (c.points[(size_t) i - 1].pos + c.points[(size_t) i].pos) * 0.5;
            const float x = r.getX() + (float) (mid * pxPerStep);
            const float y = r.getBottom() - 2 - c.valueAt (mid) * (r.getHeight() - 17);
            if (Point<float> (x, y).getDistanceFrom (e.position) < 8) { st.checkpoint(); drag.mode = Drag::AutoTension; drag.clip = ci; drag.point = i; drag.orig = c; return true; }
        }
        return false;
    }

    void rulerDown (const MouseEvent& e)
    {
        const double s = xToStep (e.position.x);
        if (e.mods.isPopupMenu())
        {
            const double at = snappedDown (s);
            int near = -1;
            for (int i = 0; i < (int) st.project.markers.size(); ++i) if (std::abs (stepToX (st.project.markers[(size_t) i].pos) - e.position.x) < 8) near = i;
            PopupMenu m, add;
            for (auto nm : { "Intro", "Verse", "Pre-Chorus", "Chorus", "Hook", "Bridge", "Breakdown", "Drop", "Outro" }) add.addItem (100 + StringArray { "Intro", "Verse", "Pre-Chorus", "Chorus", "Hook", "Bridge", "Breakdown", "Drop", "Outro" }.indexOf (nm), nm);
            add.addItem (99, "Custom name...");
            m.addSubMenu ("Add marker at bar " + String ((int) (at / 16) + 1), add);
            if (near >= 0) { m.addItem (1, "Remove marker \"" + st.project.markers[(size_t) near].name + "\""); m.addItem (2, "Rename marker..."); }
            m.addItem (3, "Clear loop region", st.engine.loopEnd > st.engine.loopStart);
            m.addItem (4, "Loop from here to the next marker");
            m.addSeparator();
            m.addItem (5, "Punch in here (recording starts at bar " + String ((int) (at / 16) + 1) + ")");
            m.addItem (6, "Punch out here", st.engine.punchIn < at);
            m.addItem (7, "Set punch range to the loop region", st.engine.loopEnd > st.engine.loopStart);
            m.addItem (8, "Clear punch range", st.engine.punchOut > st.engine.punchIn);
            m.showMenuAsync (PopupMenu::Options(), [this, at, near] (int r)
            {
                const StringArray names { "Intro", "Verse", "Pre-Chorus", "Chorus", "Hook", "Bridge", "Breakdown", "Drop", "Outro" };
                auto addMarker = [this, at] (const String& n) { st.edit ([&] (Project& p) { p.markers.push_back ({ at, n }); std::sort (p.markers.begin(), p.markers.end(), [] (auto& a, auto& b) { return a.pos < b.pos; }); }); };
                if (r >= 100 && r < 100 + names.size()) addMarker (names[r - 100]);
                else if (r == 99 || r == 2)
                {
                    auto* aw = new AlertWindow (r == 2 ? "Rename marker" : "New marker", {}, MessageBoxIconType::NoIcon);
                    aw->addTextEditor ("n", r == 2 && near >= 0 ? st.project.markers[(size_t) near].name : String ("Section"));
                    aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
                    aw->enterModalState (true, ModalCallbackFunction::create ([this, aw, r, near, addMarker] (int res)
                    {
                        if (res != 1) return;
                        const auto n = aw->getTextEditorContents ("n").trim();
                        if (r == 2) st.edit ([&] (Project& p) { if (isPositiveAndBelow (near, (int) p.markers.size())) p.markers[(size_t) near].name = n; });
                        else addMarker (n);
                    }), true);
                }
                else if (r == 1) st.edit ([near] (Project& p) { if (isPositiveAndBelow (near, (int) p.markers.size())) p.markers.erase (p.markers.begin() + near); });
                else if (r == 3) { st.engine.loopStart = 0; st.engine.loopEnd = 0; }
                else if (r == 5) { st.engine.punchIn = at; if (st.engine.punchOut <= at) st.engine.punchOut = at + 16; }
                else if (r == 6) st.engine.punchOut = at;
                else if (r == 7) { st.engine.punchIn = st.engine.loopStart.load(); st.engine.punchOut = st.engine.loopEnd.load(); }
                else if (r == 8) { st.engine.punchIn = 0; st.engine.punchOut = 0; }
                if (r >= 5 && r <= 7 && st.notify) st.notify ("Punch range set: when you record, only bars " + String ((int) (st.engine.punchIn / 16) + 1) + "-" + String ((int) std::ceil (st.engine.punchOut / 16)) + " are kept. Recording starts a bar early so you hear the lead-in.");
                else if (r == 4)
                {
                    double end = st.project.songLengthSteps();
                    for (auto& mk : st.project.markers) if (mk.pos > at + 0.5) { end = mk.pos; break; }
                    if (end > at) { st.engine.loopStart = at; st.engine.loopEnd = end; }
                }
                repaint();
            });
            return;
        }
        for (auto& mk : st.project.markers)       // click a marker flag to jump there
            if (std::abs (stepToX (mk.pos) - e.position.x) < 8 && e.position.y < toolH + 12) { st.engine.songMode = true; st.engine.position = mk.pos; repaint(); return; }
        if (e.mods.isShiftDown() || e.mods.isAltDown()) { drag.mode = Drag::Loop; drag.anchor = s; return; }
        st.engine.songMode = true;
        st.engine.position = jmax (0.0, snapped (s));
        drag.mode = Drag::Scrub;
        if (onStateChanged) onStateChanged();
        repaint();
    }

    void headerDown (const MouseEvent& e)
    {
        const int t = trackAt (e.y);
        auto row = trackRect (t).withX (0).withWidth (headerW).reduced (3, 2).toFloat();
        auto& tr = st.project.tracks[(size_t) t];
        if (Rectangle<float> (row.getRight() - 18, row.getBottom() - 18, 14, 14).contains (e.position) && ! e.mods.isPopupMenu())
        {
            if (e.mods.isCommandDown() || e.mods.isCtrlDown()) st.edit ([&] (Project& p) { p.tracks[(size_t) t].solo = ! p.tracks[(size_t) t].solo; });
            else st.edit ([&] (Project& p) { p.tracks[(size_t) t].mute = ! p.tracks[(size_t) t].mute; });
            return;
        }
        if (Rectangle<float> (row.getRight() - 18, row.getY() + 3, 14, 14).contains (e.position) && ! e.mods.isPopupMenu())
        {
            const int ins = tr.insert > 0 ? tr.insert : t + 1;
            st.engine.armedTrack = st.engine.armedTrack == ins ? -1 : ins;
            if (tr.insert == 0) st.edit ([&] (Project& p) { p.tracks[(size_t) t].insert = jmin (kNumMixerTracks - 1, t + 1); });
            if (st.notify) st.notify (st.engine.armedTrack > 0 ? "Track " + String (t + 1) + " armed: your mic plays through Insert " + String (ins) + ". Press REC to record." : "Recording disarmed");
            repaint(); return;
        }
        if (e.mods.isPopupMenu())
        {
            PopupMenu m, colours, ins, height;
            m.addItem (1, "Rename...");
            const StringArray cn { "Blood", "Ember", "Gold", "Violet", "Ice", "Venom Green", "Pink", "Bone" };
            for (int i = 0; i < 8; ++i) colours.addColouredItem (100 + i, cn[i], col::channelColour (i));
            colours.addItem (99, "Default");
            m.addSubMenu ("Colour", colours);
            ins.addItem (200, "Master", true, tr.insert == 0);
            for (int i = 1; i < kNumMixerTracks; ++i) ins.addItem (200 + i, String (i) + "  " + st.project.mixer[(size_t) i]->name, true, tr.insert == i);
            m.addSubMenu ("Audio goes to mixer insert", ins);
            height.addItem (300, "Small"); height.addItem (301, "Normal"); height.addItem (302, "Large");
            m.addSubMenu ("Height", height);
            m.addItem (2, tr.mute ? "Unmute" : "Mute");
            m.addItem (4, tr.solo ? "Unsolo" : "Solo (Cmd-click the light)");
            m.addItem (5, "Duplicate track (with its clips)");
            m.addItem (6, "Delete all clips on this track");
            m.addItem (3, "Select all clips on this track");
            m.showMenuAsync (PopupMenu::Options(), [this, t] (int r)
            {
                if (r == 1) renameTrack (t);
                else if (r == 2) st.edit ([&] (Project& p) { p.tracks[(size_t) t].mute = ! p.tracks[(size_t) t].mute; });
                else if (r == 3) { selected.clear(); for (int i = 0; i < (int) st.project.clips.size(); ++i) if (st.project.clips[(size_t) i].track == t) selected.insert (i); repaint(); }
                else if (r == 4) st.edit ([&] (Project& p) { p.tracks[(size_t) t].solo = ! p.tracks[(size_t) t].solo; });
                else if (r == 5 && t + 1 < kNumPlaylistTracks)
                {
                    st.checkpoint();
                    st.edit ([&] (Project& p)
                    {
                        for (int k = kNumPlaylistTracks - 1; k > t + 1; --k) p.tracks[(size_t) k] = p.tracks[(size_t) k - 1];
                        for (auto& c : p.clips) if (c.track > t) ++c.track;
                        p.tracks[(size_t) t + 1] = p.tracks[(size_t) t]; p.tracks[(size_t) t + 1].name << " 2";
                        std::vector<Clip> copies; for (auto& c : p.clips) if (c.track == t) { auto cc = c; cc.track = t + 1; copies.push_back (cc); }
                        p.clips.insert (p.clips.end(), copies.begin(), copies.end());
                    });
                }
                else if (r == 6) { st.checkpoint(); st.edit ([&] (Project& p) { p.clips.erase (std::remove_if (p.clips.begin(), p.clips.end(), [t] (const Clip& c) { return c.track == t; }), p.clips.end()); }); selected.clear(); }
                else if (r == 99) st.edit ([&] (Project& p) { p.tracks[(size_t) t].colour = Colour (0); });
                else if (r >= 100 && r < 108) st.edit ([&] (Project& p) { p.tracks[(size_t) t].colour = col::channelColour (r - 100); });
                else if (r >= 200 && r < 200 + kNumMixerTracks) st.edit ([&] (Project& p) { p.tracks[(size_t) t].insert = r - 200; for (auto& c : p.clips) if (c.track == t) c.insert = -1; });
                else if (r >= 300) { st.edit ([&] (Project& p) { p.tracks[(size_t) t].height = r == 300 ? 0.6f : (r == 301 ? 1.0f : 1.8f); }); updateScrollbars(); }
            });
        }
    }

    void renameTrack (int t)
    {
        auto* aw = new AlertWindow ("Rename track", {}, MessageBoxIconType::NoIcon);
        aw->addTextEditor ("n", st.project.tracks[(size_t) t].name);
        aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
        aw->enterModalState (true, ModalCallbackFunction::create ([this, t, aw] (int r)
        { if (r == 1) { const auto n = aw->getTextEditorContents ("n").trim(); if (n.isNotEmpty()) st.edit ([&] (Project& p) { p.tracks[(size_t) t].name = n; }); } }), true);
    }

    void placeBrush (int track, double start)
    {
        Clip c; c.track = track; c.start = jmax (0.0, start);
        if (brush.kind == Clip::AudioClip && isPositiveAndBelow (brush.index, (int) st.project.assets.size()))
        {
            auto& a = *st.project.assets[(size_t) brush.index];
            c.kind = Clip::AudioClip; c.asset = brush.index;
            c.length = a.buffer.getNumSamples() / a.sampleRate * st.project.bpm / 60.0 * kStepsPerBeat;
        }
        else if (brush.kind == Clip::AutomationClip) { c = brush.automation; c.track = track; c.start = jmax (0.0, start); }
        else
        {
            c.kind = Clip::PatternClip;
            c.pattern = jlimit (0, (int) st.project.patterns.size() - 1, st.engine.currentPattern.load());
            c.length = st.project.patterns[(size_t) c.pattern].lengthSteps;
        }
        st.checkpoint();
        st.edit ([&] (Project& p) { p.clips.push_back (c); });
    }

    void deleteClips (std::vector<int> idx)
    {
        if (idx.empty()) return;
        std::sort (idx.begin(), idx.end(), std::greater<int>());
        st.checkpoint();
        st.edit ([&] (Project& p) { for (int i : idx) if (isPositiveAndBelow (i, (int) p.clips.size())) p.clips.erase (p.clips.begin() + i); });
        selected.clear();
    }

    void sliceClip (int ci, double at)
    {
        if (st.project.clips[(size_t) ci].takeGroup > 0)
        {
            // comping: cut every take of the group here, so each section can use a different take
            const int g = st.project.clips[(size_t) ci].takeGroup, tr = st.project.clips[(size_t) ci].track;
            st.checkpoint();
            for (int i = (int) st.project.clips.size(); --i >= 0;)
            {
                const auto& o = st.project.clips[(size_t) i];
                if (o.takeGroup == g && o.track == tr && at > o.start + 0.01 && at < o.start + o.length - 0.01) sliceOne (i, at);
            }
            return;
        }
        st.checkpoint();
        sliceOne (ci, at);
    }
    void sliceOne (int ci, double at)
    {
        auto c = st.project.clips[(size_t) ci];
        if (at <= c.start + 0.01 || at >= c.start + c.length - 0.01) return;
        st.edit ([&] (Project& p)
        {
            auto& a = p.clips[(size_t) ci];
            Clip b = a;
            const double cut = at - a.start;
            a.length = cut;
            b.start = at; b.length = c.length - cut;
            if (b.kind == Clip::AudioClip) b.offsetSec += cut / (p.bpm / 60.0 * kStepsPerBeat) * std::pow (2.0, a.pitch / 12.0);
            else if (b.kind == Clip::PatternClip) b.offsetSec += cut;
            else if (b.kind == Clip::AutomationClip)
            {
                b.points.clear();
                b.points.push_back ({ 0, a.valueAt (cut), 0 });
                for (auto& pt : c.points) if (pt.pos > cut) b.points.push_back ({ pt.pos - cut, pt.value, pt.tension });
                std::vector<AutoPoint> keep; for (auto& pt : c.points) if (pt.pos <= cut) keep.push_back (pt);
                keep.push_back ({ cut, a.valueAt (cut), 0 }); a.points = keep;
            }
            p.clips.push_back (b);
        });
    }

    void copySelection()
    {
        clipboard.clear();
        for (int i : selected) clipboard.push_back (st.project.clips[(size_t) i]);
        if (st.notify) st.notify (String ((int) clipboard.size()) + " clip(s) copied - Cmd+V pastes at the playhead");
    }
    void paste (double at)
    {
        if (clipboard.empty()) return;
        double first = 1e12; for (auto& c : clipboard) first = jmin (first, c.start);
        st.checkpoint();
        st.edit ([&] (Project& p) { for (auto c : clipboard) { c.start = c.start - first + snappedDown (at); p.clips.push_back (c); } });
    }
    void duplicateSelection()
    {
        if (selected.empty()) return;
        double a = 1e12, b = 0;
        for (int i : selected) { a = jmin (a, st.project.clips[(size_t) i].start); b = jmax (b, st.project.clips[(size_t) i].start + st.project.clips[(size_t) i].length); }
        const double len = std::ceil ((b - a) / 4.0) * 4.0;
        std::set<int> fresh;
        st.checkpoint();
        st.edit ([&] (Project& p) { for (int i : selected) { auto c = p.clips[(size_t) i]; c.start += len; p.clips.push_back (c); fresh.insert ((int) p.clips.size() - 1); } });
        selected = fresh;
    }

    void showClipMenu (int ci)
    {
        if (! selected.count (ci)) { selected.clear(); selected.insert (ci); }
        repaint();
        const auto& c = st.project.clips[(size_t) ci];
        PopupMenu m, colours, pitch, fades;
        m.addSectionHeader (clipName (c));
        m.addItem (1, "Rename...");
        const StringArray cn { "Blood", "Ember", "Gold", "Violet", "Ice", "Venom Green", "Pink", "Bone" };
        for (int i = 0; i < 8; ++i) colours.addColouredItem (100 + i, cn[i], col::channelColour (i));
        colours.addItem (99, "Default");
        m.addSubMenu ("Colour", colours);
        if (c.kind == Clip::AudioClip)
        {
            m.addItem (13, "Edit in Zone Edit (trim, fade, stretch, denoise, chop...)");
            m.addItem (2, "Clip gain..." + String (selected.size() > 1 ? "  (" + String ((int) selected.size()) + " clips)" : ""));
            m.addItem (3, "Make selected clips the same loudness");
            for (int s = -12; s <= 12; ++s) pitch.addItem (300 + s + 12, (s > 0 ? "+" : "") + String (s) + " semitones", true, std::abs (c.pitch - s) < 0.01f);
            m.addSubMenu ("Pitch", pitch);
            m.addItem (4, "Reverse", true, c.reverse);
            for (double f : { 0.0, 0.01, 0.05, 0.25, 1.0, 2.0 })
            {
                fades.addItem (400 + (int) (f * 100), "Fade in " + (f == 0 ? String ("off") : String (f) + " s"), true, std::abs (c.fadeIn - f) < 1e-6);
            }
            fades.addSeparator();
            for (double f : { 0.0, 0.01, 0.05, 0.25, 1.0, 2.0 })
                fades.addItem (700 + (int) (f * 100), "Fade out " + (f == 0 ? String ("off") : String (f) + " s"), true, std::abs (c.fadeOut - f) < 1e-6);
            m.addSubMenu ("Fades", fades);
        }
        if (c.kind == Clip::PatternClip) { m.addItem (5, "Open in Channel Rack / Piano Roll"); m.addItem (6, "Make unique (copy the pattern)"); }
        if (c.kind == Clip::AutomationClip) { m.addItem (7, "Reset curve to flat"); m.addItem (8, "Invert curve"); }
        if (c.takeGroup > 0)
        {
            PopupMenu takes;
            const int n = Takes::numTakes (st.project, c.takeGroup);
            std::set<int> here; for (int i : Takes::siblings (st.project, ci)) here.insert (st.project.clips[(size_t) i].take);
            for (int t = 1; t <= n; ++t) takes.addItem (800 + t, "Take " + String (t), here.count (t) > 0, t == c.take && ! c.muted);
            m.addSubMenu ("Takes (pick the one that plays here)", takes);
            m.addItem (14, "Keep only this take here (delete the others)");
        }
        m.addItem (9, c.muted ? "Unmute" : "Mute");
        m.addItem (10, "Split at playhead");
        m.addItem (11, "Duplicate (Cmd+D)");
        m.addSeparator();
        m.addItem (12, "Delete");
        m.showMenuAsync (PopupMenu::Options(), [this, ci] (int r) { clipMenuResult (ci, r); });
    }

    void clipMenuResult (int ci, int r)
    {
        if (r == 0 || ! isPositiveAndBelow (ci, (int) st.project.clips.size())) return;
        std::vector<int> sel (selected.begin(), selected.end());
        auto forSel = [&] (std::function<void (Clip&)> fn) { st.checkpoint(); st.edit ([&] (Project& p) { for (int i : sel) if (isPositiveAndBelow (i, (int) p.clips.size())) fn (p.clips[(size_t) i]); }); };
        if (r == 1)
        {
            auto* aw = new AlertWindow ("Rename clip", {}, MessageBoxIconType::NoIcon);
            aw->addTextEditor ("n", clipName (st.project.clips[(size_t) ci]));
            aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
            aw->enterModalState (true, ModalCallbackFunction::create ([this, ci, aw] (int res)
            {
                if (res != 1 || ! isPositiveAndBelow (ci, (int) st.project.clips.size())) return;
                const auto n = aw->getTextEditorContents ("n").trim();
                st.edit ([&] (Project& p)
                {
                    auto& c = p.clips[(size_t) ci];
                    if (c.kind == Clip::PatternClip && isPositiveAndBelow (c.pattern, (int) p.patterns.size())) { p.patterns[(size_t) c.pattern].name = n; c.name = {}; }
                    else c.name = n;
                });
            }), true);
        }
        else if (r == 2) showGainDialog (sel);
        else if (r == 3) matchLoudness (sel);
        else if (r == 4) forSel ([] (Clip& c) { c.reverse = ! c.reverse; });
        else if (r == 5) { if (onOpenPattern) onOpenPattern (st.project.clips[(size_t) ci].pattern); }
        else if (r == 6)
        {
            st.edit ([&] (Project& p)
            {
                auto& c = p.clips[(size_t) ci];
                if (! isPositiveAndBelow (c.pattern, (int) p.patterns.size())) return;
                Pattern np = p.patterns[(size_t) c.pattern];
                np.name = np.name + " (copy)";
                p.patterns.push_back (np);
                c.pattern = (int) p.patterns.size() - 1;
            });
        }
        else if (r == 7) forSel ([] (Clip& c) { const float v = c.points.empty() ? 0.5f : c.points.front().value; c.points = { { 0, v, 0 }, { c.length, v, 0 } }; });
        else if (r == 8) forSel ([] (Clip& c) { for (auto& p : c.points) p.value = 1.0f - p.value; });
        else if (r == 9) forSel ([] (Clip& c) { c.muted = ! c.muted; });
        else if (r == 10) sliceClip (ci, st.engine.position.load());
        else if (r == 11) duplicateSelection();
        else if (r == 12) deleteClips (sel);
        else if (r > 800 && r < 900)
        {
            st.checkpoint();
            st.edit ([&] (Project& p) { Takes::choose (p, ci, r - 800); });
            selected.clear();
            for (int i : Takes::siblings (st.project, ci)) if (! st.project.clips[(size_t) i].muted) selected.insert (i);
        }
        else if (r == 14)
        {
            std::vector<int> others;
            for (int i : Takes::siblings (st.project, ci)) if (i != ci) others.push_back (i);
            st.edit ([&] (Project& p) { p.clips[(size_t) ci].muted = false; });
            if (! others.empty()) deleteClips (others);
        }
        else if (r == 13) { if (onEditAudio) onEditAudio (st.project.clips[(size_t) ci].asset); }
        else if (r == 99) forSel ([] (Clip& c) { c.colour = Colour (0); });
        else if (r >= 100 && r < 108) forSel ([r] (Clip& c) { c.colour = col::channelColour (r - 100); });
        else if (r >= 300 && r <= 324) forSel ([r] (Clip& c) { c.pitch = (float) (r - 312); });
        else if (r >= 400 && r <= 600) forSel ([r] (Clip& c) { c.fadeIn = (r - 400) / 100.0; });
        else if (r >= 700 && r <= 900) forSel ([r] (Clip& c) { c.fadeOut = (r - 700) / 100.0; });
    }

    void showGainDialog (std::vector<int> sel)
    {
        auto* aw = new AlertWindow ("Clip gain", "Turn the selected audio clips up or down (dB).", MessageBoxIconType::NoIcon);
        const float cur = Decibels::gainToDecibels (st.project.clips[(size_t) sel.front()].gain);
        aw->addTextEditor ("db", String (cur, 1), "Gain in dB (-24 to +12)");
        aw->addButton ("Apply", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
        aw->enterModalState (true, ModalCallbackFunction::create ([this, sel, aw] (int r)
        {
            if (r != 1) return;
            const float d = jlimit (-24.0f, 12.0f, aw->getTextEditorContents ("db").getFloatValue());
            st.checkpoint();
            st.edit ([&] (Project& p) { for (int i : sel) if (isPositiveAndBelow (i, (int) p.clips.size()) && p.clips[(size_t) i].kind == Clip::AudioClip) p.clips[(size_t) i].gain = Decibels::decibelsToGain (d); });
        }), true);
    }

    void matchLoudness (std::vector<int> sel)
    {
        st.checkpoint();
        st.edit ([&] (Project& p)
        {
            for (int i : sel)
            {
                if (! isPositiveAndBelow (i, (int) p.clips.size())) continue;
                auto& c = p.clips[(size_t) i];
                if (c.kind != Clip::AudioClip || ! isPositiveAndBelow (c.asset, (int) p.assets.size())) continue;
                auto& b = p.assets[(size_t) c.asset]->buffer;
                double sum = 0; int n = 0;
                for (int ch = 0; ch < b.getNumChannels(); ++ch) for (int k = 0; k < b.getNumSamples(); k += 4) { const float v = b.getSample (ch, k); if (std::abs (v) > 0.003f) { sum += v * v; ++n; } }
                if (n == 0) continue;
                const double rms = std::sqrt (sum / n);
                c.gain = (float) jlimit (0.06, 4.0, Decibels::decibelsToGain (-18.0) / rms);
            }
        });
        if (st.notify) st.notify ("Selected clips set to the same loudness.");
    }

    // ------------------------------------------------------------ scrolling
    int totalTracksHeight() const { int h = 0; for (int t = 0; t < kNumPlaylistTracks; ++t) h += trackH (t); return h; }
    void updateScrollbars()
    {
        const double songEnd = jmax (st.project.songLengthSteps() + 64.0, 256.0);
        hbar.setRangeLimits (0, songEnd);
        hbar.setCurrentRange (scrollX, gridBounds().getWidth() / pxPerStep, dontSendNotification);
        vbar.setRangeLimits (0, totalTracksHeight());
        vbar.setCurrentRange (scrollY, gridBounds().getHeight(), dontSendNotification);
    }
    void scrollBarMoved (ScrollBar* b, double v) override
    {
        if (b == &hbar) { scrollX = v; xGlide.jump (v); } else { scrollY = v; yGlide.jump (v); }
        repaint();
    }
    void changeListenerCallback (ChangeBroadcaster*) override
    {
        if (st.remoteEpoch != seenEpoch) { seenEpoch = st.remoteEpoch; selected.clear(); }   // a collaborator changed clips: indices moved
        updateScrollbars(); repaint();
    }
    uint32 seenEpoch = 0;
    void timerCallback() override
    {
        // smooth scroll / zoom
        if (animating)
        {
            bool moving = false;
            if (zoomGlide.step()) { applyZoom(); moving = true; }
            if (xGlide.step()) { scrollX = xGlide.value; moving = true; }
            if (yGlide.step()) { scrollY = yGlide.value; moving = true; }
            if (moving) { updateScrollbars(); repaint(); }
            else { animating = false; startTimerHz (30); }
        }
        const bool p = st.engine.playing.load();
        if (p && st.engine.songMode)
        {
            const double before = scrollX;
            if (st.followPlayback) scrollToPlayhead();
            const float x = stepToX (st.engine.position.load());
            if (scrollX != before || liveTake != nullptr || lastHeadX < 0 || animating) { xGlide.jump (scrollX); repaint(); }
            else if ((int) x != (int) lastHeadX)
            {
                // only the playhead moved: repaint the two thin strips instead of the whole arrangement
                repaint ((int) lastHeadX - 8, 0, 16, getHeight());
                repaint ((int) x - 8, 0, 16, getHeight());
            }
            lastHeadX = x;
        }
        else
        {
            if (p != wasPlaying || liveTake != nullptr) repaint();
            lastHeadX = -1;
        }
        wasPlaying = p;
    }

    AppState& st;
    Tool tool = Draw;
    IconButton drawB { art::Pencil, "Draw tool (P): click to place the brush, drag to move, drag edges to resize, right-click deletes" },
               selB { art::Select, "Select tool (E): drag a box to select clips, then move or copy them" },
               sliceB { art::Slice, "Slice tool (C): click a clip to cut it in two" },
               muteB { art::Mute, "Mute tool (T): click clips to mute/unmute them" },
               delB { art::Delete, "Delete tool (D): click clips to delete them" },
               zoomIn { art::Plus, "Zoom in (Cmd + mouse wheel)" }, zoomOut { art::Zoom, "Zoom out (Cmd + mouse wheel)" };
    ComboBox snap;
    ScrollBar hbar { false }, vbar { true };
    PeakCache peaks;
    float pxPerStep = 9.0f;
    int baseTrackH = 58;
    double scrollX = 0, scrollY = 0;
    Drag drag;
    bool rightDrag = false, wasPlaying = false;
    Point<float> boxStart;
    Rectangle<int> boxSel;
    int hoverHeader = -1, toolTextX = 300;
    std::vector<Clip> clipboard;
    static constexpr int toolH = 30, rulerH = 22, headerW = 150, sbH = 10;
};

} // namespace zs
