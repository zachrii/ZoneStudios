// Zone Studios - Channel Rack: step sequencer rows, swing, velocity graph, channel settings
#pragma once
#include "AppState.h"
#include "Art.h"
#include "Presets.h"
#include "SamplerEditor.h"

namespace zs
{

// ------------------------------------------------------------------------------------------------ channel settings
class SoundEditor : public Component, private Timer
{
public:
    SoundEditor (AppState& s, int ch) : st (s), channel (ch)
    {
        auto& c = chan();
        addAndMakeVisible (title);
        title.setFont (zfont (16.0f, true)); title.setColour (Label::textColourId, col::accent);
        title.setText (c.name.toUpperCase(), dontSendNotification);
        if (c.type == InstType::Drum)
        {
            addAndMakeVisible (combo);
            for (int k = 0; k < (int) DrumKind::NumKinds; ++k) combo.addItem (drumName ((DrumKind) k), k + 1);
            combo.setSelectedId ((int) c.drum + 1, dontSendNotification);
            combo.onChange = [this] { st.edit ([this] (Project& p) { p.channels[(size_t) channel].drum = (DrumKind) (combo.getSelectedId() - 1); }, true); };
            knob ("ROOT", 24, 96, (float) c.rootNote, [this] (float v) { st.edit ([&] (Project& p) { setRoot (p, (int) v); }); });
        }
        else if (c.type == InstType::Synth)
        {
            addAndMakeVisible (combo); addAndMakeVisible (combo2);
            for (int i = 0; i < (int) synthPresets().size(); ++i) combo.addItem (synthPresets()[(size_t) i].name, i + 1);
            combo.setSelectedId (c.synthPreset + 1, dontSendNotification);
            combo.onChange = [this]
            {
                st.edit ([this] (Project& p) { auto& cc = p.channels[(size_t) channel]; cc.synthPreset = combo.getSelectedId() - 1; cc.synth = synthPresets()[(size_t) cc.synthPreset].p; });
                st.engine.updateSynthParams (channel); refreshKnobs();
            };
            combo2.addItemList ({ "Saw", "Square", "Sine", "Supersaw", "Triangle", "FM", "Wavetable" }, 1);
            combo2.setSelectedId (c.synth.wave + 1, dontSendNotification);
            combo2.onChange = [this] { synth ([this] (SynthParams& sp) { sp.wave = combo2.getSelectedId() - 1; }); engineKnobs(); };
            setHelp (combo2, "Oscillator: classic shapes, FM (bells, e-pianos, growls) or Wavetable (morphing shapes)");
            knob ("ATTACK", 0.001f, 3.0f, c.synth.attack, [this] (float v) { synth ([v] (SynthParams& sp) { sp.attack = v; }); }, 0.2f);
            knob ("DECAY", 0.01f, 3.0f, c.synth.decay, [this] (float v) { synth ([v] (SynthParams& sp) { sp.decay = v; }); }, 0.4f);
            knob ("SUSTAIN", 0, 1, c.synth.sustain, [this] (float v) { synth ([v] (SynthParams& sp) { sp.sustain = v; }); });
            knob ("RELEASE", 0.01f, 4.0f, c.synth.release, [this] (float v) { synth ([v] (SynthParams& sp) { sp.release = v; }); }, 0.4f);
            knob ("BRIGHT", 80, 16000, c.synth.cutoff, [this] (float v) { synth ([v] (SynthParams& sp) { sp.cutoff = v; }); }, 2000);
            knob ("RESO", 0, 1, c.synth.resonance, [this] (float v) { synth ([v] (SynthParams& sp) { sp.resonance = v; }); });
            knob ("WIDTH", 0, 1, c.synth.detune, [this] (float v) { synth ([v] (SynthParams& sp) { sp.detune = v; }); });
            knob ("OCTAVE", -3, 3, (float) c.synth.octave, [this] (float v) { synth ([v] (SynthParams& sp) { sp.octave = (int) v; }); }, 0, 1);
            knob ("GLIDE", 0.005f, 0.5f, c.synth.glide, [this] (float v) { synth ([v] (SynthParams& sp) { sp.glide = v; }); }, 0.08f);
        }
        else
        {
            addAndMakeVisible (loadB); addAndMakeVisible (revB); addAndMakeVisible (shotB);
            loadB.setButtonText ("LOAD SAMPLE...");
            loadB.onClick = [this]
            {
                chooser = std::make_unique<FileChooser> ("Choose a sample", Packs::root(), "*.wav;*.aif;*.aiff;*.mp3;*.flac");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
                {
                    if (fc.getResult().existsAsFile())
                        st.edit ([&] (Project& p) { auto& cc = p.channels[(size_t) channel]; cc.samplePath = fc.getResult().getFullPathName(); cc.name = fc.getResult().getFileNameWithoutExtension(); }, true);
                    repaint();
                });
            };
            revB.setButtonText ("REVERSE"); shotB.setButtonText ("ONE-SHOT");
            revB.setToggleState (c.sampler.reverse, dontSendNotification); shotB.setToggleState (c.sampler.oneShot, dontSendNotification);
            revB.onClick = [this] { sampler ([this] (SamplerParams& sp) { sp.reverse = revB.getToggleState(); }); };
            shotB.onClick = [this] { sampler ([this] (SamplerParams& sp) { sp.setFollowNoteLength (! shotB.getToggleState()); }); };
            knob ("PITCH", -24, 24, c.sampler.pitch, [this] (float v) { sampler ([v] (SamplerParams& sp) { sp.pitch = v; }); }, 0, 1, true);
            knob ("ROOT", 24, 96, (float) c.rootNote, [this] (float v) { st.edit ([&] (Project& p) { setRoot (p, (int) v); }, true); }, 0, 1);
        }
        knob ("VOLUME", 0, 1, c.volume, [this] (float v) { st.edit ([&] (Project& p) { p.channels[(size_t) channel].volume = v; }); });
        knob ("PAN", -1, 1, c.pan, [this] (float v) { st.edit ([&] (Project& p) { p.channels[(size_t) channel].pan = v; }); }, 0, 0, true);
        baseKnobs = knobs.size();
        if (c.type == InstType::Synth) engineKnobs();
        setSize (560, 100 + ((knobs.size() + 5) / 6) * 92);
        startTimerHz (10);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (col::bg);
        ColourGradient gr (tok::surface3, 0, 0, col::bg, 0, 60, false); g.setGradientFill (gr); g.fillRect (0, 0, getWidth(), 60);
        if (chan().type == InstType::Sampler)
        {
            g.setColour (col::dim); g.setFont (zfont (12.0f));
            g.drawText (File (chan().samplePath).getFileName(), 180, 44, getWidth() - 190, 20, Justification::centredLeft);
        }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 10);
        auto top = r.removeFromTop (30);
        title.setBounds (top.removeFromLeft (200));
        if (combo.isVisible()) { combo.setBounds (top.removeFromLeft (170)); top.removeFromLeft (8); }
        if (combo2.isVisible()) combo2.setBounds (top.removeFromLeft (120));
        if (loadB.isVisible()) { loadB.setBounds (top.removeFromLeft (130)); top.removeFromLeft (6); revB.setBounds (top.removeFromLeft (90)); top.removeFromLeft (6); shotB.setBounds (top.removeFromLeft (90)); }
        r.removeFromTop (30);
        const int cw = r.getWidth() / 6;
        for (int i = 0; i < knobs.size(); ++i)
        {
            Rectangle<int> cell (r.getX() + (i % 6) * cw, r.getY() + (i / 6) * 92, cw, 90);
            labels[i]->setBounds (cell.removeFromTop (16));
            values[i]->setBounds (cell.removeFromBottom (16));
            knobs[i]->setBounds (cell.withSizeKeepingCentre (54, 54));
        }
    }

private:
    // a project can have no channels at all (Empty template): hand out a spare one until this window closes
    Channel& chan() { if (st.project.channels.empty()) { static Channel none; return none; } return st.project.channels[(size_t) jlimit (0, (int) st.project.channels.size() - 1, channel)]; }
    void setRoot (Project& p, int v)
    {
        auto& cc = p.channels[(size_t) channel];
        const int d = v - cc.rootNote; cc.rootNote = v;
        for (auto& pat : p.patterns) if (auto* notes = pat.channelNotes (channel)) for (auto& n : pat.forChannel (channel)) { n.pitch += d; ignoreUnused (notes); }
    }
    void synth (std::function<void (SynthParams&)> fn) { st.edit ([&] (Project& p) { fn (p.channels[(size_t) channel].synth); }); st.engine.updateSynthParams (channel); }
    void sampler (std::function<void (SamplerParams&)> fn) { st.edit ([&] (Project& p) { fn (p.channels[(size_t) channel].sampler); }); st.engine.updateSynthParams (channel); }
    void knob (const String& name, float lo, float hi, float v, std::function<void (float)> fn, float skewCentre = 0, float interval = 0, bool bip = false)
    {
        auto* k = knobs.add (new MiniKnob (bip || (lo < 0 && hi > 0)));
        k->setRange (lo, hi, interval);
        if (skewCentre > lo && skewCentre < hi) k->setSkewFactorFromMidPoint (skewCentre);
        k->setValue (v, dontSendNotification);
        k->onValueChange = [k, fn] { fn ((float) k->getValue()); };
        k->onDragStart = [this] { st.checkpoint(); };
        addAndMakeVisible (k);
        auto* l = labels.add (new Label ({}, name)); l->setJustificationType (Justification::centred); l->setFont (zfont (11.0f, true)); l->setColour (Label::textColourId, col::dim); addAndMakeVisible (l);
        auto* vl = values.add (new Label()); vl->setJustificationType (Justification::centred); vl->setFont (zfont (11.0f)); addAndMakeVisible (vl);
    }
    // extra knobs for the FM / wavetable engines (only shown when that engine is picked)
    void engineKnobs()
    {
        while (knobs.size() > baseKnobs) { knobs.removeLast(); labels.removeLast(); values.removeLast(); }
        const auto& sp = chan().synth;
        if (sp.wave == SynthParams::kFM)
        {
            knob ("FM RATIO", 0.5f, 12.0f, sp.fmRatio, [this] (float v) { synth ([v] (SynthParams& s) { s.fmRatio = v; }); }, 2.0f, 0.5f);
            knob ("FM AMOUNT", 0, 10, sp.fmIndex, [this] (float v) { synth ([v] (SynthParams& s) { s.fmIndex = v; }); }, 2.5f);
            knob ("FM DECAY", 0.01f, 4.0f, sp.fmDecay, [this] (float v) { synth ([v] (SynthParams& s) { s.fmDecay = v; }); }, 0.4f);
            knob ("FEEDBACK", 0, 1, sp.fmFeedback, [this] (float v) { synth ([v] (SynthParams& s) { s.fmFeedback = v; }); });
        }
        else if (sp.wave == SynthParams::kWavetable)
        {
            knob ("WT POSITION", 0, 1, sp.wtPos, [this] (float v) { synth ([v] (SynthParams& s) { s.wtPos = v; }); });
            knob ("WT LFO RATE", 0.02f, 10.0f, sp.wtLfoRate, [this] (float v) { synth ([v] (SynthParams& s) { s.wtLfoRate = v; }); }, 0.8f);
            knob ("WT LFO DEPTH", 0, 1, sp.wtLfoDepth, [this] (float v) { synth ([v] (SynthParams& s) { s.wtLfoDepth = v; }); });
        }
        setSize (560, 100 + ((knobs.size() + 5) / 6) * 92);
        resized();
    }
    void refreshKnobs()
    {
        auto& sp = chan().synth;
        const float vals[] = { sp.attack, sp.decay, sp.sustain, sp.release, sp.cutoff, sp.resonance, sp.detune, (float) sp.octave, sp.glide };
        for (int i = 0; i < 9 && i < knobs.size(); ++i) knobs[i]->setValue (vals[i], dontSendNotification);
        combo2.setSelectedId (sp.wave + 1, dontSendNotification);
        engineKnobs();
    }
    void timerCallback() override
    {
        for (int i = 0; i < knobs.size(); ++i)
        {
            const double v = knobs[i]->getValue();
            values[i]->setText (std::abs (v) >= 100 ? String ((int) v) : String (v, std::abs (v) < 1 ? 3 : 1), dontSendNotification);
        }
    }

    AppState& st; int channel;
    Label title;
    ComboBox combo, combo2;
    TextButton loadB; ToggleButton revB, shotB;
    OwnedArray<MiniKnob> knobs; OwnedArray<Label> labels, values;
    int baseKnobs = 0;
    std::unique_ptr<FileChooser> chooser;
};

// ------------------------------------------------------------------------------------------------ the rack
class ChannelRack : public Component, public DragAndDropTarget, public FileDragAndDropTarget, private ChangeListener, private Timer, private ScrollBar::Listener
{
public:
    std::function<void (int)> onOpenPianoRoll;
    std::function<void (AutoTarget, const String&, float)> onAutomate;

    explicit ChannelRack (AppState& s) : st (s)
    {
        addChildComponent (stepBar); addChildComponent (rowBar);
        stepBar.addListener (this); rowBar.addListener (this);
        stepBar.setAutoHide (false); rowBar.setAutoHide (false);
        setHelp (stepBar, "Scroll through the steps of a long pattern (or Shift + mouse wheel)");
        addAndMakeVisible (addB);
        addB.setComponentID ("addSound");
        setHelp (addB, "Add a new sound: drums, synths or your own sample");
        addB.onClick = [this] { showAddMenu(); };
        addAndMakeVisible (lenBox);
        lenBox.addItemList ({ "1 bar", "2 bars", "4 bars", "8 bars" }, 1);
        lenBox.onChange = [this] { const int bars[] = { 1, 2, 4, 8 }; st.edit ([&] (Project&) { st.currentPattern().lengthSteps = bars[lenBox.getSelectedId() - 1] * kStepsPerBar; }); };
        setHelp (lenBox, "Pattern length");
        addAndMakeVisible (swing);
        swing.setRange (0, 1); swing.onValueChange = [this] { st.edit ([this] (Project& p) { p.swing = (float) swing.getValue(); }); };
        swing.onDragStart = [this] { st.checkpoint(); };
        setHelp (swing, "Swing: pushes every second 16th note late for a bouncier groove");
        addAndMakeVisible (graphB);
        graphB.setClickingTogglesState (true);
        graphB.onClick = [this] { resized(); repaint(); };
        addAndMakeVisible (clearB);
        clearB.setButtonText ("CLEAR");
        setHelp (clearB, "Remove every step in this pattern");
        clearB.onClick = [this] { st.checkpoint(); st.edit ([this] (Project&) { for (auto& v : st.currentPattern().notes) v.clear(); }); };
        addChildComponent (graphModeBox);
        graphModeBox.addItemList ({ "Velocity", "Pan", "Pitch", "Note length", "Probability", "Fine pitch", "Mod X (cutoff)", "Mod Y (resonance)", "Shift (timing)" }, 1);
        graphModeBox.setSelectedId (1, dontSendNotification);
        graphModeBox.onChange = [this] { graphMode = graphModeBox.getSelectedId() - 1; repaint(); };
        setHelp (graphModeBox, "What the graph edits for each step. Probability = chance it plays each loop. Mod X / Y = per-step filter cutoff / resonance. Shift = play the step a little late. Right-click a bar to reset it.");
        st.addChangeListener (this);
        startTimerHz (24);
    }
    ~ChannelRack() override { st.removeChangeListener (this); }

    void paint (Graphics& g) override
    {
        // the window may have grown (or channels were removed): never leave the last rows scrolled past the bottom
        scrollRows = jlimit (0, jmax (0, (int) st.project.channels.size() - visibleRows()), scrollRows);
        g.fillAll (tok::surface1);
        auto head = getLocalBounds().removeFromTop (headH);
        ColourGradient tg (tok::surface3, 0, 0, tok::surface1, 0, (float) headH, false);
        g.setGradientFill (tg); g.fillRect (head);
        g.setColour (col::dim); g.setFont (zfont (10.5f, true));
        g.drawText ("SWING", swing.getX() - 44, 0, 42, headH, Justification::centredRight);
        auto& pat = st.currentPattern();
        const int steps = pat.lengthSteps, armed = st.selectedChannel;
        const int playStep = st.engine.playing && ! st.engine.songMode ? (int) st.engine.position.load() : -1;
        for (int c = 0; c < (int) st.project.channels.size(); ++c)
        {
            auto row = rowRect (c);
            if (row.getBottom() < headH || row.getY() > rowsBottom()) continue;
            auto& ch = st.project.channels[(size_t) c];
            // row background
            g.setColour (c % 2 ? tok::surface1 : tok::surface1); g.fillRect (row);
            // mute led (green ring = solo)
            auto led = Rectangle<float> ((float) row.getX() + 6, row.getCentreY() - 6.0f, 12, 12);
            g.setColour (ch.mute ? tok::border : tok::good); g.fillEllipse (led);
            g.setColour (ch.solo ? col::good : Colours::black); g.drawEllipse (led, ch.solo ? 2.0f : 1.0f);
            // pan + volume knobs
            drawKnob (g, panKnobRect (row), (ch.pan + 1) * 0.5f, true);
            drawKnob (g, volKnobRect (row), ch.volume, false);
            // insert number
            auto ins = Rectangle<float> ((float) row.getX() + 84, row.getY() + 6.0f, 26, row.getHeight() - 12.0f);
            g.setColour (tok::surface2); g.fillRoundedRectangle (ins, 3);
            g.setColour (col::dim); g.setFont (zfont (11.0f, true)); g.drawText (ch.mixerTrack > 0 ? String (ch.mixerTrack) : "M", ins.toNearestInt(), Justification::centred);
            // name button
            auto nm = Rectangle<float> ((float) row.getX() + 114, row.getY() + 4.0f, nameW - 6.0f, row.getHeight() - 8.0f);
            if (tok::anaconda)
            {
                ColourGradient ng (ch.colour.withMultipliedBrightness (c == armed ? 0.9f : 0.55f), nm.getX(), nm.getY(), Colour (0xff1a0507), nm.getRight(), nm.getBottom(), false);
                g.setGradientFill (ng); g.fillRoundedRectangle (nm, 4);
                g.saveState(); Path np; np.addRoundedRectangle (nm, 4); g.reduceClipRegion (np); art::tiledFill (g, 2, 0.3f); g.fillRect (nm); g.restoreState();
                g.setColour (c == armed ? col::accent : Colours::black.withAlpha (0.7f)); g.drawRoundedRectangle (nm, 4, c == armed ? 1.6f : 1.0f);
            }
            else if (tok::coil)
            {
                auto shape = coil::leaf (nm, 10.0f);
                ColourGradient ng (ch.colour.withAlpha (c == armed ? 0.55f : 0.28f), nm.getX(), 0, tok::surface2, nm.getRight(), 0, false); g.setColour (tok::surface2); g.fillPath (shape); g.setGradientFill (ng); g.fillPath (shape);
                g.setColour (c == armed ? col::accent : tok::border); g.strokePath (shape, PathStrokeType (c == armed ? 1.6f : 1.0f));
            }
            else
            {
                g.setColour (c == armed ? tok::surface4 : tok::surface3); g.fillRoundedRectangle (nm, tok::radiusSm);
                g.setColour (ch.colour); g.fillRoundedRectangle (nm.getX() + 1, nm.getY() + 3, 3.0f, nm.getHeight() - 6, 1.5f);
                g.setColour (c == armed ? col::accent : tok::border); g.drawRoundedRectangle (nm.reduced (0.5f), tok::radiusSm, c == armed ? 1.5f : 1.0f);
            }
            const bool dead = ch.type == InstType::Plugin && ch.plugin == nullptr;
            g.setColour (dead ? col::dim : col::text); g.setFont (zfont (12.5f, true));
            g.drawText (ch.name, nm.reduced (8, 0).withTrimmedRight (dead ? 14 : 0).toNearestInt(), Justification::centredLeft, true);
            if (dead)   // not loaded: "!" = didn't start / not installed (hover shows why), "..." = still starting
            {
                g.setColour (ch.pluginError.isNotEmpty() ? col::accent : col::dim); g.setFont (zfont (12.0f, true));
                g.drawText (ch.pluginError.isNotEmpty() ? "!" : "...", nm.withTrimmedRight (5).withLeft (nm.getRight() - 18).toNearestInt(), Justification::centredRight);
            }
            // selected LED
            auto sel = Rectangle<float> (nm.getRight() + 3, row.getCentreY() - 4.0f, 6, 8);
            g.setColour (c == armed ? col::good : tok::surface3); g.fillRoundedRectangle (sel, 2);
            // steps or mini preview
            const auto* notes = pat.channelNotes (c);
            if (notes != nullptr && ! isStepLike (*notes, ch.rootNote))
            {
                auto pr = Rectangle<float> ((float) stepX0(), row.getY() + 4.0f, (float) (stepW() * jmin (steps, visibleSteps())), row.getHeight() - 8.0f);
                g.setColour (tok::surface2); g.fillRoundedRectangle (pr, 3);
                int lo = 127, hi = 0; for (auto& n : *notes) { lo = jmin (lo, n.pitch); hi = jmax (hi, n.pitch); }
                const float range = (float) jmax (8, hi - lo + 1);
                g.setColour (ch.colour.brighter (0.3f));
                bool hintFits = true;
                for (auto& n : *notes)
                {
                    const double s = n.start - firstStep;
                    if (s < 0 || s >= visibleSteps()) continue;
                    const float nx = pr.getX() + (float) (s * stepW()), nw = jmin (pr.getRight() - nx, jmax (2.0f, (float) (n.length * stepW()) - 1));
                    if (nw <= 0) continue;
                    if (nx + nw > pr.getRight() - 170.0f) hintFits = false;
                    g.fillRect (nx, pr.getBottom() - 3 - (n.pitch - lo + 0.5f) / range * (pr.getHeight() - 6), nw, 3.0f);
                }
                if (hintFits) { g.setColour (col::dim); g.setFont (zfont (10.0f)); g.drawText ("piano roll - double-click to edit", pr.reduced (6, 2).toNearestInt(), Justification::topRight); }
            }
            else
                for (int s = 0; s < visibleSteps() && firstStep + s < steps; ++s)
                {
                    const auto r = stepRect (c, s);
                    const int abs = firstStep + s;
                    const bool on = stepOn (c, abs);
                    const bool altBeat = (abs / 4) % 2 == 1;
                    Colour base = on ? ch.colour : (altBeat ? tok::surface4 : tok::surface3);
                    if (abs == playStep) base = on ? base.brighter (0.6f) : base.brighter (0.25f);
                    if (tok::coil)
                    {
                        // each step is a scale; a hit lights it and its height inside shows the velocity
                        auto sc = coil::scale (r.expanded (0.5f, 1.0f)); float vel = 0; if (on) { vel = 0.8f; for (auto& n : *notes) if ((int) std::floor (n.start + 1e-9) == abs) vel = n.velocity; }
                        g.setColour (altBeat ? tok::surface4 : tok::surface3); if (abs == playStep) g.setColour (tok::borderStrong); g.fillPath (sc);
                        if (on)
                        {
                            Graphics::ScopedSaveState ss (g); g.reduceClipRegion (sc);
                            ColourGradient lg ((abs == playStep ? base.brighter (0.5f) : ch.colour).brighter (0.3f), 0, r.getY(), ch.colour.darker (0.25f), 0, r.getBottom(), false); g.setGradientFill (lg);
                            g.fillRect (r.expanded (1).withTop (r.getBottom() + 1 - (r.getHeight() + 2) * jlimit (0.25f, 1.0f, 0.15f + vel * 0.85f)));
                            g.setColour (Colours::white.withAlpha (0.28f)); g.drawLine (r.getCentreX(), r.getY() + 3, r.getCentreX(), r.getBottom() - 5, 1.0f);
                        }
                        g.setColour (on ? ch.colour.brighter (0.5f).withAlpha (0.8f) : tok::border); g.strokePath (sc, PathStrokeType (1.0f));
                        continue;
                    }
                    ColourGradient sg (base.brighter (on ? 0.25f : 0.08f), r.getX(), r.getY(), base.darker (on ? 0.35f : 0.2f), r.getX(), r.getBottom(), false);
                    g.setGradientFill (sg); g.fillRoundedRectangle (r, 3);
                    if (on)
                    {
                        float vel = 0.8f; for (auto& n : *notes) if ((int) std::floor (n.start + 1e-9) == abs) vel = n.velocity;
                        g.setColour (Colours::white.withAlpha (0.18f + 0.4f * vel)); g.fillRoundedRectangle (r.withHeight (3).translated (0, 2).reduced (3, 0), 1);
                    }
                    g.setColour (Colours::black.withAlpha (0.7f)); g.drawRoundedRectangle (r, 3, 1);
                }
        }
        // add-row hint
        if (st.project.channels.empty())
        {
            g.setColour (col::dim); g.setFont (zfont (14.0f));
            g.drawText ("No sounds yet - press  + ADD SOUND  or drag sounds in from the Browser", getLocalBounds().withTrimmedTop (headH), Justification::centred);
        }
        // graph editor
        if (graphB.getToggleState())
        {
            auto gr = graphRect();
            g.setColour (tok::surface0); g.fillRect (gr);
            g.setColour (col::line); g.drawHorizontalLine (gr.getY(), 0, (float) getWidth());
            const int c = st.selectedChannel;
            const bool bip = graphMode == 1 || graphMode == 2 || graphMode == 5 || graphMode == 6;
            const float top = (float) gr.getY() + 6, bottom = (float) gr.getBottom() - 4, mid = (top + bottom) * 0.5f;
            if (bip) { g.setColour (col::line); g.drawHorizontalLine ((int) mid, (float) stepX0(), (float) getWidth()); }
            const int root = isPositiveAndBelow (c, (int) st.project.channels.size()) ? st.project.channels[(size_t) c].rootNote : 60;
            if (const auto* notes = pat.channelNotes (c))
                for (auto& n : *notes)
                {
                    const double s = std::floor (n.start + 1e-9) - firstStep;
                    if (s < 0 || s >= visibleSteps()) continue;
                    const float x = (float) (stepX0() + s * stepW()) + 3, w = (float) stepW() - 8;
                    const float v = graphValue (n, root);
                    g.setColour (col::accent);
                    if (bip) { const float y = bottom - v * (bottom - top); g.fillRect (x, jmin (y, mid), w, std::abs (y - mid) + 1); g.setColour (col::bone); g.fillRect (x, y - 1, w, 2.0f); }
                    else { const float h = (bottom - top) * v; g.fillRect (x, bottom - h, w, h); g.setColour (col::bone); g.fillRect (x, bottom - h, w, 2.0f); }
                    if (graphMode == 5 && std::abs (n.fine) > 0.5f) { g.setColour (col::text); g.setFont (zfont (9.5f)); g.drawText ((n.fine > 0 ? "+" : "") + String (roundToInt (n.fine)), (int) x - 6, (int) top - 2, (int) w + 12, 12, Justification::centred); }
                    if (graphMode == 8 && n.start - std::floor (n.start + 1e-9) > 0.01) { g.setColour (col::text); g.setFont (zfont (9.5f)); g.drawText (String (roundToInt ((n.start - std::floor (n.start + 1e-9)) * 100)) + "%", (int) x - 6, (int) top - 2, (int) w + 12, 12, Justification::centred); }
                    if (graphMode == 2 && n.pitch != root) { g.setColour (col::text); g.setFont (zfont (9.5f)); g.drawText ((n.pitch > root ? "+" : "") + String (n.pitch - root), (int) x - 4, (int) top - 2, (int) w + 8, 12, Justification::centred); }
                }
        }
        // page indicator (next to the step scrollbar)
        if (pat.lengthSteps > visibleSteps())
        {
            if (! graphB.getToggleState()) { g.setColour (tok::surface1); g.fillRect (0, getHeight() - 16, stepX0() - 4, 16); }      // never over the last row's name
            g.setColour (col::dim); g.setFont (zfont (10.5f));
            g.drawText ("steps " + String (firstStep + 1) + "-" + String (jmin (pat.lengthSteps, firstStep + visibleSteps())) + " of " + String (pat.lengthSteps),
                        6, getHeight() - 14, stepX0() - 12, 12, Justification::centredRight);
        }
        syncScrollbars();
    }
    // real scrollbars: steps (when the pattern is longer than fits) and channels (when there are more than fit)
    void syncScrollbars()
    {
        const int len = st.currentPattern().lengthSteps, rows = (int) st.project.channels.size();
        stepBar.setVisible (len > visibleSteps());
        stepBar.setRangeLimits (0, len, dontSendNotification); stepBar.setCurrentRange (firstStep, visibleSteps(), dontSendNotification);
        rowBar.setVisible (rows > visibleRows());
        rowBar.setRangeLimits (0, rows, dontSendNotification); rowBar.setCurrentRange (scrollRows, visibleRows(), dontSendNotification);
    }
    void scrollBarMoved (ScrollBar* b, double v) override
    {
        if (b == &stepBar) firstStep = jlimit (0, jmax (0, st.currentPattern().lengthSteps - visibleSteps()), (int) std::round (v / 4.0) * 4);
        else scrollRows = jlimit (0, jmax (0, (int) st.project.channels.size() - visibleRows()), (int) std::round (v));
        repaint();
    }
    ScrollBar stepBar { false }, rowBar { true };

    void resized() override
    {
        auto h = getLocalBounds().removeFromTop (headH).reduced (6, 4);
        addB.setBounds (h.removeFromLeft (120)); h.removeFromLeft (8);
        lenBox.setBounds (h.removeFromLeft (90)); h.removeFromLeft (8);
        clearB.setBounds (h.removeFromLeft (70)); h.removeFromLeft (8);
        graphB.setBounds (h.removeFromRight (h.getHeight() + 4)); h.removeFromRight (4);
        graphModeBox.setBounds (h.removeFromRight (110)); h.removeFromRight (8);
        graphModeBox.setVisible (graphB.getToggleState());
        swing.setBounds (h.removeFromRight (h.getHeight() + 4));
        firstStep = jmin (firstStep, jmax (0, st.currentPattern().lengthSteps - visibleSteps()));
        stepBar.setBounds (stepX0(), getHeight() - 13, getWidth() - stepX0() - 16, 12);
        rowBar.setBounds (getWidth() - 13, headH, 12, getHeight() - headH - 14);
        syncScrollbars();
    }

    // ------------------------------------------------------------ mouse
    void mouseDown (const MouseEvent& e) override
    {
        if (graphB.getToggleState() && graphRect().contains (e.getPosition())) { st.checkpoint(); graphDrag (e); return; }
        const int c = rowAt (e.y);
        if (c < 0) return;
        auto row = rowRect (c);
        auto& ch = st.project.channels[(size_t) c];
        if (e.x < row.getX() + 22)
        {
            if (e.mods.isPopupMenu() || e.mods.isCommandDown()) st.edit ([c] (Project& p) { p.channels[(size_t) c].solo = ! p.channels[(size_t) c].solo; });
            else st.edit ([c] (Project& p) { p.channels[(size_t) c].mute = ! p.channels[(size_t) c].mute; });
            return;
        }
        if (panKnobRect (row).expanded (2).contains (e.position) || volKnobRect (row).expanded (2).contains (e.position))
        {
            knobDrag = panKnobRect (row).expanded (2).contains (e.position) ? 1 : 2; knobRow = c;
            knobStart = knobDrag == 1 ? ch.pan : ch.volume;
            st.checkpoint();
            if (e.getNumberOfClicks() > 1) st.edit ([this, c] (Project& p) { if (knobDrag == 1) p.channels[(size_t) c].pan = 0; else p.channels[(size_t) c].volume = 0.8f; });
            return;
        }
        if (e.x >= row.getX() + 80 && e.x < row.getX() + 112) { insertMenu (c); return; }
        if (e.x >= row.getX() + 112 && e.x < stepX0() - 4)
        {
            st.selectChannel (c);
            if (e.mods.isPopupMenu()) showChannelMenu (c);
            else st.engine.previewNote (c, ch.rootNote);
            return;
        }
        if (e.x >= stepX0())
        {
            const auto* notes = st.currentPattern().channelNotes (c);
            if (notes != nullptr && ! isStepLike (*notes, ch.rootNote)) { if (e.getNumberOfClicks() > 1 && onOpenPianoRoll) { st.selectChannel (c); onOpenPianoRoll (c); } return; }
            const int s = firstStep + (e.x - stepX0()) / stepW();
            if (s >= st.currentPattern().lengthSteps) return;
            st.checkpoint();
            paintValue = e.mods.isPopupMenu() ? false : ! stepOn (c, s);
            paintRow = c;
            setStep (c, s, paintValue);
            if (paintValue) st.engine.previewNote (c, ch.rootNote, 0.8f);
        }
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (graphB.getToggleState() && graphRect().contains (e.getMouseDownPosition())) { graphDrag (e); return; }
        if (knobDrag > 0)
        {
            const float d = -e.getDistanceFromDragStartY() / 150.0f * (knobDrag == 1 ? 2.0f : 1.0f);
            st.edit ([&] (Project& p)
            {
                auto& cc = p.channels[(size_t) knobRow];
                if (knobDrag == 1) cc.pan = jlimit (-1.0f, 1.0f, knobStart + d); else cc.volume = jlimit (0.0f, 1.0f, knobStart + d);
            });
            return;
        }
        if (paintRow < 0 || e.x < stepX0()) return;
        const int s = firstStep + (e.x - stepX0()) / stepW();
        if (s < 0 || s >= st.currentPattern().lengthSteps) return;
        if (stepOn (paintRow, s) != paintValue) setStep (paintRow, s, paintValue);
    }
    void mouseUp (const MouseEvent&) override { paintRow = -1; knobDrag = 0; }
    void mouseDoubleClick (const MouseEvent& e) override
    {
        const int c = rowAt (e.y);
        if (c < 0) return;
        if (e.x >= rowRect (c).getX() + 112 && e.x < stepX0() - 4) openSettings (c);
    }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override
    {
        const int len = st.currentPattern().lengthSteps;
        if (len > visibleSteps() && (std::abs (w.deltaX) > std::abs (w.deltaY) * 0.5f || ModifierKeys::currentModifiers.isShiftDown()))
            firstStep = jlimit (0, len - visibleSteps(), firstStep + ((w.deltaX != 0 ? w.deltaX : w.deltaY) < 0 ? 4 : -4));
        else
            scrollRows = jlimit (0, jmax (0, (int) st.project.channels.size() - visibleRows()), scrollRows + (w.deltaY < 0 ? 1 : -1));
        repaint();
    }

    // ------------------------------------------------------------ drops
    bool isInterestedInDragSource (const SourceDetails& d) override { const auto s = d.description.toString(); return s.startsWith ("file:") || s.startsWith ("synth:"); }
    void itemDropped (const SourceDetails& d) override
    {
        const auto s = d.description.toString();
        if (s.startsWith ("synth:")) { st.addChannel (AppState::makeSynth (s.fromFirstOccurrenceOf ("synth:", false, false).getIntValue())); return; }
        const File f (s.fromFirstOccurrenceOf ("file:", false, false));
        st.useSound (f);
        dropFile (f, d.localPosition.y);
    }
    bool isInterestedInFileDrag (const StringArray&) override { return true; }
    void filesDropped (const StringArray& files, int, int y) override { for (auto& f : files) dropFile (File (f), y); }

private:
    void dropFile (const File& f, int y)
    {
        if (! f.existsAsFile()) return;
        const int c = rowAt (y);
        if (c >= 0 && st.project.channels[(size_t) c].type == InstType::Sampler)
        {
            st.edit ([&] (Project& p) { auto& ch = p.channels[(size_t) c]; ch.samplePath = f.getFullPathName(); ch.name = AppState::makeSampler (f).name; }, true);
            return;
        }
        st.addChannel (AppState::makeSampler (f));
    }

    // ------------------------------------------------------------ geometry
    static constexpr int headH = 34, rowH = 34, nameW = 128;
    int stepX0() const { return 114 + nameW + 14; }
    int visibleSteps() const { return jmax (4, (getWidth() - stepX0() - 8) / 24 / 4 * 4); }
    int stepW() const { return jmin (34, (getWidth() - stepX0() - 8) / jmin (visibleSteps(), jmax (16, st.currentPattern().lengthSteps))); }
    int rowsBottom() const { return graphB.getToggleState() ? graphRect().getY() : getHeight() - 18; }
    int visibleRows() const { return jmax (1, (rowsBottom() - headH) / rowH); }
    Rectangle<int> rowRect (int c) const { return { 0, headH + (c - scrollRows) * rowH, getWidth(), rowH - 1 }; }
    int rowAt (int y) const { if (y < headH || y > rowsBottom()) return -1; const int c = (y - headH) / rowH + scrollRows; return isPositiveAndBelow (c, (int) st.project.channels.size()) ? c : -1; }
    Rectangle<float> stepRect (int c, int s) const
    {
        const auto row = rowRect (c);
        const int gap = (s % 4 == 3) ? 4 : 1;
        return { (float) (stepX0() + s * stepW()), row.getY() + 5.0f, (float) (stepW() - gap - 1), row.getHeight() - 10.0f };
    }
    Rectangle<int> graphRect() const { return { 0, getHeight() - 110, getWidth(), 110 }; }
    static Rectangle<float> panKnobRect (Rectangle<int> row) { return { (float) row.getX() + 26, row.getCentreY() - 11.0f, 22, 22 }; }
    static Rectangle<float> volKnobRect (Rectangle<int> row) { return { (float) row.getX() + 54, row.getCentreY() - 11.0f, 22, 22 }; }
    static void drawKnob (Graphics& g, Rectangle<float> r, float v, bool bipolar)
    {
        const float a0 = MathConstants<float>::pi * 1.25f, a1 = MathConstants<float>::pi * 2.75f;
        const float ang = a0 + jlimit (0.0f, 1.0f, v) * (a1 - a0), cx = r.getCentreX(), cy = r.getCentreY(), rad = r.getWidth() * 0.5f - 1;
        if (tok::coil)
        {
            Path bed; bed.addCentredArc (cx, cy, rad - 1, rad - 1, 0, a0, a1, true); g.setColour (tok::surface4); g.strokePath (bed, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
            coil::ring (g, cx, cy, rad - 1, bipolar ? (a0 + a1) * 0.5f : a0, ang, 4.0f, bipolar ? tok::bone : col::accent); return;
        }
        ColourGradient body (tok::border, cx, r.getY(), tok::surface1, cx, r.getBottom(), false);
        g.setGradientFill (body); g.fillEllipse (r.reduced (3));
        Path track; track.addCentredArc (cx, cy, rad, rad, 0, a0, a1, true);
        g.setColour (tok::surface3); g.strokePath (track, PathStrokeType (2.0f));
        const float from = bipolar ? (a0 + a1) * 0.5f : a0;
        Path val; val.addCentredArc (cx, cy, rad, rad, 0, jmin (from, ang), jmax (from, ang), true);
        g.setColour (col::accent); g.strokePath (val, PathStrokeType (2.0f));
        g.setColour (col::bone); g.drawLine (cx, cy, cx + (rad - 3) * std::sin (ang), cy - (rad - 3) * std::cos (ang), 1.6f);
    }
    float graphValue (const Note& n, int root) const
    {
        switch (graphMode)
        {
            case 1: return (n.pan + 1) * 0.5f;
            case 2: return jlimit (0.0f, 1.0f, (n.pitch - root + 12) / 24.0f);
            case 3: return jlimit (0.0f, 1.0f, (float) (n.length / 4.0));
            case 4: return n.probability;
            case 5: return jlimit (0.0f, 1.0f, (n.fine + 100.0f) / 200.0f);
            case 6: return n.modX;
            case 7: return n.modY;
            case 8: return jlimit (0.0f, 1.0f, (float) ((n.start - std::floor (n.start + 1e-9)) / 0.95));
            default: return n.velocity;
        }
    }

    static bool isStepLike (const std::vector<Note>& notes, int root)
    {
        for (auto& n : notes) if (std::abs (n.pitch - root) > 12 || n.length > 4.01 || n.slide) return false;
        return true;
    }
    bool stepOn (int c, int s)
    {
        if (const auto* v = st.currentPattern().channelNotes (c)) for (auto& n : *v) if ((int) std::floor (n.start + 1e-9) == s) return true;
        return false;
    }
    void setStep (int c, int s, bool on)
    {
        st.edit ([&] (Project& p)
        {
            auto& v = st.currentPattern().forChannel (c);
            v.erase (std::remove_if (v.begin(), v.end(), [s] (const Note& n) { return (int) std::floor (n.start + 1e-9) == s; }), v.end());
            if (on) { Note n; n.pitch = p.channels[(size_t) c].rootNote; n.start = s; n.length = 1; n.velocity = 0.8f; v.push_back (n); }
        });
    }
    void graphDrag (const MouseEvent& e)
    {
        const int c = st.selectedChannel;
        const int s = firstStep + (e.x - stepX0()) / jmax (1, stepW());
        const auto gr = graphRect();
        const float v = jlimit (0.0f, 1.0f, (gr.getBottom() - 4 - e.y) / (float) (gr.getHeight() - 10));
        const int root = isPositiveAndBelow (c, (int) st.project.channels.size()) ? st.project.channels[(size_t) c].rootNote : 60;
        const bool reset = e.mods.isPopupMenu();
        st.edit ([&] (Project&)
        {
            for (auto& n : st.currentPattern().forChannel (c))
                if ((int) std::floor (n.start + 1e-9) == s)
                    switch (graphMode)
                    {
                        case 5: n.fine = reset ? 0.0f : std::round (v * 200.0f - 100.0f); break;
                        case 6: n.modX = reset ? 0.5f : v; break;
                        case 7: n.modY = reset ? 0.0f : v; break;
                        case 8: n.start = s + (reset ? 0.0 : std::round (v * 0.95 * 20.0) / 20.0); break;
                        case 1: n.pan = reset ? 0.0f : v * 2 - 1; break;
                        case 2: n.pitch = reset ? root : root + (int) std::round (v * 24 - 12); break;
                        case 3: n.length = reset ? 1.0 : jmax (0.25, std::round (v * 16.0) / 4.0); break;
                        case 4: n.probability = reset ? 1.0f : jmax (0.05f, std::round (v * 20) / 20.0f); break;
                        default: n.velocity = reset ? 0.8f : jmax (0.05f, v); break;
                    }
        });
    }

    void showAddMenu()
    {
        PopupMenu m, drums, synths, packs;
        for (int k = 0; k < (int) DrumKind::NumKinds; ++k) drums.addItem (1 + k, drumName ((DrumKind) k));
        std::map<String, PopupMenu> cats;
        for (int i = 0; i < (int) synthPresets().size(); ++i) cats[synthPresets()[(size_t) i].category].addItem (100 + i, synthPresets()[(size_t) i].name);
        for (auto& [name, menu] : cats) synths.addSubMenu (name, menu);
        int id = 1000; packFiles.clear();
        for (auto& dir : Packs::kit().findChildFiles (File::findDirectories, false))
        {
            PopupMenu sub;
            auto files = dir.findChildFiles (File::findFiles, false, "*.wav"); files.sort();
            for (auto& f : files) { sub.addItem (id, f.getFileNameWithoutExtension()); packFiles[id++] = f; }
            packs.addSubMenu (dir.getFileName(), sub);
        }
        m.addSubMenu ("Drums (synthesized)", drums);
        m.addSubMenu ("Synths", synths);
        m.addSubMenu ("Zone Starter Kit samples", packs);
        // AU / VST3 instruments (Serum, Spire, Kontakt...)
        auto types = st.knownPlugins.getTypes();
        std::map<String, PopupMenu> makers;
        for (int i = 0; i < types.size(); ++i)
            if (types[i].isInstrument) makers[types[i].manufacturerName.isNotEmpty() ? types[i].manufacturerName : String ("Other")].addItem (50000 + i, types[i].name + "  (" + types[i].pluginFormatName + ")");
        PopupMenu inst; for (auto& [maker, menu] : makers) inst.addSubMenu (maker, menu);
        if (makers.empty()) inst.addItem (-1, "None found yet - scan your plugins (plug icon in the top bar)", false);
        m.addSubMenu ("My instruments (AU / VST3)", inst);
        m.addItem (900, "Sample from a file...");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&addB), [this, types] (int r)
        {
            if (r >= 50000 && r - 50000 < types.size()) { addInstrument (types[r - 50000]); return; }
            if (r >= 1 && r <= (int) DrumKind::NumKinds) st.addChannel (AppState::makeDrum ((DrumKind) (r - 1)));
            else if (r >= 100 && r < 100 + (int) synthPresets().size()) st.addChannel (AppState::makeSynth (r - 100));
            else if (r >= 1000 && packFiles.count (r)) st.addChannel (AppState::makeSampler (packFiles[r]));
            else if (r == 900)
            {
                chooser = std::make_unique<FileChooser> ("Choose a sample", Packs::root(), "*.wav;*.aif;*.aiff;*.mp3;*.flac");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
                { if (fc.getResult().existsAsFile()) st.addChannel (AppState::makeSampler (fc.getResult())); });
            }
        });
    }

    void insertMenu (int c)
    {
        PopupMenu m;
        m.addItem (1000, "Master", true, st.project.channels[(size_t) c].mixerTrack == 0);
        for (int t = 1; t < kNumMixerTracks; ++t) m.addItem (1000 + t, String (t) + "  " + st.project.mixer[(size_t) t]->name, true, st.project.channels[(size_t) c].mixerTrack == t);
        m.showMenuAsync (PopupMenu::Options(), [this, c] (int r) { if (r >= 1000) st.edit ([&] (Project& p) { p.channels[(size_t) c].mixerTrack = r - 1000; }); });
    }

    void showChannelMenu (int c)
    {
        auto& ch = st.project.channels[(size_t) c];
        PopupMenu m, replace, drums, synths, colours, fill, autom;
        m.addSectionHeader (ch.name);
        m.addItem (1, "Piano roll");
        m.addItem (2, "Sound settings...");
        m.addItem (3, "Rename...");
        const StringArray cn { "Blood", "Ember", "Gold", "Violet", "Ice", "Venom Green", "Pink", "Bone" };
        for (int i = 0; i < 8; ++i) colours.addColouredItem (100 + i, cn[i], col::channelColour (i));
        m.addSubMenu ("Colour", colours);
        for (int k = 0; k < (int) DrumKind::NumKinds; ++k) drums.addItem (200 + k, drumName ((DrumKind) k));
        for (int i = 0; i < (int) synthPresets().size(); ++i) synths.addItem (300 + i, synthPresets()[(size_t) i].name);
        replace.addSubMenu ("Drum", drums); replace.addSubMenu ("Synth", synths); replace.addItem (4, "Sample from a file...");
        m.addSubMenu ("Replace with", replace);
        fill.addItem (10, "Every 2 steps"); fill.addItem (11, "Every 4 steps"); fill.addItem (12, "Every 8 steps");
        m.addSubMenu ("Fill", fill);
        m.addItem (13, "Shift steps left"); m.addItem (14, "Shift steps right"); m.addItem (15, "Reverse steps"); m.addItem (16, "Clear steps");
        m.addItem (17, "Randomize steps"); m.addItem (18, "Humanize velocities");
        m.addItem (30, "Move up", c > 0); m.addItem (31, "Move down", c < (int) st.project.channels.size() - 1);
        m.addItem (32, ch.solo ? "Unsolo" : "Solo");
        autom.addItem (20, "Volume"); autom.addItem (21, "Pan"); if (ch.type == InstType::Synth) autom.addItem (22, "Brightness (cutoff)");
        m.addSubMenu ("Create automation clip", autom);
        PopupMenu learn; learn.addItem (40, "Volume"); learn.addItem (41, "Pan"); if (ch.type == InstType::Synth) learn.addItem (42, "Brightness (cutoff)");
        m.addSubMenu ("Link to MIDI controller (learn)", learn);
        m.addItem (5, "Send to a new mixer insert");
        m.addItem (6, "Clone");
        m.addSeparator();
        PopupMenu chp; auto chFiles = Presets::list (Presets::channelsDir(), "*.zch");
        for (int i = 0; i < jmin (400, chFiles.size()); ++i) chp.addItem (2000 + i, chFiles[i].getFileNameWithoutExtension());
        if (chFiles.isEmpty()) chp.addItem (-1, "(none saved yet)", false);
        m.addItem (50, "Save as channel preset...");
        m.addSubMenu ("Load channel preset", chp);
        m.addSeparator();
        m.addItem (7, "Delete");
        m.showMenuAsync (PopupMenu::Options(), [this, c, chFiles] (int r)
        {
            if (r >= 2000 && r - 2000 < chFiles.size()) { loadChannelPreset (c, chFiles[r - 2000]); return; }
            channelMenuResult (c, r);
        });
    }

public:
    // replaces the sound of channel c with a saved preset (keeps its notes, mixer insert, mute/solo)
    void loadChannelPreset (int c, const File& f)
    {
        if (! isPositiveAndBelow (c, (int) st.project.channels.size())) return;
        Channel ch = st.project.channels[(size_t) c];
        if (! Presets::loadChannel (f, ch)) { if (st.notify) st.notify ("That isn't a Zone Studios channel preset."); return; }
        st.checkpoint();
        st.edit ([&] (Project& p) { auto& cc = p.channels[(size_t) c]; const int mt = cc.mixerTrack; const bool mu = cc.mute, so = cc.solo; cc = ch; cc.mixerTrack = mt; cc.mute = mu; cc.solo = so; }, true);
        st.loadChannelPlugins ([this] (const StringArray& missing) { if (! missing.isEmpty() && st.notify) st.notify ("Not installed on this Mac: " + missing.joinIntoString (", ")); });
        if (st.notify) st.notify ("Loaded channel preset \"" + f.getFileNameWithoutExtension() + "\".");
    }
    void saveChannelPreset (int c)
    {
        if (! isPositiveAndBelow (c, (int) st.project.channels.size())) return;
        Presets::askName ("Save channel preset", "Saves this sound (instrument + all its settings) so you can use it in any project.", st.project.channels[(size_t) c].name, [this, c] (const String& n)
        {
            if (! isPositiveAndBelow (c, (int) st.project.channels.size())) return;
            auto target = Presets::uniqueFile (Presets::channelsDir(), n, ".zch");
            Presets::saveWithOverwriteCheck (target, [this, c, n]
            {
                if (! isPositiveAndBelow (c, (int) st.project.channels.size())) return;
                const bool ok = Presets::saveChannel (st.project.channels[(size_t) c], n) != File();
                ++st.presetsVersion;
                if (st.notify) st.notify (ok ? "Saved channel preset \"" + n + "\" - find it in the Browser under My presets." : "Couldn't save the preset.");
                st.sendChangeMessage();
            });
        });
    }
private:
    void channelMenuResult (int c, int r)
    {
        if (r == 0 || ! isPositiveAndBelow (c, (int) st.project.channels.size())) return;
        auto& ch = st.project.channels[(size_t) c];
        auto steps = [this, c] (std::function<void (std::vector<Note>&, int len, int root)> fn)
        {
            st.checkpoint();
            st.edit ([&] (Project& p) { fn (st.currentPattern().forChannel (c), st.currentPattern().lengthSteps, p.channels[(size_t) c].rootNote); });
        };
        if (r == 1 && onOpenPianoRoll) onOpenPianoRoll (c);
        else if (r == 2) openSettings (c);
        else if (r == 3)
        {
            auto* aw = new AlertWindow ("Rename sound", {}, MessageBoxIconType::NoIcon);
            aw->addTextEditor ("n", ch.name);
            aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
            aw->enterModalState (true, ModalCallbackFunction::create ([this, c, aw] (int res)
            {
                if (res != 1) return;
                const auto n = aw->getTextEditorContents ("n").trim();
                if (n.isNotEmpty()) st.edit ([&] (Project& p) { auto& cc = p.channels[(size_t) c]; if (cc.mixerTrack > 0 && p.mixer[(size_t) cc.mixerTrack]->name == cc.name) p.mixer[(size_t) cc.mixerTrack]->name = n; cc.name = n; });
            }), true);
        }
        else if (r == 4)
        {
            chooser = std::make_unique<FileChooser> ("Choose a sample", Packs::root(), "*.wav;*.aif;*.aiff;*.mp3;*.flac");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, c] (const FileChooser& fc)
            {
                if (! fc.getResult().existsAsFile()) return;
                auto fresh = AppState::makeSampler (fc.getResult());
                st.edit ([&] (Project& p) { auto& cc = p.channels[(size_t) c]; fresh.mixerTrack = cc.mixerTrack; fresh.colour = cc.colour; fresh.volume = cc.volume; fresh.pan = cc.pan; cc = fresh; }, true);
            });
        }
        else if (r == 50) saveChannelPreset (c);
        else if (r == 5) st.edit ([&] (Project& p) { const int t = st.firstFreeInsert(); if (t > 0) { p.channels[(size_t) c].mixerTrack = t; p.mixer[(size_t) t]->name = p.channels[(size_t) c].name; } });
        else if (r == 6)
        {
            st.edit ([&] (Project& p)
            {
                auto cl = p.channels[(size_t) c]; cl.name << " 2";
                // a cloned instrument gets its own copy of the plugin (same sound), never a shared one
                if (cl.plugin != nullptr) { cl.missingPlugin = AppState::instrumentXml (*cl.plugin); cl.plugin = nullptr; }
                p.channels.push_back (cl);
                for (auto& pat : p.patterns) { auto v = pat.forChannel (c); pat.forChannel ((int) p.channels.size() - 1) = v; }
            }, true);
            st.loadChannelPlugins();
        }
        else if (r == 7)
        {
            st.checkpoint();
            st.edit ([&] (Project& p)
            {
                p.channels.erase (p.channels.begin() + c);
                for (auto& pat : p.patterns) if (c < (int) pat.notes.size()) pat.notes.erase (pat.notes.begin() + c);
            }, true);
            st.selectChannel (jlimit (0, jmax (0, (int) st.project.channels.size() - 1), c - 1));
        }
        else if (r >= 10 && r <= 12) steps ([r] (std::vector<Note>& v, int len, int root) { const int every = r == 10 ? 2 : (r == 11 ? 4 : 8); v.clear(); for (int s = 0; s < len; s += every) { Note n; n.pitch = root; n.start = s; v.push_back (n); } });
        else if (r == 13 || r == 14) steps ([r] (std::vector<Note>& v, int len, int) { for (auto& n : v) n.start = std::fmod (n.start + (r == 13 ? -1 : 1) + len, (double) len); });
        else if (r == 15) steps ([] (std::vector<Note>& v, int len, int) { for (auto& n : v) n.start = len - n.start - n.length; });
        else if (r == 16) steps ([] (std::vector<Note>& v, int, int) { v.clear(); });
        else if (r == 17) steps ([this] (std::vector<Note>& v, int len, int root)
        {
            v.clear(); Random rnd;
            for (int s = 0; s < len; ++s) if (rnd.nextFloat() < (s % 4 == 0 ? 0.55f : 0.22f)) { Note n; n.pitch = root; n.start = s; n.velocity = 0.55f + 0.4f * rnd.nextFloat(); v.push_back (n); }
        });
        else if (r == 18) steps ([] (std::vector<Note>& v, int, int) { Random rnd; for (auto& n : v) n.velocity = jlimit (0.1f, 1.0f, n.velocity + (rnd.nextFloat() - 0.5f) * 0.25f); });
        else if (r == 30 || r == 31)
        {
            const int o = c + (r == 30 ? -1 : 1);
            st.checkpoint();
            st.edit ([&] (Project& p)
            {
                std::swap (p.channels[(size_t) c], p.channels[(size_t) o]);
                for (auto& pat : p.patterns) { pat.forChannel (jmax (c, o)); std::swap (pat.notes[(size_t) c], pat.notes[(size_t) o]); }
            }, true);
            st.selectChannel (o);
        }
        else if (r == 32) st.edit ([c] (Project& p) { p.channels[(size_t) c].solo = ! p.channels[(size_t) c].solo; });
        else if (r >= 20 && r <= 22 && onAutomate)
        {
            AutoTarget t; t.index = c;
            t.kind = r == 20 ? AutoTarget::ChannelVolume : (r == 21 ? AutoTarget::ChannelPan : AutoTarget::SynthCutoff);
            const float cur = r == 20 ? ch.volume : (r == 21 ? (ch.pan + 1) * 0.5f : (float) (std::log (ch.synth.cutoff / 40.0) / std::log (500.0)));
            onAutomate (t, ch.name + (r == 20 ? " Volume" : (r == 21 ? " Pan" : " Brightness")), cur);
        }
        else if (r >= 40 && r <= 42)
        {
            AutoTarget t; t.index = c; t.kind = r == 40 ? AutoTarget::ChannelVolume : (r == 41 ? AutoTarget::ChannelPan : AutoTarget::SynthCutoff);
            st.startMidiLearn (t, ch.name + (r == 40 ? " volume" : (r == 41 ? " pan" : " brightness")));
        }
        else if (r >= 100 && r < 108) st.edit ([&] (Project& p) { p.channels[(size_t) c].colour = col::channelColour (r - 100); });
        else if (r >= 200 && r < 200 + (int) DrumKind::NumKinds) st.edit ([&] (Project& p) { auto& cc = p.channels[(size_t) c]; cc.type = InstType::Drum; cc.drum = (DrumKind) (r - 200); cc.name = drumName (cc.drum); }, true);
        else if (r >= 300 && r < 300 + (int) synthPresets().size())
            st.edit ([&] (Project& p) { auto& cc = p.channels[(size_t) c]; cc.type = InstType::Synth; cc.synthPreset = r - 300; cc.synth = synthPresets()[(size_t) (r - 300)].p; cc.name = synthPresets()[(size_t) (r - 300)].name; }, true);
    }

public:
    // adds a channel with an AU / VST3 instrument and opens it
    void addInstrument (const PluginDescription& d)
    {
        st.addChannel (AppState::makePluginChannel (d));
        const int c = (int) st.project.channels.size() - 1;
        if (st.notify) st.notify ("Loading " + d.name + "...");
        st.loadChannelPlugins ([this, c, name = d.name] (const StringArray& missing)
        {
            if (! missing.isEmpty()) { if (st.notify) st.notify ("Couldn't load " + name + "."); return; }
            if (onOpenInstrument) onOpenInstrument (c);
        });
    }
    std::function<void (int channel)> onOpenInstrument, onOpenSampler;
private:
    void openSettings (int c)
    {
        if (isPositiveAndBelow (c, (int) st.project.channels.size()) && st.project.channels[(size_t) c].type == InstType::Plugin)
        {
            st.selectChannel (c);
            auto& ch = st.project.channels[(size_t) c];
            if (ch.plugin != nullptr) { if (onOpenInstrument) onOpenInstrument (c); return; }
            PluginDescription want, use; MemoryBlock state;
            const bool installed = AppState::parseInstrumentXml (ch.missingPlugin, want, state) && st.findPlugin (want, use);
            if (! installed) { if (st.notify) st.notify ("\"" + want.name + "\" isn't installed on this Mac (or hasn't been scanned - Settings > Plugins), so it can't be opened."); return; }
            // installed but it didn't start (or is still starting): start it now and open it when it's ready
            if (st.notify) st.notify (st.isLoadingPlugins() ? "Still starting " + ch.name + " - it opens as soon as it's ready." : "Starting " + ch.name + " again...");
            const String key = ch.missingPlugin;
            st.loadChannelPlugins ([this, key, name = ch.name] (const StringArray& missing)
            {
                for (int i = 0; i < (int) st.project.channels.size(); ++i)
                    if (st.project.channels[(size_t) i].plugin != nullptr && st.project.channels[(size_t) i].name == name) { if (onOpenInstrument) onOpenInstrument (i); return; }
                for (auto& m : missing) if (m.startsWith (name) && st.notify) { st.notify (m); return; }
            });
            return;
        }
        st.selectChannel (c);
        auto r = rowRect (c);
        if (st.project.channels[(size_t) c].type == InstType::Sampler)
        {
            if (onOpenSampler) { onOpenSampler (c); return; }     // the main window shows it as a real (dockable) window
            CallOutBox::launchAsynchronously (std::make_unique<SamplerEditor> (st, c), localAreaToGlobal (Rectangle<int> (114, r.getY(), nameW, r.getHeight())), nullptr);
            return;
        }
        auto ed = std::make_unique<SoundEditor> (st, c);
        CallOutBox::launchAsynchronously (std::move (ed), localAreaToGlobal (Rectangle<int> (114, r.getY(), nameW, r.getHeight())), nullptr);
    }

    void changeListenerCallback (ChangeBroadcaster*) override
    {
        const int len = st.currentPattern().lengthSteps;
        lenBox.setSelectedId (len <= 16 ? 1 : (len <= 32 ? 2 : (len <= 64 ? 3 : 4)), dontSendNotification);
        swing.setValue (st.project.swing, dontSendNotification);
        firstStep = jmin (firstStep, jmax (0, len - visibleSteps()));
        repaint();
    }
    void timerCallback() override { if (st.engine.playing && ! st.engine.songMode) repaint(); }

    AppState& st;
    TextButton addB { "+ ADD SOUND" }, clearB;
    ComboBox lenBox;
    MiniKnob swing;
    IconButton graphB { art::Automation, "Show the velocity graph for the selected channel (drag bars to set how hard each step hits)" };
    int paintRow = -1, firstStep = 0, scrollRows = 0, knobDrag = 0, knobRow = 0, graphMode = 0;
    float knobStart = 0;
    ComboBox graphModeBox;
    bool paintValue = true;
    std::map<int, File> packFiles;
    std::unique_ptr<FileChooser> chooser;
};

} // namespace zs
