// Zone Studios - Zone Edit: an Edison-style audio editor for clips and recordings
#pragma once
#include "AppState.h"
#include "Art.h"
#include "AudioOps.h"

namespace zs
{

class AudioEditor : public Component, private Timer, private ChangeListener
{
public:
    std::function<void (const String&)> onRemoveVocals;

    explicit AudioEditor (AppState& s) : st (s)
    {
        const StringArray names { "PLAY", "STOP", "TRIM", "CUT", "SILENCE", "NORMALIZE", "FADE IN", "FADE OUT", "REVERSE", "TOOLS" };
        const StringArray helps { "Play the selection (or everything)", "Stop playback", "Keep only the selection", "Delete the selection",
                                  "Make the selection silent", "Make it as loud as possible without clipping", "Fade the selection in",
                                  "Fade the selection out", "Play the selection backwards", "More: gain, stretch, pitch, noise removal, slicing, stems..." };
        for (int i = 0; i < names.size(); ++i)
        {
            auto* b = buttons.add (new TextButton (names[i]));
            setHelp (*b, helps[i]);
            b->onClick = [this, i] { action (i); };
            addAndMakeVisible (b);
        }
        addAndMakeVisible (specB); specB.setButtonText ("SPECTROGRAM");
        specB.onClick = [this] { specImage = {}; repaint(); };
        setHelp (specB, "Show frequencies over time instead of the waveform (find clicks, hum and noise)");
        setWantsKeyboardFocus (true);
        st.addChangeListener (this);
        startTimerHz (30);
    }
    ~AudioEditor() override { st.removeChangeListener (this); }

    void open (int assetIndex)
    {
        asset = assetIndex; selA = selB = 0; viewStart = 0; viewLen = 0; bpm = 0; specImage = {};
        if (auto* a = cur()) viewLen = a->buffer.getNumSamples();
        repaint();
    }

    // ------------------------------------------------------------ painting
    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff080203));
        auto* a = cur();
        auto info = getLocalBounds().withTrimmedTop (toolH).removeFromTop (20);
        g.setColour (col::dim); g.setFont (zfont (11.5f));
        if (a == nullptr) { g.drawText ("Open an audio clip: right-click (or click the corner of) an audio clip in the Playlist > Edit in Zone Edit", getLocalBounds(), Justification::centred); return; }
        const double sr = a->sampleRate; const int n = a->buffer.getNumSamples();
        String t = a->name + "   |   " + String (n / sr, 2) + " s   " + String ((int) sr) + " Hz   " + String (a->buffer.getNumChannels()) + " ch";
        if (selB > selA) t << "   |   selection " << String (selA / sr, 3) << " - " << String (selB / sr, 3) << " s (" << String ((selB - selA) / sr, 3) << " s)";
        if (bpm > 0) t << "   |   " << String (bpm, 1) << " BPM";
        g.drawText (t, info.reduced (8, 0), Justification::centredLeft);
        auto w = waveRect();
        g.setColour (Colour (0xff0c0304)); g.fillRect (w);
        if (specB.getToggleState()) paintSpectrogram (g, w, *a);
        else
        {
            const int chs = a->buffer.getNumChannels();
            for (int c = 0; c < chs; ++c)
            {
                auto lane = w.withHeight (w.getHeight() / chs).translated (0, c * w.getHeight() / chs);
                g.setColour (Colour (0xff1c070a)); g.drawHorizontalLine (lane.getCentreY(), (float) lane.getX(), (float) lane.getRight());
                const float* d = a->buffer.getReadPointer (c);
                for (int x = 0; x < lane.getWidth(); ++x)
                {
                    const int s0 = viewStart + (int) ((double) x / lane.getWidth() * viewLen), s1 = jmin (n, viewStart + (int) ((double) (x + 1) / lane.getWidth() * viewLen) + 1);
                    float lo = 0, hi = 0;
                    for (int k = s0; k < s1; k += jmax (1, (s1 - s0) / 64)) { lo = jmin (lo, d[k]); hi = jmax (hi, d[k]); }
                    const bool inSel = s0 >= selA && s0 < selB;
                    g.setColour (inSel ? col::bone : col::accent);
                    g.drawVerticalLine (lane.getX() + x, lane.getCentreY() - hi * lane.getHeight() * 0.48f, lane.getCentreY() - lo * lane.getHeight() * 0.48f + 1);
                }
            }
        }
        if (selB > selA)
        {
            const float x0 = sampleToX (selA), x1 = sampleToX (selB);
            g.setColour (col::accent.withAlpha (0.14f)); g.fillRect (x0, (float) w.getY(), x1 - x0, (float) w.getHeight());
            g.setColour (col::accent); g.drawVerticalLine ((int) x0, (float) w.getY(), (float) w.getBottom()); g.drawVerticalLine ((int) x1, (float) w.getY(), (float) w.getBottom());
        }
        for (int p : markers) { const float x = sampleToX (p); g.setColour (col::ember.withAlpha (0.8f)); g.drawVerticalLine ((int) x, (float) w.getY(), (float) w.getBottom()); }
        const double pp = st.engine.previewPosition();
        if (pp >= 0 && playingHere) { const float x = sampleToX ((int) pp); g.setColour (Colours::white); g.drawVerticalLine ((int) x, (float) w.getY(), (float) w.getBottom()); }
        // time ruler
        g.setColour (col::dim); g.setFont (zfont (10.0f));
        const double secs = viewLen / sr, stepS = secs > 20 ? 5 : (secs > 5 ? 1 : (secs > 1 ? 0.25 : 0.05));
        for (double tt = std::ceil (viewStart / sr / stepS) * stepS; tt < (viewStart + viewLen) / sr; tt += stepS)
            g.drawText (String (tt, stepS < 1 ? 2 : 0) + "s", (int) sampleToX ((int) (tt * sr)) + 2, w.getBottom() + 2, 50, 12, Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().removeFromTop (toolH).reduced (4, 4);
        for (auto* b : buttons) { b->setBounds (r.removeFromLeft (jmax (54, b->getBestWidthForHeight (r.getHeight()) + 6))); r.removeFromLeft (3); }
        specB.setBounds (r.removeFromRight (120));
    }

    // ------------------------------------------------------------ mouse
    void mouseDown (const MouseEvent& e) override
    {
        grabKeyboardFocus();
        auto* a = cur(); if (a == nullptr || ! waveRect().contains (e.getPosition())) return;
        dragAnchor = xToSample (e.position.x);
        if (e.mods.isShiftDown() && selB > selA) { if (dragAnchor < (selA + selB) / 2) dragAnchor = selB; else dragAnchor = selA; }
        selA = selB = dragAnchor;
        repaint();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (cur() == nullptr) return;
        const int s = xToSample (e.position.x);
        selA = jmin (dragAnchor, s); selB = jmax (dragAnchor, s);
        repaint();
    }
    void mouseDoubleClick (const MouseEvent&) override { if (auto* a = cur()) { selA = 0; selB = a->buffer.getNumSamples(); repaint(); } }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& wd) override
    {
        auto* a = cur(); if (a == nullptr) return;
        const int n = a->buffer.getNumSamples();
        if (e.mods.isShiftDown() || std::abs (wd.deltaX) > std::abs (wd.deltaY)) viewStart = jlimit (0, jmax (0, n - viewLen), viewStart - (int) ((wd.deltaX != 0 ? wd.deltaX : wd.deltaY) * viewLen * 0.3));
        else
        {
            const int centre = xToSample (e.position.x);
            viewLen = jlimit (256, n, (int) (viewLen * (wd.deltaY > 0 ? 0.8 : 1.25)));
            viewStart = jlimit (0, jmax (0, n - viewLen), centre - (int) ((e.position.x - waveRect().getX()) / waveRect().getWidth() * viewLen));
        }
        specImage = {};
        repaint();
    }
    bool keyPressed (const KeyPress& k) override
    {
        if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { action (3); return true; }
        if (k == KeyPress::spaceKey) { action (playingHere ? 1 : 0); return true; }
        return false;
    }

private:
    AudioAsset* cur() const { return isPositiveAndBelow (asset, (int) st.project.assets.size()) ? st.project.assets[(size_t) asset].get() : nullptr; }
    Rectangle<int> waveRect() const { return getLocalBounds().withTrimmedTop (toolH + 22).withTrimmedBottom (16).reduced (8, 0); }
    float sampleToX (int s) const { auto w = waveRect(); return w.getX() + (float) ((s - viewStart) / (double) jmax (1, viewLen) * w.getWidth()); }
    int xToSample (float x) const
    {
        auto w = waveRect(); auto* a = cur();
        return jlimit (0, a != nullptr ? a->buffer.getNumSamples() : 0, viewStart + (int) ((x - w.getX()) / w.getWidth() * viewLen));
    }
    std::pair<int, int> span() const { auto* a = cur(); return selB > selA ? std::make_pair (selA, selB) : std::make_pair (0, a ? a->buffer.getNumSamples() : 0); }

    // replace the asset with an edited copy (goes through undo; clips follow the new length)
    void commit (AudioBuffer<float> nb, const String& what, bool lengthChanged)
    {
        auto* a = cur(); if (a == nullptr) return;
        auto fresh = std::make_shared<AudioAsset>();
        fresh->name = a->name.upToFirstOccurrenceOf (" (edit", false, false) + " (edit " + String (++editCount) + ")";
        fresh->sampleRate = a->sampleRate;
        fresh->buffer = std::move (nb);
        const double newSecs = fresh->buffer.getNumSamples() / fresh->sampleRate;
        st.checkpoint();
        st.edit ([&] (Project& p)
        {
            p.assets[(size_t) asset] = fresh;
            if (lengthChanged)
                for (auto& c : p.clips)
                    if (c.kind == Clip::AudioClip && c.asset == asset) { c.offsetSec = 0; c.length = newSecs * p.bpm / 60.0 * kStepsPerBeat / std::pow (2.0, c.pitch / 12.0); }
        });
        if (lengthChanged) { viewStart = 0; viewLen = fresh->buffer.getNumSamples(); selA = selB = 0; }
        specImage = {};
        if (st.notify) st.notify ("Zone Edit: " + what + ". Cmd+Z undoes it.");
        repaint();
    }

    void action (int i)
    {
        auto* a = cur(); if (a == nullptr) return;
        auto [s0, s1] = span();
        AudioBuffer<float> b (a->buffer);
        switch (i)
        {
            case 0: { auto sp = std::make_shared<AudioBuffer<float>> (a->buffer); st.engine.previewRange (sp, a->sampleRate, s0, s1); playingHere = true; break; }
            case 1: st.engine.stopPreview(); playingHere = false; break;
            case 2: if (selB > selA) commit (ops::range (b, s0, s1), "trimmed to the selection", true); break;
            case 3: if (selB > selA) commit (ops::without (b, s0, s1), "cut the selection", true); break;
            case 4: ops::silence (b, s0, s1); commit (std::move (b), "silenced", false); break;
            case 5: ops::normalize (b, s0, s1); commit (std::move (b), "normalized", false); break;
            case 6: ops::fade (b, s0, s1, true); commit (std::move (b), "faded in", false); break;
            case 7: ops::fade (b, s0, s1, false); commit (std::move (b), "faded out", false); break;
            case 8: ops::reverse (b, s0, s1); commit (std::move (b), "reversed", false); break;
            case 9: toolsMenu(); break;
            default: break;
        }
    }

    void toolsMenu()
    {
        PopupMenu m, amp, stretch, pitch;
        for (int d : { 6, 3, 1, -1, -3, -6 }) amp.addItem (100 + d + 10, (d > 0 ? "+" : "") + String (d) + " dB");
        m.addSubMenu ("Amplify", amp);
        m.addItem (1, "Invert phase"); m.addItem (2, "Make mono"); m.addItem (3, "Swap left / right"); m.addItem (4, "Remove DC offset");
        m.addSeparator();
        m.addItem (5, "Remove noise (select a bit of pure noise first)");
        for (double r : { 0.5, 0.75, 0.9, 1.1, 1.25, 1.5, 2.0 }) stretch.addItem (200 + (int) (r * 100), "x" + String (r) + (r > 1 ? "  (slower)" : "  (faster)"));
        stretch.addItem (300, "Stretch to the project tempo (uses detected BPM)");
        m.addSubMenu ("Time stretch (keeps pitch)", stretch);
        for (int st2 : { 12, 7, 5, 2, 1, -1, -2, -5, -7, -12 }) pitch.addItem (400 + st2 + 20, (st2 > 0 ? "+" : "") + String (st2) + " semitones");
        m.addSubMenu ("Pitch shift (keeps length)", pitch);
        m.addSeparator();
        m.addItem (6, "Detect BPM");
        m.addItem (7, "Detect hits (show markers)");
        m.addItem (8, "Slice at hits into the Channel Rack (chop it)");
        m.addItem (9, "Split into rough stems (bass / drums / vocals / music)");
        m.addSeparator();
        m.addItem (10, "Export selection as WAV...");
        m.showMenuAsync (PopupMenu::Options(), [this] (int r) { tool (r); });
    }

public:
    void tool (int r)
    {
        auto* a = cur(); if (a == nullptr || r == 0) return;
        auto [s0, s1] = span();
        const double sr = a->sampleRate;
        AudioBuffer<float> b (a->buffer);
        if (r >= 104 && r <= 116) { ops::gain (b, s0, s1, Decibels::decibelsToGain ((float) (r - 110))); commit (std::move (b), "amplified", false); return; }
        if (r >= 200 && r < 300) { commit (ops::timeStretch (b, sr, (r - 200) / 100.0), "time-stretched", true); return; }
        if (r == 300)
        {
            if (bpm <= 0) bpm = ops::detectBPM (b, sr);
            if (bpm <= 0) { if (st.notify) st.notify ("Couldn't find a steady beat in this audio."); return; }
            commit (ops::timeStretch (b, sr, bpm / st.project.bpm), "stretched from " + String (bpm, 1) + " to " + String (st.project.bpm, 1) + " BPM", true);
            bpm = st.project.bpm; return;
        }
        if (r >= 400 && r < 450) { commit (ops::pitchShift (b, sr, r - 420), "pitch-shifted " + String (r - 420) + " semitones", false); return; }
        switch (r)
        {
            case 1: ops::invert (b, s0, s1); commit (std::move (b), "phase inverted", false); break;
            case 2: ops::toMono (b); commit (std::move (b), "made mono", false); break;
            case 3: ops::swapLR (b); commit (std::move (b), "swapped left/right", false); break;
            case 4: ops::removeDC (b, sr); commit (std::move (b), "DC offset removed", false); break;
            case 5:
            {
                if (selB - selA < (int) (sr * 0.1)) { AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Remove noise", "First select at least 0.1 s where there's ONLY the noise (hiss, hum, room tone) - then run this again."); return; }
                commit (ops::denoise (b, ops::range (b, selA, selB), 0.8f), "noise removed", false);
                break;
            }
            case 6: bpm = ops::detectBPM (b, sr); if (st.notify) st.notify (bpm > 0 ? "Detected " + String (bpm, 1) + " BPM." : "No steady beat found."); repaint(); break;
            case 7: markers = ops::detectTransients (b, sr); if (st.notify) st.notify ("Found " + String ((int) markers.size()) + " hits."); repaint(); break;
            case 8: sliceToRack (b, sr); break;
            case 9: stems (b, sr); break;
            case 10: exportSelection (ops::range (b, s0, s1), sr); break;
            default: break;
        }
    }

private:
    void sliceToRack (const AudioBuffer<float>& b, double sr)
    {
        auto pos = ops::detectTransients (b, sr);
        if (pos.size() < 2) { if (st.notify) st.notify ("Not enough hits to slice."); return; }
        if (pos.size() > 24) pos.resize (24);
        auto* a = cur();
        auto dir = AppState::recordedDir().getChildFile ("Slices").getChildFile (File::createLegalFileName (a->name));
        dir.createDirectory();
        std::vector<std::pair<File, int>> slices;
        for (size_t k = 0; k < pos.size(); ++k)
        {
            const int e = k + 1 < pos.size() ? pos[k + 1] : b.getNumSamples();
            auto slice = ops::range (b, pos[k], e);
            ops::fade (slice, jmax (0, slice.getNumSamples() - 64), slice.getNumSamples(), false);
            auto f = dir.getChildFile (a->name.upToFirstOccurrenceOf (" (edit", false, false) + " slice " + String ((int) k + 1) + ".wav");
            Packs::writeWav (f, slice, sr, 24);
            slices.push_back ({ f, pos[k] });
        }
        const double stepsPerSec = st.project.bpm / 60.0 * kStepsPerBeat;
        st.checkpoint();
        st.edit ([&] (Project& p)
        {
            Pattern pat; pat.name = a->name + " chops";
            const int first = (int) p.channels.size();
            for (size_t k = 0; k < slices.size(); ++k)
            {
                Channel c = AppState::makeSampler (slices[k].first);
                c.name = "Chop " + String ((int) k + 1); c.colour = col::channelColour ((int) k);
                c.mixerTrack = 0;
                p.channels.push_back (c);
                Note n; n.pitch = c.rootNote; n.start = std::round (slices[k].second / sr * stepsPerSec); n.length = 1;
                pat.forChannel (first + (int) k).push_back (n);
            }
            pat.lengthSteps = jmax (16, (int) std::ceil (b.getNumSamples() / sr * stepsPerSec / 16.0) * 16);
            p.patterns.push_back (pat);
            const int ins = st.firstFreeInsert();
            if (ins > 0) { p.mixer[(size_t) ins]->name = "Chops"; for (int k = first; k < (int) p.channels.size(); ++k) p.channels[(size_t) k].mixerTrack = ins; }
        }, true);
        st.engine.currentPattern = (int) st.project.patterns.size() - 1;
        st.sendChangeMessage();
        if (st.notify) st.notify ("Chopped into " + String ((int) slices.size()) + " slices - each is a channel in the Channel Rack, played back in a new pattern. Rearrange them to flip the sample!");
    }

    void stems (const AudioBuffer<float>& b, double sr)
    {
        auto parts = ops::roughStems (b, sr);
        auto* a = cur();
        int clipTrack = 0; double start = 0;
        for (auto& c : st.project.clips) if (c.kind == Clip::AudioClip && c.asset == asset) { clipTrack = c.track; start = c.start; break; }
        int track = 0; for (auto& c : st.project.clips) track = jmax (track, c.track + 1);
        const String base = a->name.upToFirstOccurrenceOf (" (edit", false, false);
        st.checkpoint();
        st.edit ([&] (Project& p)
        {
            const StringArray names { "Bass", "Drums", "Vocals", "Music" };
            AudioBuffer<float>* bufs[] = { &parts.bass, &parts.drums, &parts.vocals, &parts.music };
            for (int k = 0; k < 4; ++k)
            {
                auto as = std::make_shared<AudioAsset>(); as->name = base + " - " + names[k] + " (rough)"; as->sampleRate = sr; as->buffer = std::move (*bufs[k]);
                p.assets.push_back (as);
                Clip c; c.kind = Clip::AudioClip; c.asset = (int) p.assets.size() - 1; c.track = jmin (kNumPlaylistTracks - 1, track + k); c.start = start;
                c.length = as->buffer.getNumSamples() / sr * p.bpm / 60.0 * kStepsPerBeat;
                p.clips.push_back (c);
                p.tracks[(size_t) c.track].name = names[k];
            }
            for (auto& c : p.clips) if (c.kind == Clip::AudioClip && c.asset == asset) c.muted = true;
        });
        ignoreUnused (clipTrack);
        if (st.notify) st.notify ("Split into 4 rough stems on new tracks (original clip muted). These are approximate - frequency and stereo tricks, not AI separation.");
    }

    void exportSelection (AudioBuffer<float> b, double sr)
    {
        auto sp = std::make_shared<AudioBuffer<float>> (std::move (b));
        chooser = std::make_unique<FileChooser> ("Export audio", AppState::renderedDir().getChildFile (cur()->name + ".wav"), "*.wav");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this, sp, sr] (const FileChooser& fc)
        {
            if (fc.getResult() == File()) return;
            if (Packs::writeWav (fc.getResult().withFileExtension ("wav"), *sp, sr, st.recordBits) && st.notify) st.notify ("Exported " + fc.getResult().getFileName());
        });
    }

    void paintSpectrogram (Graphics& g, Rectangle<int> w, const AudioAsset& a)
    {
        if (! specImage.isValid() || specImage.getWidth() != w.getWidth() || specImage.getHeight() != w.getHeight())
        {
            specImage = Image (Image::RGB, w.getWidth(), w.getHeight(), true);
            dsp::FFT fft (10);
            std::vector<float> data (2048);
            const int n = a.buffer.getNumSamples();
            for (int x = 0; x < w.getWidth(); ++x)
            {
                const int s = viewStart + (int) ((double) x / w.getWidth() * viewLen);
                std::fill (data.begin(), data.end(), 0.0f);
                for (int i = 0; i < 1024; ++i)
                {
                    const int k = s + i - 512;
                    float v = 0; for (int c = 0; c < a.buffer.getNumChannels(); ++c) v += k >= 0 && k < n ? a.buffer.getSample (c, k) : 0.0f;
                    data[(size_t) i] = v * (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * i / 1023.0f));
                }
                fft.performFrequencyOnlyForwardTransform (data.data());
                for (int y = 0; y < w.getHeight(); ++y)
                {
                    const double f = 30.0 * std::pow ((a.sampleRate * 0.5) / 30.0, 1.0 - (double) y / w.getHeight());
                    const int bin = jlimit (0, 511, (int) (f / (a.sampleRate * 0.5) * 512));
                    const float db = Decibels::gainToDecibels (data[(size_t) bin] / 64.0f, -100.0f);
                    const float v = jlimit (0.0f, 1.0f, (db + 90.0f) / 90.0f);
                    specImage.setPixelAt (x, y, Colour::fromHSV (0.0f + 0.12f * v, 0.9f, v, 1.0f));
                }
            }
        }
        g.drawImageAt (specImage, w.getX(), w.getY());
    }

    void timerCallback() override
    {
        if (playingHere) { if (st.engine.previewPosition() < 0) playingHere = false; repaint (waveRect()); }
    }
    void changeListenerCallback (ChangeBroadcaster*) override
    {
        if (auto* a = cur()) { viewLen = jlimit (1, jmax (1, a->buffer.getNumSamples()), viewLen <= 0 ? a->buffer.getNumSamples() : viewLen); selB = jmin (selB, a->buffer.getNumSamples()); selA = jmin (selA, selB); }
        specImage = {};
        repaint();
    }

    AppState& st;
    OwnedArray<TextButton> buttons;
    ToggleButton specB;
    int asset = -1, selA = 0, selB = 0, dragAnchor = 0, viewStart = 0, viewLen = 0, editCount = 0;
    double bpm = 0;
    bool playingHere = false;
    std::vector<int> markers;
    Image specImage;
    std::unique_ptr<FileChooser> chooser;
    static constexpr int toolH = 34;
};

} // namespace zs
