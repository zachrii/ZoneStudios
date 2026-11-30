// Zone Studios - Zone EQ 7: seven-band parametric EQ with cuts up to 48 dB per octave and a live analyser.
// Included from FX.h (uses the ZoneFX base). The older 3-band "Zone EQ" stays as it is so old projects sound the same.
#pragma once

namespace zs
{

struct EqBiquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    void set (double nb0, double nb1, double nb2, double a0, double na1, double na2) { b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0; }
    double magnitude (double w) const
    {
        const std::complex<double> z = std::polar (1.0, -w);
        return std::abs ((b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z));
    }
};

class ZoneEQ7 : public AnalyserFX
{
public:
    static constexpr int numBands = 7, maxSections = 4;
    enum Type { Off, LowPass, BandPass, HighPass, Notch, LowShelf, Peak, HighShelf };
    enum Slope { S12, Steep24, Steep36, Steep48, Gentle24, Gentle36, Gentle48 };
    struct Band { AudioParameterChoice *type, *slope; AudioParameterFloat *freq, *gain, *q; };
    std::array<Band, numBands> bands;

    ZoneEQ7() : AnalyserFX ("Zone EQ 7", "eq7", "Seven bands with cuts up to 48 dB per octave. Drag the dots")
    {
        static const float freqs[] { 63, 136, 294, 632, 1363, 2936, 6325 };
        for (int i = 0; i < numBands; ++i)
        {
            const String n = "b" + String (i + 1), t = "Band " + String (i + 1) + " ";
            auto& b = bands[(size_t) i];
            b.type  = addChoice (n + "t", t + "Type", typeNames(), i == 0 ? LowShelf : i == numBands - 1 ? HighShelf : Peak);
            b.freq  = addFloat (n + "f", t + "Freq", 20, 20000, freqs[i], 632, "Hz");
            b.gain  = addFloat (n + "g", t + "Gain", -18, 18, 0, 0, "dB");
            b.q     = addFloat (n + "q", t + "Q", 0.1f, 12.0f, 0.9f, 1.2f);
            b.slope = addChoice (n + "s", t + "Slope", slopeNames(), S12);
        }
        out = addFloat ("out", "Output", -18, 18, 0, 0, "dB");
    }
    static StringArray typeNames()  { return { "Off", "Low pass", "Band pass", "High pass", "Notch", "Low shelf", "Peak", "High shelf" }; }
    static StringArray slopeNames() { return { "12 dB/oct", "24 steep", "36 steep", "48 steep", "24 gentle", "36 gentle", "48 gentle" }; }
    AudioParameterFloat* out;
    AudioProcessorEditor* createEditor() override;

    // the filters of one band; returns how many sections it uses
    static int design (int type, int slope, double freq, double gainDb, double q, double sr, std::array<EqBiquad, maxSections>& s)
    {
        if (type == Off || ((type == Peak || type == LowShelf || type == HighShelf) && std::abs (gainDb) < 0.01)) return 0;
        const double w = MathConstants<double>::twoPi * jlimit (10.0, sr * 0.49, freq) / sr, c = std::cos (w), sn = std::sin (w);
        const double A = std::pow (10.0, gainDb / 40.0);
        if (type == LowPass || type == HighPass)
        {
            const int n = slope == S12 ? 1 : slope <= Steep48 ? slope + 1 : slope - Steep48 + 1;
            for (int k = 0; k < n; ++k)
            {
                // steep = Butterworth (-3 dB at the cutoff whatever the slope); gentle = the same filter repeated
                double sq = 0.70710678;
                if (slope >= Steep24 && slope <= Steep48) sq = 1.0 / (2.0 * std::cos (MathConstants<double>::pi * (2 * k + 1) / (4.0 * n)));
                const double al = sn / (2 * sq);
                if (type == LowPass) s[(size_t) k].set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
                else                 s[(size_t) k].set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
            }
            return n;
        }
        const double al = sn / (2 * jmax (0.05, q)), sA = 2 * std::sqrt (A) * al;
        switch (type)
        {
            case BandPass:  s[0].set (al, 0, -al, 1 + al, -2 * c, 1 - al); break;
            case Notch:     s[0].set (1, -2 * c, 1, 1 + al, -2 * c, 1 - al); break;
            case Peak:      s[0].set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); break;
            case LowShelf:  s[0].set (A * ((A + 1) - (A - 1) * c + sA), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sA), (A + 1) + (A - 1) * c + sA, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sA); break;
            case HighShelf: s[0].set (A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA), (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA); break;
            default: break;
        }
        return 1;
    }
    double responseDb (double hz) const
    {
        double m = 1;
        std::array<EqBiquad, maxSections> s;
        for (auto& b : bands)
        {
            const int n = design (b.type->getIndex(), b.slope->getIndex(), *b.freq, *b.gain, *b.q, sampleRate, s);
            for (int k = 0; k < n; ++k) m *= s[(size_t) k].magnitude (MathConstants<double>::twoPi * hz / sampleRate);
        }
        return Decibels::gainToDecibels (m, -120.0) + *out;
    }

protected:
    void prepareFX() override { for (auto& r : run) r = {}; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        for (int pos = 0; pos < n; pos += 32)
        {
            const int len = jmin (32, n - pos);
            const double k = 1.0 - std::exp (-len / (sampleRate * 0.01));       // knobs glide over 10 ms: no zipper noise
            for (int i = 0; i < numBands; ++i)
            {
                auto& r = run[(size_t) i]; const auto& p = bands[(size_t) i];
                const int type = p.type->getIndex(), slope = p.slope->getIndex();
                const double tf = std::log (p.freq->get()), tg = *p.gain, tq = std::log (p.q->get());
                const bool jump = type != r.type || slope != r.slope;
                if (jump) { if (r.type < 0) { r.f = tf; r.g = tg; r.q = tq; } r.type = type; r.slope = slope; r.clear(); }
                if (jump || r.f != tf || r.g != tg || r.q != tq)
                {
                    auto glide = [k] (double& v, double t) { v += (t - v) * k; if (std::abs (t - v) < 1e-4) v = t; };
                    glide (r.f, tf); glide (r.g, tg); glide (r.q, tq);
                    r.sections = design (type, slope, std::exp (r.f), r.g, std::exp (r.q), sampleRate, r.coeffs);
                    if (r.sections == 0) r.clear();
                }
                for (int s = 0; s < r.sections; ++s)
                {
                    const auto f = r.coeffs[(size_t) s];
                    for (int c = 0; c < 2; ++c)
                    {
                        float* d = b.getWritePointer (c) + pos;
                        double z1 = r.z1[c][s], z2 = r.z2[c][s];
                        for (int x = 0; x < len; ++x)
                        {
                            const double in = d[x], o = f.b0 * in + z1;
                            z1 = f.b1 * in - f.a1 * o + z2; z2 = f.b2 * in - f.a2 * o; d[x] = (float) o;
                        }
                        r.z1[c][s] = z1; r.z2[c][s] = z2;
                    }
                }
            }
        }
        if (const float o = *out; std::abs (o) > 0.005f) b.applyGain (0, n, db (o));
        AnalyserFX::processFX (b, n);
    }
private:
    struct Running
    {
        int type = -1, slope = 0, sections = 0; double f = 0, g = 0, q = 0;
        std::array<EqBiquad, maxSections> coeffs;
        double z1[2][maxSections] {}, z2[2][maxSections] {};
        void clear() { for (int c = 0; c < 2; ++c) for (int s = 0; s < maxSections; ++s) z1[c][s] = z2[c][s] = 0; }
    };
    std::array<Running, numBands> run;
};

// ------------------------------------------------------------------------------------------------ editor
class ZoneEQ7Editor : public AudioProcessorEditor, private Timer
{
public:
    explicit ZoneEQ7Editor (ZoneEQ7& p) : AudioProcessorEditor (p), eq (p)
    {
        for (int i = 0; i < ZoneEQ7::numBands; ++i)
        {
            auto* t = tabs.add (new TextButton (String (i + 1)));
            t->setClickingTogglesState (true); t->setRadioGroupId (7707); t->setTitle ("Band " + String (i + 1));
            setHelp (*t, "Choose band " + String (i + 1) + " to edit it with the controls below");
            t->onClick = [this, i] { select (i); };
            addAndMakeVisible (t);
        }
        type.addItemList (ZoneEQ7::typeNames(), 1); slope.addItemList (ZoneEQ7::slopeNames(), 1);
        type.setTitle ("Band type"); slope.setTitle ("Cut slope");
        setHelp (type, "What this band does: high pass removes lows, low pass removes highs, peak and shelf boost or cut");
        setHelp (slope, "How hard a low pass or high pass cuts. 48 steep removes the most");
        addAndMakeVisible (type); addAndMakeVisible (slope);
        const char* names[] { "FREQ", "GAIN", "Q", "OUTPUT" };
        for (int k = 0; k < 4; ++k)
        {
            knobs[(size_t) k].setTitle (names[k]); labels[(size_t) k].setText (names[k], dontSendNotification);
            const char* help[] { "The frequency this band works on", "How much this band boosts or cuts", "How narrow the band is: higher = narrower", "Overall level after the EQ" };
            setHelp (knobs[(size_t) k], help[k]);
            labels[(size_t) k].setJustificationType (Justification::centred); labels[(size_t) k].setFont (zfont (11.0f, true));
            addAndMakeVisible (knobs[(size_t) k]); addAndMakeVisible (labels[(size_t) k]);
        }
        outAtt = std::make_unique<SliderParameterAttachment> (*eq.out, knobs[3]);
        setSize (720, 470);
        select (0);
        startTimerHz (30);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (col::bg);
        g.setColour (col::accent); g.setFont (zfont (20.0f, true)); g.drawText ("ZONE EQ 7", 16, 8, 240, 26, Justification::centredLeft);
        g.setColour (col::dim); g.setFont (zfont (11.5f));
        g.drawText ("Drag a dot: frequency and gain. Mouse wheel: width. Double-click: reset.", 200, 8, getWidth() - 216, 26, Justification::centredRight);
        const auto r = graph();
        g.setColour (tok::surface0); g.fillRoundedRectangle (r, 6);
        g.saveState(); g.reduceClipRegion (r.toNearestInt());
        for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            g.setColour (tok::surface3); g.drawVerticalLine ((int) xFor (f), r.getY(), r.getBottom());
            g.setColour (col::dim); g.setFont (zfont (9.5f));
            g.drawText (f >= 1000 ? String (f / 1000, 0) + "k" : String ((int) f), (int) xFor (f) + 3, (int) r.getBottom() - 14, 30, 12, Justification::centredLeft);
        }
        for (int d = -12; d <= 12; d += 6)
        {
            g.setColour (d == 0 ? col::dim : tok::surface3); g.drawHorizontalLine ((int) yFor (d), r.getX(), r.getRight());
            g.setColour (col::dim); g.drawText (String (d), (int) r.getX() + 3, (int) yFor (d) - 12, 30, 12, Justification::centredLeft);
        }
        if (! spectrum.empty())
        {
            Path sp; sp.startNewSubPath (r.getX(), r.getBottom());
            for (float x = r.getX(); x < r.getRight(); x += 2)
            {
                const int bin = jlimit (1, (int) spectrum.size() - 1, (int) (hzAt (x) / (eq.getRate() * 0.5) * (double) spectrum.size()));
                sp.lineTo (x, r.getBottom() - jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (spectrum[(size_t) bin], -90.0f) + 90.0f) / 90.0f) * r.getHeight());
            }
            sp.lineTo (r.getRight(), r.getBottom()); sp.closeSubPath();
            g.setColour (col::accent.withAlpha (0.16f)); g.fillPath (sp);
        }
        Path curve; bool started = false;      // Path::isEmpty() stays true until the first line
        for (float x = r.getX(); x <= r.getRight(); x += 1.5f)
        {
            const float y = yFor (jmax (-60.0, eq.responseDb (hzAt (x))));
            if (! started) { curve.startNewSubPath (x, y); started = true; } else curve.lineTo (x, y);
        }
        g.setColour (col::accent); g.strokePath (curve, PathStrokeType (2.0f));
        for (int i = 0; i < ZoneEQ7::numBands; ++i)
        {
            const auto c = dot (i); const bool off = eq.bands[(size_t) i].type->getIndex() == ZoneEQ7::Off;
            g.setColour (off ? tok::surface3 : i == band ? col::accent : tok::surface2); g.fillEllipse (c.x - 9, c.y - 9, 18, 18);
            g.setColour (col::bone); g.drawEllipse (c.x - 9, c.y - 9, 18, 18, i == band ? 2.0f : 1.0f);
            g.setFont (zfont (10.5f, true)); g.drawText (String (i + 1), Rectangle<float> (c.x - 9, c.y - 9, 18, 18), Justification::centred);
        }
        g.restoreState();
        g.setColour (tok::surface3); g.drawRoundedRectangle (r, 6, 1);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (16).removeFromBottom (128);
        auto row = r.removeFromTop (26);
        for (auto* t : tabs) { t->setBounds (row.removeFromLeft (38)); row.removeFromLeft (4); }
        row.removeFromLeft (10); type.setBounds (row.removeFromLeft (130)); row.removeFromLeft (8); slope.setBounds (row.removeFromLeft (130));
        r.removeFromTop (8);
        const int cw = r.getWidth() / 4;
        for (int k = 0; k < 4; ++k)
        {
            auto cell = r.removeFromLeft (cw);
            labels[(size_t) k].setBounds (cell.removeFromBottom (18));
            knobs[(size_t) k].setBounds (cell.withSizeKeepingCentre (60, 60));
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        const int i = bandAt (e.position); dragging = i >= 0;
        if (i < 0) return;
        select (i);
        begin (true);
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (! dragging) return;
        auto& b = eq.bands[(size_t) band];
        *b.freq = (float) jlimit (20.0, 20000.0, hzAt (e.position.x));
        if (hasGain (band)) *b.gain = (float) jlimit (-18.0, 18.0, dbAt (e.position.y));
    }
    void mouseUp (const MouseEvent&) override { if (dragging) begin (false); dragging = false; }
    void mouseDoubleClick (const MouseEvent& e) override
    {
        const int i = bandAt (e.position); if (i < 0) return;
        auto& b = eq.bands[(size_t) i];
        for (RangedAudioParameter* p : std::initializer_list<RangedAudioParameter*> { b.gain, b.q }) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        const int i = bandAt (e.position) >= 0 ? bandAt (e.position) : band;
        if (! graph().contains (e.position)) return;
        auto& q = *eq.bands[(size_t) i].q;
        q.beginChangeGesture(); q = jlimit (0.1f, 12.0f, q.get() * std::exp2 (w.deltaY * 1.5f)); q.endChangeGesture();
    }

private:
    Rectangle<float> graph() const { return getLocalBounds().reduced (16).withTrimmedTop (24).withTrimmedBottom (140).toFloat(); }
    float xFor (double hz) const { const auto r = graph(); return r.getX() + (float) (std::log (hz / 20.0) / std::log (1000.0)) * r.getWidth(); }
    double hzAt (float x) const { const auto r = graph(); return 20.0 * std::pow (1000.0, (x - r.getX()) / r.getWidth()); }
    float yFor (double d) const { const auto r = graph(); return r.getCentreY() - (float) (d / 20.0) * r.getHeight() * 0.5f; }
    double dbAt (float y) const { const auto r = graph(); return (r.getCentreY() - y) / (r.getHeight() * 0.5f) * 20.0; }
    bool hasGain (int i) const { return eq.bands[(size_t) i].type->getIndex() >= ZoneEQ7::LowShelf; }
    Point<float> dot (int i) const { auto& b = eq.bands[(size_t) i]; return { xFor (b.freq->get()), yFor (hasGain (i) ? (double) b.gain->get() : 0.0) }; }
    int bandAt (Point<float> p) const
    {
        int best = -1; float bd = 16.0f;
        for (int i = 0; i < ZoneEQ7::numBands; ++i) if (const float d = dot (i).getDistanceFrom (p); d < bd) { bd = d; best = i; }
        return best;
    }
    void begin (bool start)
    {
        auto& b = eq.bands[(size_t) band];
        for (RangedAudioParameter* p : std::initializer_list<RangedAudioParameter*> { b.freq, b.gain }) { if (start) p->beginChangeGesture(); else p->endChangeGesture(); }
    }
    void select (int i)
    {
        band = i;
        auto& b = eq.bands[(size_t) i];
        typeAtt.reset(); slopeAtt.reset(); for (auto& a : att) a.reset();
        typeAtt = std::make_unique<ComboBoxParameterAttachment> (*b.type, type);
        slopeAtt = std::make_unique<ComboBoxParameterAttachment> (*b.slope, slope);
        AudioParameterFloat* ps[] { b.freq, b.gain, b.q };
        for (size_t k = 0; k < 3; ++k)
        {
            att[k] = std::make_unique<SliderParameterAttachment> (*ps[k], knobs[k]);
            knobs[k].setDoubleClickReturnValue (true, static_cast<RangedAudioParameter*> (ps[k])->convertFrom0to1 (static_cast<RangedAudioParameter*> (ps[k])->getDefaultValue()));
        }
        tabs[i]->setToggleState (true, dontSendNotification);
        repaint();
    }
    void timerCallback() override
    {
        auto& b = eq.bands[(size_t) band];
        labels[0].setText ("FREQ " + String (roundToInt (b.freq->get())) + " Hz", dontSendNotification);
        labels[1].setText ("GAIN " + String (b.gain->get(), 1) + " dB", dontSendNotification);
        labels[2].setText ("Q " + String (b.q->get(), 2), dontSendNotification);
        labels[3].setText ("OUTPUT " + String (eq.out->get(), 1) + " dB", dontSendNotification);
        const int t = b.type->getIndex();
        knobs[1].setEnabled (hasGain (band)); slope.setEnabled (t == ZoneEQ7::LowPass || t == ZoneEQ7::HighPass);
        knobs[2].setEnabled (! slope.isEnabled());
        eq.copyLatest (buf, 4096);
        data.assign (8192, 0.0f);
        for (int i = 0; i < 4096; ++i) data[(size_t) i] = buf[(size_t) i] * (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / 4095.0f));
        fft.performFrequencyOnlyForwardTransform (data.data());
        spectrum.resize (2048);
        for (size_t i = 0; i < 2048; ++i) spectrum[i] = spectrum[i] * 0.75f + data[i] / 1024.0f * 0.25f;
        repaint (graph().toNearestInt());
    }

    ZoneEQ7& eq; int band = 0; bool dragging = false;
    OwnedArray<TextButton> tabs; ComboBox type, slope;
    std::array<MiniKnob, 4> knobs; std::array<Label, 4> labels;
    std::unique_ptr<ComboBoxParameterAttachment> typeAtt, slopeAtt;
    std::array<std::unique_ptr<SliderParameterAttachment>, 3> att; std::unique_ptr<SliderParameterAttachment> outAtt;
    dsp::FFT fft { 12 }; std::vector<float> buf, data, spectrum;
};

inline AudioProcessorEditor* ZoneEQ7::createEditor() { return new ZoneEQ7Editor (*this); }

} // namespace zs
