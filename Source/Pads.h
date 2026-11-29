// Zone Studios - Drum Pads: play and record your drums on a 4x4 pad grid (mouse, computer keys or MIDI),
// drop sounds on pads, stack up to 3 extra layers per pad, set choke groups.
#pragma once
#include "AppState.h"
#include "Theme.h"
#include "SamplerEditor.h"
#include "SoundIndex.h"

namespace zs
{

// per-layer level / tuning / pan (and remove) for one pad
class LayerEditor : public Component
{
public:
    LayerEditor (AppState& s, int ch) : st (s), channel (ch) { build(); }

    void paint (Graphics& g) override
    {
        g.fillAll (col::bg);
        g.setColour (col::accent); g.setFont (zfont (14, true));
        g.drawText ("LAYERS - " + chan().name.toUpperCase(), 12, 6, getWidth() - 24, 20, Justification::centredLeft);
        g.setColour (col::dim); g.setFont (zfont (11));
        g.drawText ("Main sound: " + File (chan().samplePath).getFileName(), 12, 26, getWidth() - 24, 16, Justification::centredLeft);
        if (chan().layers.empty()) g.drawText ("No layers yet. Drop a sound on the pad with Shift held, or use ADD LAYER.", 12, 60, getWidth() - 24, 30, Justification::centredLeft);
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            g.setColour (col::text); g.setFont (zfont (12, true));
            g.drawText (String (i + 1) + ". " + File (chan().layers[(size_t) i].path).getFileName(), 12, rowY (i), 200, 40, Justification::centredLeft, true);
        }
    }
    void resized() override
    {
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            auto r = Rectangle<int> (216, rowY (i), getWidth() - 228, 40);
            for (auto* k : { rows[(size_t) i]->gain.get(), rows[(size_t) i]->pitch.get(), rows[(size_t) i]->pan.get() })
            {
                auto cell = r.removeFromLeft (64);
                k->setBounds (cell.removeFromTop (28).withSizeKeepingCentre (28, 28));
            }
            rows[(size_t) i]->remove.setBounds (r.removeFromRight (70).withSizeKeepingCentre (70, 24));
        }
        addB.setBounds (12, getHeight() - 34, 120, 26);
    }

private:
    struct Row { std::unique_ptr<MiniKnob> gain, pitch, pan; TextButton remove { "REMOVE" }; };
    Channel& chan() { return st.project.channels[(size_t) channel]; }
    int rowY (int i) const { return 50 + i * 46; }
    void build()
    {
        rows.clear();
        removeAllChildren();
        for (int i = 0; i < (int) chan().layers.size(); ++i)
        {
            auto row = std::make_unique<Row>();
            const auto& l = chan().layers[(size_t) i];
            auto mk = [&] (std::unique_ptr<MiniKnob>& k, float lo, float hi, float v, float step, std::function<void (SampleLayer&, float)> set, const String& help)
            {
                k = std::make_unique<MiniKnob> (lo < 0);
                k->setRange (lo, hi, step); k->setValue (v, dontSendNotification);
                k->onDragStart = [this] { st.checkpoint(); };
                k->onValueChange = [this, i, kp = k.get(), set] { const float x = (float) kp->getValue(); apply ([&] (Channel& c) { set (c.layers[(size_t) i], x); }); };
                setHelp (*k, help); addAndMakeVisible (*k);
            };
            mk (row->gain, -24, 12, l.gainDb, 0.1f, [] (SampleLayer& s, float v) { s.gainDb = v; }, "Layer volume (dB, relative to the main sound)");
            mk (row->pitch, -24, 24, l.pitch, 1, [] (SampleLayer& s, float v) { s.pitch = v; }, "Layer tuning (semitones)");
            mk (row->pan, -1, 1, l.pan, 0, [] (SampleLayer& s, float v) { s.pan = v; }, "Layer pan");
            SafePointer<LayerEditor> safe (this);       // the row (and this button) is rebuilt after the click, so do that later
            row->remove.onClick = [this, i, safe] { st.checkpoint(); apply ([i] (Channel& c) { c.layers.erase (c.layers.begin() + i); }, true); MessageManager::callAsync ([safe] { if (safe != nullptr) { safe->build(); safe->repaint(); } }); };
            addAndMakeVisible (row->remove);
            rows.push_back (std::move (row));
        }
        addAndMakeVisible (addB);
        addB.setButtonText ("ADD LAYER...");
        addB.setEnabled ((int) chan().layers.size() < SampleLayer::kMax);
        addB.onClick = [this]
        {
            chooser = std::make_unique<FileChooser> ("Add a layer", File (chan().samplePath).getParentDirectory(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
            {
                if (! fc.getResult().existsAsFile()) return;
                st.checkpoint();
                apply ([f = fc.getResult()] (Channel& c) { if ((int) c.layers.size() < SampleLayer::kMax) { SampleLayer l; l.path = f.getFullPathName(); c.layers.push_back (l); } }, true);
                build(); repaint();
            });
        };
        setSize (480, jmax (150, 96 + (int) chan().layers.size() * 46));
        resized();
    }
    void apply (std::function<void (Channel&)> fn, bool rebuild = false)
    {
        st.edit ([&] (Project& p) { fn (p.channels[(size_t) channel]); }, rebuild);
        if (! rebuild) st.engine.rebuildInstruments();     // layer level / tuning live in the instrument stack
    }

    AppState& st; int channel;
    std::vector<std::unique_ptr<Row>> rows;
    TextButton addB;
    std::unique_ptr<FileChooser> chooser;
};

class DrumPads : public Component, public FileDragAndDropTarget, public DragAndDropTarget, private ChangeListener, private Timer
{
public:
    static constexpr int kPads = 16;
    std::function<void (int)> onOpenSampler;            // open the full sampler editor for a channel

    explicit DrumPads (AppState& s) : st (s)
    {
        for (auto* b : { &prevB, &nextB }) { addAndMakeVisible (b); }
        prevB.setButtonText ("<"); nextB.setButtonText (">");
        prevB.onClick = [this] { page = jmax (0, page - 1); repaint(); updateButtons(); };
        nextB.onClick = [this] { page = jmin (numPages() - 1, page + 1); repaint(); updateButtons(); };
        addAndMakeVisible (fullVelB); fullVelB.setButtonText ("FULL VELOCITY");
        setHelp (fullVelB, "On: every hit is full volume. Off: hit higher on a pad to play louder");
        setHelp (*this, "Click pads or use keys 1-4 / Q-R / A-F / Z-V. Press REC + PLAY to record what you play. Drop a sound on a pad to load it (hold Shift to add it as a layer). Right-click a pad for more.");
        st.addChangeListener (this);
        setWantsKeyboardFocus (true);
        startTimerHz (30);
        updateButtons();
    }
    ~DrumPads() override { st.removeChangeListener (this); }

    // channels shown as pads: drums and samplers, in Channel Rack order
    std::vector<int> padChannels() const
    {
        std::vector<int> v;
        for (int i = 0; i < (int) st.project.channels.size(); ++i)
            if (st.project.channels[(size_t) i].type == InstType::Drum || st.project.channels[(size_t) i].type == InstType::Sampler) v.push_back (i);
        return v;
    }
    int numPages() const { return jmax (1, ((int) padChannels().size()) / kPads + 1); }
    int channelForPad (int pad) const
    {
        const auto v = padChannels();
        const int idx = page * kPads + pad;
        return isPositiveAndBelow (idx, (int) v.size()) ? v[(size_t) idx] : -1;
    }

    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff0b0304));
        g.setColour (col::dim); g.setFont (zfont (11));
        g.drawText ("BANK " + String (page + 1) + " / " + String (numPages()), 50, 6, 100, 22, Justification::centredLeft);
        for (int p = 0; p < kPads; ++p)
        {
            auto r = padRect (p).toFloat();
            const int c = channelForPad (p);
            const bool has = c >= 0;
            const auto& ch = has ? st.project.channels[(size_t) c] : Channel();
            const Colour base = has ? ch.colour : Colour (0xff1c0a0c);
            const float hit = flash[(size_t) p];
            ColourGradient gr (base.withMultipliedBrightness (has ? 0.55f + hit * 0.8f : 1.0f), r.getX(), r.getY(),
                               base.withMultipliedBrightness (has ? 0.25f + hit * 0.5f : 0.7f), r.getX(), r.getBottom(), false);
            g.setGradientFill (gr); g.fillRoundedRectangle (r, 8);
            if (hit > 0.01f) { g.setColour (Colours::white.withAlpha (hit * 0.35f)); g.fillRoundedRectangle (r.reduced (2), 7); }
            g.setColour (p == hoverPad || p == dropPad ? col::accent : Colours::black.withAlpha (0.8f));
            g.drawRoundedRectangle (r.reduced (0.5f), 8, p == dropPad ? 3.0f : 1.2f);
            auto in = r.reduced (8, 6);
            g.setColour (Colours::white.withAlpha (has ? 0.95f : 0.25f)); g.setFont (zfont (13, true));
            g.drawText (has ? ch.name : "empty", in.removeFromTop (18), Justification::topLeft, true);
            g.setFont (zfont (10.5f)); g.setColour (Colours::white.withAlpha (0.55f));
            if (has)
            {
                String info = ch.type == InstType::Drum ? String ("drum synth") : String ("sampler");
                if (! ch.layers.empty()) info << "  +" << (int) ch.layers.size() << " layer" << (ch.layers.size() > 1 ? "s" : "");
                if (ch.type == InstType::Sampler && ch.sampler.chokeGroup > 0) info << "  choke " << ch.sampler.chokeGroup;
                g.drawText (info, in.removeFromTop (14), Justification::topLeft, true);
            }
            else if (p == 0 || channelForPad (p - 1) >= 0) g.drawText ("drop a sound here", in.removeFromTop (14), Justification::topLeft, true);
            g.setColour (Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (r.getRight() - 26, r.getBottom() - 22, 20, 16, 3);
            g.setColour (Colours::white.withAlpha (0.8f)); g.setFont (zfont (10.5f, true));
            g.drawText (String::charToString (keyForPad (p)).toUpperCase(), Rectangle<float> (r.getRight() - 26, r.getBottom() - 22, 20, 16), Justification::centred);
        }
    }
    void resized() override
    {
        prevB.setBounds (8, 6, 32, 22); nextB.setBounds (148, 6, 32, 22);
        fullVelB.setBounds (getWidth() - 150, 6, 142, 22);
    }

    // ---- mouse
    void mouseMove (const MouseEvent& e) override { const int p = padAt (e.getPosition()); if (p != hoverPad) { hoverPad = p; repaint(); } }
    void mouseExit (const MouseEvent&) override { hoverPad = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override
    {
        grabKeyboardFocus();
        const int p = padAt (e.getPosition());
        if (p < 0) return;
        if (e.mods.isPopupMenu()) { padMenu (p); return; }
        const auto r = padRect (p).toFloat();
        const float vel = fullVelB.getToggleState() ? 1.0f : jlimit (0.2f, 1.0f, 0.3f + 0.7f * (r.getBottom() - (float) e.y) / r.getHeight());
        mousePad = p;
        hit (p, vel, true);
    }
    void mouseUp (const MouseEvent&) override { if (mousePad >= 0) hit (mousePad, 0, false); mousePad = -1; }

    // ---- computer keys (several at once)
    bool keyPressed (const KeyPress& k) override { return padForKey (k.getTextCharacter()) >= 0 && ! k.getModifiers().isCommandDown(); }
    bool keyStateChanged (bool) override
    {
        bool used = false;
        for (int p = 0; p < kPads; ++p)
        {
            const bool down = KeyPress::isKeyCurrentlyDown (keyForPad (p)) || KeyPress::isKeyCurrentlyDown (CharacterFunctions::toUpperCase (keyForPad (p)));
            if (down != keyDown[(size_t) p]) { keyDown[(size_t) p] = down; hit (p, down ? (fullVelB.getToggleState() ? 1.0f : 0.85f) : 0.0f, down); used = true; }
        }
        return used;
    }

    // play pad p (also used by tests and MIDI): goes straight into the audio engine, recorded when REC + PLAY are on
    void hit (int pad, float vel, bool on)
    {
        const int c = channelForPad (pad);
        if (c < 0) return;
        const int pitch = st.project.channels[(size_t) c].rootNote;
        st.engine.padHit (c, pitch, vel, on);
        if (on) { flash[(size_t) pad] = jmax (0.4f, vel); st.selectChannel (c); repaint(); }
    }

    // ---- dropping sounds
    bool isInterestedInFileDrag (const StringArray& f) override { return f.size() >= 1 && SoundIndex::isAudio (File (f[0])); }
    void fileDragMove (const StringArray&, int x, int y) override { setDropPad (padAt ({ x, y })); }
    void fileDragExit (const StringArray&) override { setDropPad (-1); }
    void filesDropped (const StringArray& f, int x, int y) override
    {
        setDropPad (-1);
        const int p = padAt ({ x, y });
        if (p >= 0) loadOnPad (p, File (f[0]), ModifierKeys::getCurrentModifiers().isShiftDown());
    }
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("file:"); }
    void itemDragMove (const SourceDetails& d) override { setDropPad (padAt (d.localPosition)); }
    void itemDragExit (const SourceDetails&) override { setDropPad (-1); }
    void itemDropped (const SourceDetails& d) override
    {
        setDropPad (-1);
        const int p = padAt (d.localPosition);
        if (p >= 0) loadOnPad (p, File (d.description.toString().fromFirstOccurrenceOf ("file:", false, false)), ModifierKeys::getCurrentModifiers().isShiftDown());
    }

    // put a sound on a pad: replace the pad's sound, add it as a layer, or make a new pad
    void loadOnPad (int pad, const File& f, bool asLayer)
    {
        if (! f.existsAsFile()) return;
        st.useSound (f);
        const int c = channelForPad (pad);
        st.checkpoint();
        if (c < 0)
        {
            auto ch = AppState::makeSampler (f);
            st.addChannel (ch);
            if (st.notify) st.notify ("New pad: " + f.getFileNameWithoutExtension());
            return;
        }
        auto& ch = st.project.channels[(size_t) c];
        if (asLayer && ch.type == InstType::Sampler)
        {
            if ((int) ch.layers.size() >= SampleLayer::kMax) { if (st.notify) st.notify ("A pad can hold the main sound plus " + String (SampleLayer::kMax) + " layers."); return; }
            st.edit ([&] (Project& p) { SampleLayer l; l.path = f.getFullPathName(); p.channels[(size_t) c].layers.push_back (l); }, true);
            if (st.notify) st.notify ("Layered " + f.getFileNameWithoutExtension() + " on " + ch.name + ". Right-click the pad > Layers to balance it.");
            return;
        }
        st.edit ([&] (Project& p)
        {
            auto& cc = p.channels[(size_t) c];
            cc.type = InstType::Sampler; cc.samplePath = f.getFullPathName(); cc.name = f.getFileNameWithoutExtension();
            cc.sampler.start = 0; cc.sampler.end = 1; cc.sampler.loopStart = 0; cc.sampler.loopEnd = 1;
        }, true);
    }

private:
    Rectangle<int> padRect (int p) const
    {
        // MPC layout: pad 1 bottom-left
        auto area = getLocalBounds().reduced (8).withTrimmedTop (28);
        const int row = 3 - p / 4, colI = p % 4;
        const int w = area.getWidth() / 4, h = area.getHeight() / 4;
        return Rectangle<int> (area.getX() + colI * w, area.getY() + row * h, w, h).reduced (4);
    }
    int padAt (Point<int> pt) const { for (int p = 0; p < kPads; ++p) if (padRect (p).contains (pt)) return p; return -1; }
    static juce_wchar keyForPad (int p)
    {
        static const char* rows[] = { "zxcv", "asdf", "qwer", "1234" };     // bottom row = pads 1-4
        return (juce_wchar) rows[p / 4][p % 4];
    }
    static int padForKey (juce_wchar ch)
    {
        ch = CharacterFunctions::toLowerCase (ch);
        for (int p = 0; p < kPads; ++p) if (keyForPad (p) == ch) return p;
        return -1;
    }
    void setDropPad (int p) { if (p != dropPad) { dropPad = p; repaint(); } }
    void updateButtons() { prevB.setEnabled (page > 0); nextB.setEnabled (page < numPages() - 1); }

    void padMenu (int p)
    {
        const int c = channelForPad (p);
        PopupMenu m;
        m.addItem (1, c < 0 ? "Load a sound on this pad..." : "Replace sound...");
        if (c >= 0)
        {
            const auto& ch = st.project.channels[(size_t) c];
            const bool smp = ch.type == InstType::Sampler;
            m.addItem (2, "Add a layer...", smp && (int) ch.layers.size() < SampleLayer::kMax);
            m.addItem (3, "Layers (" + String ((int) ch.layers.size()) + ")...", smp);
            m.addItem (4, "Open sampler editor (envelopes, pitch, loop...)", smp);
            PopupMenu choke;
            for (int g = 0; g <= 8; ++g) choke.addItem (100 + g, g == 0 ? String ("None") : "Group " + String (g), smp, smp && ch.sampler.chokeGroup == g);
            m.addSubMenu ("Choke group (e.g. closed hat stops open hat)", choke, smp);
            if (! smp) m.addSectionHeader ("Load a sound to use layers and choke groups");
        }
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (padRect (p))), [this, p, c] (int r)
        {
            if (r == 1 || r == 2)
            {
                chooser = std::make_unique<FileChooser> (r == 2 ? "Add a layer" : "Choose a sound", Packs::root(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, p, r] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) loadOnPad (p, fc.getResult(), r == 2); });
            }
            else if (r == 3 && c >= 0) CallOutBox::launchAsynchronously (std::make_unique<LayerEditor> (st, c), localAreaToGlobal (padRect (p)), nullptr);
            else if (r == 4 && c >= 0) { if (onOpenSampler) onOpenSampler (c); else CallOutBox::launchAsynchronously (std::make_unique<SamplerEditor> (st, c), localAreaToGlobal (padRect (p)), nullptr); }
            else if (r >= 100 && c >= 0) { st.checkpoint(); st.edit ([&] (Project& pr) { pr.channels[(size_t) c].sampler.chokeGroup = r - 100; }); st.engine.updateSynthParams (c); }
        });
    }

    void changeListenerCallback (ChangeBroadcaster*) override { page = jmin (page, numPages() - 1); updateButtons(); repaint(); }
    void timerCallback() override
    {
        bool any = false;
        for (auto& f : flash) if (f > 0.0f) { f = jmax (0.0f, f - 0.08f); any = true; }
        if (any) repaint();
    }

    AppState& st;
    TextButton prevB, nextB;
    ToggleButton fullVelB;
    std::array<float, kPads> flash {};
    std::array<bool, kPads> keyDown {};
    int page = 0, hoverPad = -1, dropPad = -1, mousePad = -1;
    std::unique_ptr<FileChooser> chooser;
};

} // namespace zs
