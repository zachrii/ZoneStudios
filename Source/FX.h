// Zone Studios - built-in effects (all original): EQ, Compressor (sidechain), Reverb, Delay, Limiter,
// Venom distortion, Fang Split (transient / sustain splitter) and Coil Time (tempo-synced gate & time FX).
#pragma once
#include "Model.h"
#include "Theme.h"
#include <juce_dsp/juce_dsp.h>

namespace zs
{

// ------------------------------------------------------------------------------------------------ base
class ZoneFX : public AudioPluginInstance
{
public:
    ZoneFX (const String& displayName, const String& fxId, const String& blurbText)
        : AudioPluginInstance (BusesProperties().withInput ("In", AudioChannelSet::stereo()).withOutput ("Out", AudioChannelSet::stereo())),
          title (displayName), id (fxId), blurb (blurbText) {}

    const String title, id, blurb;

    // engine hooks
    const AudioBuffer<float>* sidechain = nullptr;     // filled by the engine when sidechainTrack() > 0
    virtual int sidechainTrack() const { return 0; }
    // extra outputs routed to other inserts (Fang Split)
    AudioBuffer<float> extraA, extraB;
    virtual int extraTargetA() const { return 0; }
    virtual int extraTargetB() const { return 0; }

    static String identifierFor (const String& fxId) { return "zone:" + fxId; }

    void fillInPluginDescription (PluginDescription& d) const override
    {
        d.name = title; d.descriptiveName = blurb; d.pluginFormatName = "Zone";
        d.category = "Effect"; d.manufacturerName = "Zone Studios"; d.version = "1.0";
        d.fileOrIdentifier = identifierFor (id); d.uniqueId = d.deprecatedUid = id.hashCode();
        d.isInstrument = false; d.numInputChannels = 2; d.numOutputChannels = 2;
    }

    const String getName() const override { return title; }
    void prepareToPlay (double sr, int block) override
    {
        sampleRate = sr; maxBlock = block;
        extraA.setSize (2, jmax (block, 4096)); extraB.setSize (2, jmax (block, 4096));
        prepareFX();
    }
    void releaseResources() override {}
    double getTailLengthSeconds() const override { return 2.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; }
    void changeProgramName (int, const String&) override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    { return l.getMainOutputChannelSet() == AudioChannelSet::stereo() && l.getMainInputChannelSet() == AudioChannelSet::stereo(); }

    void getStateInformation (MemoryBlock& mb) override
    {
        XmlElement x ("ZoneFX"); x.setAttribute ("id", id);
        for (auto* p : getParameters())
            // 6 decimals: far finer than any knob can be set, and it reads back as exactly the same text, so saving
            // and reopening a project never nudges a setting (full float precision drifted in the last digit)
            if (auto* rp = dynamic_cast<RangedAudioParameter*> (p)) x.setAttribute (rp->getParameterID(), String (rp->getValue(), 6));
        copyXmlToBinary (x, mb);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto x = getXmlFromBinary (data, size))
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
                    if (x->hasAttribute (rp->getParameterID())) rp->setValueNotifyingHost ((float) x->getDoubleAttribute (rp->getParameterID()));
    }

    void processBlock (AudioBuffer<float>& b, MidiBuffer&) override
    {
        if (b.getNumChannels() < 2) return;
        processFX (b, b.getNumSamples());
    }

    float bpm() const
    {
        if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto t = pos->getBpm()) return (float) *t;
        return 120.0f;
    }
    double ppq (bool& playing) const
    {
        playing = false;
        if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) { playing = pos->getIsPlaying(); if (auto q = pos->getPpqPosition()) return *q; }
        return 0;
    }

protected:
    virtual void prepareFX() = 0;
    virtual void processFX (AudioBuffer<float>& b, int n) = 0;

    AudioParameterFloat* addFloat (const String& pid, const String& name, float lo, float hi, float def, float skewCentre = 0, const String& unit = {})
    {
        NormalisableRange<float> r (lo, hi);
        if (skewCentre > lo && skewCentre < hi) r.setSkewForCentre (skewCentre);
        auto* p = new AudioParameterFloat (ParameterID { pid, 1 }, name, r, def, AudioParameterFloatAttributes().withLabel (unit));
        addParam (p); return p;
    }
    AudioParameterChoice* addChoice (const String& pid, const String& name, const StringArray& items, int def)
    {
        auto* p = new AudioParameterChoice (ParameterID { pid, 1 }, name, items, def);
        addParam (p); return p;
    }
    void addParam (RangedAudioParameter* p)
    {
        auto g = std::make_unique<AudioProcessorParameterGroup> (p->getParameterID() + "_g", p->getName (32), "|");
        g->addChild (std::unique_ptr<RangedAudioParameter> (p));
        addHostedParameterGroup (std::move (g));
    }
    static StringArray insertChoices (const String& first)
    {
        StringArray s { first };
        for (int i = 1; i < kNumMixerTracks; ++i) s.add ("Insert " + String (i));
        return s;
    }
    static float db (float d) { return Decibels::decibelsToGain (d); }

    double sampleRate = 44100.0; int maxBlock = 512;
};

// ------------------------------------------------------------------------------------------------ EQ
class ZoneEQ : public ZoneFX
{
public:
    ZoneEQ() : ZoneFX ("Zone EQ", "eq", "Shape the tone: cut mud, add air")
    {
        lowCut  = addFloat ("lowcut", "Low Cut", 20, 1000, 20, 120, "Hz");
        lowGain = addFloat ("low", "Low", -15, 15, 0, 0, "dB");
        midFreq = addFloat ("midf", "Mid Freq", 200, 8000, 1000, 1200, "Hz");
        midGain = addFloat ("mid", "Mid", -15, 15, 0, 0, "dB");
        midQ    = addFloat ("midq", "Mid Width", 0.3f, 5.0f, 0.9f, 1.2f);
        highGain= addFloat ("high", "High", -15, 15, 0, 0, "dB");
        hiCut   = addFloat ("hicut", "High Cut", 2000, 20000, 20000, 9000, "Hz");
    }
private:
    void prepareFX() override { for (auto& ch : f) for (auto& s : ch) s.reset(); last = {}; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const std::array<float, 7> now { *lowCut, *lowGain, *midFreq, *midGain, *midQ, *highGain, *hiCut };
        if (now != last)
        {
            last = now;
            using C = dsp::IIR::Coefficients<float>;
            const double sr = sampleRate;
            std::array<C::Ptr, 5> c { C::makeHighPass (sr, now[0], 0.707f), C::makeLowShelf (sr, 120.0, 0.7f, db (now[1])),
                                      C::makePeakFilter (sr, now[2], now[4], db (now[3])), C::makeHighShelf (sr, 8000.0, 0.7f, db (now[5])),
                                      C::makeLowPass (sr, jmin ((double) now[6], sr * 0.45), 0.707f) };
            for (auto& ch : f) for (size_t i = 0; i < 5; ++i) ch[i].coefficients = c[i];
        }
        for (int c = 0; c < 2; ++c)
        {
            float* d = b.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                float x = d[i];
                if (last[0] > 21) x = f[(size_t) c][0].processSample (x);
                if (std::abs (last[1]) > 0.05f) x = f[(size_t) c][1].processSample (x);
                if (std::abs (last[3]) > 0.05f) x = f[(size_t) c][2].processSample (x);
                if (std::abs (last[5]) > 0.05f) x = f[(size_t) c][3].processSample (x);
                if (last[6] < 19900) x = f[(size_t) c][4].processSample (x);
                d[i] = x;
            }
        }
    }
    AudioParameterFloat *lowCut, *lowGain, *midFreq, *midGain, *midQ, *highGain, *hiCut;
    std::array<std::array<dsp::IIR::Filter<float>, 5>, 2> f;
    std::array<float, 7> last {};
};

// ------------------------------------------------------------------------------------------------ compressor
class ZoneComp : public ZoneFX
{
public:
    ZoneComp() : ZoneFX ("Zone Comp", "comp", "Control dynamics. Set SIDECHAIN to duck under your kick")
    {
        thresh  = addFloat ("thresh", "Threshold", -60, 0, -18, 0, "dB");
        ratio   = addFloat ("ratio", "Ratio", 1, 20, 4, 4);
        attack  = addFloat ("attack", "Attack", 0.1f, 100, 10, 10, "ms");
        release = addFloat ("release", "Release", 10, 1000, 120, 150, "ms");
        makeup  = addFloat ("makeup", "Makeup", 0, 24, 0, 0, "dB");
        mix     = addFloat ("mix", "Mix", 0, 1, 1);
        sc      = addChoice ("sc", "Sidechain", insertChoices ("Off (self)"), 0);
    }
    int sidechainTrack() const override { return sc->getIndex(); }
    std::atomic<float> reduction { 0 };
private:
    void prepareFX() override { env = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const float th = *thresh, r = *ratio, mk = db (*makeup), m = *mix;
        const float aC = std::exp (-1.0f / (float) (sampleRate * *attack * 0.001)), rC = std::exp (-1.0f / (float) (sampleRate * *release * 0.001));
        const bool useSc = sidechain != nullptr && sc->getIndex() > 0;
        float maxRed = 0;
        float* L = b.getWritePointer (0); float* R = b.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float det = useSc ? jmax (std::abs (sidechain->getSample (0, i)), std::abs (sidechain->getSample (1, i)))
                                    : jmax (std::abs (L[i]), std::abs (R[i]));
            const float lvl = Decibels::gainToDecibels (det, -120.0f);
            const float over = lvl - th;
            float red = 0;
            if (over > 3) red = over * (1 - 1 / r);
            else if (over > -3) { const float k = over + 3; red = (1 - 1 / r) * k * k / 12.0f; }   // soft knee
            env = red > env ? aC * env + (1 - aC) * red : rC * env + (1 - rC) * red;
            const float g = db (-env) * mk;
            L[i] = L[i] * (1 - m) + L[i] * g * m; R[i] = R[i] * (1 - m) + R[i] * g * m;
            maxRed = jmax (maxRed, env);
        }
        reduction = maxRed;
    }
    AudioParameterFloat *thresh, *ratio, *attack, *release, *makeup, *mix; AudioParameterChoice* sc;
    float env = 0;
};

// ------------------------------------------------------------------------------------------------ reverb
class ZoneVerb : public ZoneFX
{
public:
    ZoneVerb() : ZoneFX ("Zone Verb", "verb", "Space and depth - put it on vocals, snares and pads")
    {
        size  = addFloat ("size", "Size", 0, 1, 0.6f);
        damp  = addFloat ("damp", "Damping", 0, 1, 0.45f);
        width = addFloat ("width", "Width", 0, 1, 1.0f);
        pre   = addFloat ("pre", "Pre-delay", 0, 200, 20, 0, "ms");
        lowcut= addFloat ("lowcut", "Wet Low Cut", 20, 1000, 200, 200, "Hz");
        mix   = addFloat ("mix", "Mix", 0, 1, 0.25f);
    }
    AudioParameterFloat *size, *damp, *width, *pre, *lowcut, *mix;
private:
    void prepareFX() override
    {
        verb.setSampleRate (sampleRate); verb.reset();
        preBuf.setSize (2, (int) (sampleRate * 0.25) + 1); preBuf.clear(); w = 0;
        wet.setSize (2, jmax (maxBlock, 4096));
        hpL.reset(); hpR.reset();
    }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        Reverb::Parameters p; p.roomSize = *size; p.damping = *damp; p.width = *width; p.wetLevel = 1; p.dryLevel = 0;
        verb.setParameters (p);
        if (n > wet.getNumSamples()) return;
        const int pd = jlimit (0, preBuf.getNumSamples() - 1, (int) (*pre * 0.001 * sampleRate));
        const int len = preBuf.getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c) preBuf.setSample (c, w, b.getSample (c, i));
            const int r = (w - pd + len) % len;
            wet.setSample (0, i, preBuf.getSample (0, r)); wet.setSample (1, i, preBuf.getSample (1, r));
            w = (w + 1) % len;
        }
        verb.processStereo (wet.getWritePointer (0), wet.getWritePointer (1), n);
        const auto c = dsp::IIR::ArrayCoefficients<float>::makeHighPass (sampleRate, *lowcut);      // no memory is allocated here
        *hpL.coefficients = c; *hpR.coefficients = c;
        const float m = *mix;
        for (int i = 0; i < n; ++i)
        {
            b.setSample (0, i, b.getSample (0, i) * (1 - m * 0.5f) + hpL.processSample (wet.getSample (0, i)) * m);
            b.setSample (1, i, b.getSample (1, i) * (1 - m * 0.5f) + hpR.processSample (wet.getSample (1, i)) * m);
        }
    }
    Reverb verb; AudioBuffer<float> preBuf, wet; int w = 0;
    dsp::IIR::Filter<float> hpL, hpR;
};

// ------------------------------------------------------------------------------------------------ delay
class ZoneDelay : public ZoneFX
{
public:
    ZoneDelay() : ZoneFX ("Zone Delay", "delay", "Tempo-synced echoes")
    {
        time = addChoice ("time", "Time", { "1/16", "1/8", "1/8 dotted", "1/8 triplet", "1/4", "1/4 dotted", "1/4 triplet", "1/2" }, 2);
        fb   = addFloat ("fb", "Feedback", 0, 0.95f, 0.4f);
        tone = addFloat ("tone", "Tone", 500, 18000, 5000, 4000, "Hz");
        mode = addChoice ("mode", "Mode", { "Stereo", "Ping-Pong" }, 1);
        mix  = addFloat ("mix", "Mix", 0, 1, 0.25f);
    }
private:
    void prepareFX() override { line.setSize (2, (int) (sampleRate * 4) + 2); line.clear(); w = 0; lp[0] = lp[1] = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        static const double beats[] = { 0.25, 0.5, 0.75, 1.0 / 3.0, 1.0, 1.5, 2.0 / 3.0, 2.0 };
        const int len = line.getNumSamples();
        const int d = jlimit (1, len - 1, (int) (beats[time->getIndex()] * 60.0 / bpm() * sampleRate));
        const float f = *fb, m = *mix, a = std::exp (-2.0f * MathConstants<float>::pi * *tone / (float) sampleRate);
        const bool ping = mode->getIndex() == 1;
        for (int i = 0; i < n; ++i)
        {
            const int r = (w - d + len) % len;
            float dl = line.getSample (0, r), dr = line.getSample (1, r);
            const float inL = b.getSample (0, i), inR = b.getSample (1, i);
            lp[0] = dl * (1 - a) + lp[0] * a; lp[1] = dr * (1 - a) + lp[1] * a;
            if (ping) { line.setSample (0, w, (inL + inR) * 0.5f + lp[1] * f); line.setSample (1, w, lp[0] * f); }
            else { line.setSample (0, w, inL + lp[0] * f); line.setSample (1, w, inR + lp[1] * f); }
            b.setSample (0, i, inL + dl * m); b.setSample (1, i, inR + dr * m);
            w = (w + 1) % len;
        }
    }
    AudioParameterChoice *time, *mode; AudioParameterFloat *fb, *tone, *mix;
    AudioBuffer<float> line; int w = 0; float lp[2] {};
};

// ------------------------------------------------------------------------------------------------ limiter
class ZoneLimiter : public ZoneFX
{
public:
    ZoneLimiter() : ZoneFX ("Zone Limiter", "limiter", "Make it loud without clipping - put it last on the Master")
    {
        gain    = addFloat ("gain", "Gain", 0, 24, 0, 0, "dB");
        ceiling = addFloat ("ceil", "Ceiling", -12, 0, -0.3f, 0, "dB");
        release = addFloat ("release", "Release", 10, 500, 80, 80, "ms");
    }
    std::atomic<float> reduction { 0 };
private:
    void prepareFX() override
    {
        look = jmax (1, (int) (sampleRate * 0.0015));
        setLatencySamples (look);
        dl.setSize (2, look + 1); dl.clear(); gbuf.assign ((size_t) look + 1, 1.0f); w = 0; g = 1;
    }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const float pre = db (*gain), ceil = db (*ceiling);
        const float rc = std::exp (-1.0f / (float) (sampleRate * *release * 0.001));
        const int len = look + 1; float maxRed = 0;
        for (int i = 0; i < n; ++i)
        {
            const float l = b.getSample (0, i) * pre, r = b.getSample (1, i) * pre;
            const float pk = jmax (std::abs (l), std::abs (r));
            gbuf[(size_t) w] = pk > ceil ? ceil / pk : 1.0f;
            dl.setSample (0, w, l); dl.setSample (1, w, r);
            float need = 1.0f; for (float v : gbuf) need = jmin (need, v);          // look-ahead minimum
            g = need < g ? need : rc * g + (1 - rc) * need;
            const int rd = (w + 1) % len;
            b.setSample (0, i, jlimit (-ceil, ceil, dl.getSample (0, rd) * g));
            b.setSample (1, i, jlimit (-ceil, ceil, dl.getSample (1, rd) * g));
            w = rd;
            maxRed = jmax (maxRed, -Decibels::gainToDecibels (g));
        }
        reduction = maxRed;
    }
    AudioParameterFloat *gain, *ceiling, *release;
    AudioBuffer<float> dl; std::vector<float> gbuf; int look = 64, w = 0; float g = 1;
};

// ------------------------------------------------------------------------------------------------ distortion
class Venom : public ZoneFX
{
public:
    Venom() : ZoneFX ("Venom", "venom", "Distortion - from warm saturation to destroyed 808s")
    {
        drive = addFloat ("drive", "Drive", 0, 36, 9, 0, "dB");
        modeP = addChoice ("mode", "Type", { "Tube", "Hard Clip", "Fold", "Crush" }, 0);
        tone  = addFloat ("tone", "Tone", 800, 20000, 9000, 4000, "Hz");
        mix   = addFloat ("mix", "Mix", 0, 1, 1);
        out   = addFloat ("out", "Output", -24, 6, -3, 0, "dB");
    }
private:
    void prepareFX() override { lp[0] = lp[1] = 0; hold[0] = hold[1] = 0; cnt = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const float g = db (*drive), o = db (*out), m = *mix;
        const float a = std::exp (-2.0f * MathConstants<float>::pi * *tone / (float) sampleRate);
        const int mode = modeP->getIndex();
        for (int c = 0; c < 2; ++c)
        {
            float* d = b.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                const float x = d[i]; float y = x * g;
                switch (mode)
                {
                    case 0: y = std::tanh (y + 0.1f * y * y) - std::tanh (0.0f); break;
                    case 1: y = jlimit (-0.8f, 0.8f, y); break;
                    case 2: { y = std::sin (y * 1.5f); break; }
                    default:
                    {
                        const float steps = 32.0f - jmin (28.0f, *drive * 0.8f);
                        if ((cnt + i) % 4 == 0) hold[c] = std::round (y * steps) / steps;
                        y = jlimit (-1.0f, 1.0f, hold[c]);
                    }
                }
                lp[c] = y * (1 - a) + lp[c] * a;
                d[i] = (x * (1 - m) + lp[c] * m) * o;
            }
        }
        cnt += n;
    }
    AudioParameterFloat *drive, *tone, *mix, *out; AudioParameterChoice* modeP;
    float lp[2] {}, hold[2] {}; int cnt = 0;
};

// ------------------------------------------------------------------------------------------------ transient / sustain splitter
class FangSplit : public ZoneFX
{
public:
    FangSplit() : ZoneFX ("Fang Split", "fangsplit", "Splits sound into the HIT and the BODY so you can shape or route each one")
    {
        sens     = addFloat ("sens", "Sensitivity", 0.2f, 3, 1);
        tGain    = addFloat ("tgain", "Hit Level", -24, 12, 0, 0, "dB");
        sGain    = addFloat ("sgain", "Body Level", -24, 12, 0, 0, "dB");
        tTone    = addFloat ("ttone", "Hit Tone", -1, 1, 0);
        sTone    = addFloat ("stone", "Body Tone", -1, 1, 0);
        tTo      = addChoice ("tto", "Hit Goes To", insertChoices ("This track"), 0);
        sTo      = addChoice ("sto", "Body Goes To", insertChoices ("This track"), 0);
    }
    int extraTargetA() const override { return tTo->getIndex(); }
    int extraTargetB() const override { return sTo->getIndex(); }
    std::atomic<float> transientLevel { 0 };     // can be watched as a controller
private:
    void prepareFX() override { fast = slow = 0; for (auto& z : tl) z = 0; for (auto& z : sl) z = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const float fa = std::exp (-1.0f / (float) (sampleRate * 0.0008)), fr = std::exp (-1.0f / (float) (sampleRate * 0.02));
        const float sa = std::exp (-1.0f / (float) (sampleRate * 0.02)),   sr2 = std::exp (-1.0f / (float) (sampleRate * 0.25));
        const float tg = db (*tGain), sg = db (*sGain), k = *sens;
        const float a = std::exp (-2.0f * MathConstants<float>::pi * 1500.0f / (float) sampleRate);
        const bool tAway = tTo->getIndex() > 0, sAway = sTo->getIndex() > 0;
        if (n > extraA.getNumSamples()) return;
        extraA.clear (0, n); extraB.clear (0, n);
        float tmax = 0;
        for (int i = 0; i < n; ++i)
        {
            const float lvl = jmax (std::abs (b.getSample (0, i)), std::abs (b.getSample (1, i)));
            fast = lvl > fast ? fa * fast + (1 - fa) * lvl : fr * fast + (1 - fr) * lvl;
            slow = lvl > slow ? sa * slow + (1 - sa) * lvl : sr2 * slow + (1 - sr2) * lvl;
            const float t = jlimit (0.0f, 1.0f, fast > 1e-6f ? (fast - slow) / fast * k * 2.0f : 0.0f);
            tmax = jmax (tmax, t);
            for (int c = 0; c < 2; ++c)
            {
                const float x = b.getSample (c, i);
                float th = x * t, su = x * (1 - t);
                // tilt each part: + = brighter, - = darker
                tl[c] = th * (1 - a) + tl[c] * a; sl[c] = su * (1 - a) + sl[c] * a;
                const float tt = *tTone, st = *sTone;
                th = tt >= 0 ? th + (th - tl[c]) * tt * 1.5f : th + (tl[c] - th) * -tt;
                su = st >= 0 ? su + (su - sl[c]) * st * 1.5f : su + (sl[c] - su) * -st;
                th *= tg; su *= sg;
                float here = 0;
                if (tAway) extraA.setSample (c, i, th); else here += th;
                if (sAway) extraB.setSample (c, i, su); else here += su;
                b.setSample (c, i, here);
            }
        }
        transientLevel = tmax;
    }
    AudioParameterFloat *sens, *tGain, *sGain, *tTone, *sTone; AudioParameterChoice *tTo, *sTo;
    float fast = 0, slow = 0, tl[2] {}, sl[2] {};
};

// ------------------------------------------------------------------------------------------------ tempo gate & time effects
class CoilTime : public ZoneFX
{
public:
    CoilTime() : ZoneFX ("Coil Time", "coiltime", "Tempo-synced gating, pumping, stutters, tape stops and half-time")
    {
        vol   = addChoice ("vol", "Volume Pattern", { "Off", "1/4 Gate", "1/8 Gate", "1/16 Gate", "Trance Gate", "Pump", "Dotted Gate", "Fade Out Bar", "Swell" }, 0);
        tim   = addChoice ("time", "Time Pattern", { "Off", "Half Speed", "Tape Stop", "Stutter 1/8", "Stutter 1/16", "Reverse 1/4", "Repeat Beat 1" }, 0);
        depth = addFloat ("depth", "Depth", 0, 1, 1);
        smooth= addFloat ("smooth", "Smooth", 0.5f, 20, 3, 0, "ms");
        mix   = addFloat ("mix", "Mix", 0, 1, 1);
    }
private:
    void prepareFX() override { hist.setSize (2, (int) (sampleRate * 12) + 1); hist.clear(); now = 0; gs = 1; }
    float volumeAt (double beatPos) const
    {
        const double s = beatPos * 4.0;                   // in 16ths
        const double f16 = s - std::floor (s), f8 = beatPos * 2 - std::floor (beatPos * 2), f4 = beatPos - std::floor (beatPos);
        switch (vol->getIndex())
        {
            case 1: return f4 < 0.5 ? 1.0f : 0.0f;
            case 2: return f8 < 0.5 ? 1.0f : 0.0f;
            case 3: return f16 < 0.55 ? 1.0f : 0.0f;
            case 4: { static const int pat[16] = { 1,0,1,1, 0,1,1,0, 1,0,1,1, 0,1,0,1 }; return (float) pat[(int) std::fmod (s, 16.0)] * (f16 < 0.7 ? 1.0f : 0.0f); }
            case 5: return (float) jlimit (0.0, 1.0, std::pow (f4, 0.5) * 1.05);
            case 6: return std::fmod (s, 3.0) < 1.5 ? 1.0f : 0.0f;
            case 7: { const double bar = std::fmod (beatPos, 4.0) / 4.0; return (float) (1.0 - bar); }
            case 8: { const double bar = std::fmod (beatPos, 4.0) / 4.0; return (float) (bar * bar); }
            default: return 1.0f;
        }
    }
    // returns how many samples back in history to read (0 = live)
    double timeOffset (double beatPos, double spb) const
    {
        const double inBar = std::fmod (beatPos, 4.0), inBeat = beatPos - std::floor (beatPos);
        switch (tim->getIndex())
        {
            case 1: return inBar * 0.5 * spb;                                  // half speed through each bar
            case 2: { const double t = inBar / 4.0; return (t * t * 0.5) * 4.0 * spb; }   // decelerate
            case 3: { const double e = 0.5; const double in = std::fmod (inBeat, e); return (inBeat - in) * spb; }
            case 4: { const double e = 0.25; const double in = std::fmod (inBeat, e); return (inBeat - in) * spb; }
            case 5: { const double in = inBeat; return 2.0 * in * spb; }       // play the previous beat backwards
            case 6: return std::floor (inBar) * spb;                           // keep repeating beat 1
            default: return 0;
        }
    }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        bool playing; const double q0 = ppq (playing);
        const double spb = 60.0 / bpm() * sampleRate;
        const int len = hist.getNumSamples();
        const float d = *depth, m = *mix;
        const float sc = std::exp (-1.0f / (float) (sampleRate * *smooth * 0.001));
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c) hist.setSample (c, (int) (now % len), b.getSample (c, i));
            const double beat = q0 + i / spb;
            float l = b.getSample (0, i), r = b.getSample (1, i);
            if (playing && tim->getIndex() > 0)
            {
                const double back = jlimit (0.0, (double) len - 2, timeOffset (beat, spb));
                const double rp = (double) now - back;
                const int64 i0 = (int64) std::floor (rp); const float fr = (float) (rp - (double) i0);
                auto at = [&] (int c, int64 k) { return hist.getSample (c, (int) (((k % len) + len) % len)); };
                l = at (0, i0) + (at (0, i0 + 1) - at (0, i0)) * fr;
                r = at (1, i0) + (at (1, i0 + 1) - at (1, i0)) * fr;
            }
            const float target = playing ? 1.0f - d * (1.0f - volumeAt (beat)) : 1.0f;
            gs = sc * gs + (1 - sc) * target;
            l *= gs; r *= gs;
            b.setSample (0, i, b.getSample (0, i) * (1 - m) + l * m);
            b.setSample (1, i, b.getSample (1, i) * (1 - m) + r * m);
            ++now;
        }
    }
    AudioParameterChoice *vol, *tim; AudioParameterFloat *depth, *smooth, *mix;
    AudioBuffer<float> hist; int64 now = 0; float gs = 1;
};

// ------------------------------------------------------------------------------------------------ modulation helpers
struct ZDelayLine
{
    AudioBuffer<float> buf; int w = 0;
    void prepare (int len) { buf.setSize (2, jmax (8, len)); buf.clear(); w = 0; }
    void push (float l, float r) { buf.setSample (0, w, l); buf.setSample (1, w, r); w = (w + 1) % buf.getNumSamples(); }
    float read (int ch, double delaySamples) const
    {
        const int len = buf.getNumSamples();
        double rp = w - 1 - delaySamples; while (rp < 0) rp += len;
        const int i0 = (int) rp; const float f = (float) (rp - i0);
        const float a = buf.getSample (ch, i0 % len), b = buf.getSample (ch, (i0 + 1) % len);
        return a + (b - a) * f;
    }
};

// ------------------------------------------------------------------------------------------------ chorus / flanger / vibrato
class ZoneChorus : public ZoneFX
{
public:
    ZoneChorus() : ZoneFX ("Zone Chorus", "chorus", "Chorus, flanger and vibrato - width and movement")
    {
        mode  = addChoice ("mode", "Mode", { "Chorus", "Flanger", "Vibrato" }, 0);
        rate  = addFloat ("rate", "Rate", 0.05f, 8, 0.8f, 1.0f, "Hz");
        depth = addFloat ("depth", "Depth", 0, 1, 0.5f);
        fb    = addFloat ("fb", "Feedback", -0.9f, 0.9f, 0.0f);
        width = addFloat ("width", "Stereo", 0, 1, 0.8f);
        mix   = addFloat ("mix", "Mix", 0, 1, 0.5f);
    }
private:
    void prepareFX() override { dl.prepare ((int) (sampleRate * 0.06)); phase = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const int md = mode->getIndex();
        const double base = md == 1 ? 0.0025 : (md == 2 ? 0.006 : 0.014), sweep = md == 1 ? 0.0035 : (md == 2 ? 0.004 : 0.008);
        const float m = md == 2 ? 1.0f : mix->get(), f = md == 1 ? fb->get() : fb->get() * 0.5f;
        const double inc = rate->get() / sampleRate;
        for (int i = 0; i < n; ++i)
        {
            phase += inc; if (phase >= 1) phase -= 1;
            const double lfoL = std::sin (MathConstants<double>::twoPi * phase);
            const double lfoR = std::sin (MathConstants<double>::twoPi * (phase + 0.25 * width->get()));
            const double dL = (base + sweep * depth->get() * (0.5 + 0.5 * lfoL)) * sampleRate, dR = (base + sweep * depth->get() * (0.5 + 0.5 * lfoR)) * sampleRate;
            const float wl = dl.read (0, dL), wr = dl.read (1, dR);
            const float l = b.getSample (0, i), r = b.getSample (1, i);
            dl.push (l + wl * f, r + wr * f);
            b.setSample (0, i, l * (1 - m) + wl * m);
            b.setSample (1, i, r * (1 - m) + wr * m);
        }
    }
    AudioParameterChoice* mode; AudioParameterFloat *rate, *depth, *fb, *width, *mix;
    ZDelayLine dl; double phase = 0;
};

// ------------------------------------------------------------------------------------------------ slow flange with separate dry, wet and crossfeed
class ZoneFlange : public ZoneFX
{
public:
    ZoneFlange() : ZoneFX ("Zone Flange", "flange", "Slow sweeping flange: dry, wet and crossfeed set apart")
    {
        period = addFloat ("period", "Sweep time", 0.1f, 300, 12, 20, "s");
        sweep  = addFloat ("sweep", "Sweep", 0.1f, 12, 3.6f, 3, "ms");
        wet    = addFloat ("wet", "Wet", -1, 1, 0.6f);
        dry    = addFloat ("dry", "Dry", 0, 1, 0.9f);
        cross  = addFloat ("cross", "Crossfeed", -0.5f, 0.5f, 0);
        right  = addFloat ("right", "Right side", 0, 1, 1);
    }
    AudioParameterFloat *period, *sweep, *wet, *dry, *cross, *right;
private:
    void prepareFX() override { dl.prepare ((int) (sampleRate * 0.014)); phase = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const double inc = 1.0 / (period->get() * sampleRate), range = sweep->get() * 0.001 * sampleRate;
        const float wg = *wet, dg = *dry, c = *cross, rg = wg * right->get();
        for (int i = 0; i < n; ++i)
        {
            const float l = b.getSample (0, i), r = b.getSample (1, i);
            dl.push (l, r);
            const double lfo = 0.5 * std::cos (MathConstants<double>::twoPi * phase);
            if ((phase += inc) >= 1) phase -= 1;
            const float ol = dg * l + wg * dl.read (0, range * (0.5 - lfo)), orr = dg * r + rg * dl.read (1, range * (0.5 + lfo));
            b.setSample (0, i, ol + c * orr); b.setSample (1, i, orr + c * ol);
        }
    }
    ZDelayLine dl; double phase = 0;
};

// ------------------------------------------------------------------------------------------------ phaser
class ZonePhaser : public ZoneFX
{
public:
    ZonePhaser() : ZoneFX ("Zone Phaser", "phaser", "Sweeping phaser - classic swirl on keys, pads and hats")
    {
        rate   = addFloat ("rate", "Rate", 0.02f, 6, 0.4f, 0.8f, "Hz");
        depth  = addFloat ("depth", "Depth", 0, 1, 0.8f);
        centre = addFloat ("centre", "Centre", 200, 4000, 900, 800, "Hz");
        fb     = addFloat ("fb", "Feedback", 0, 0.9f, 0.5f);
        stages = addChoice ("stages", "Stages", { "4", "6", "8", "12" }, 1);
        mix    = addFloat ("mix", "Mix", 0, 1, 0.5f);
    }
private:
    void prepareFX() override { for (auto& c : z) for (auto& v : c) v = 0; last[0] = last[1] = 0; phase = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        static const int st[] = { 4, 6, 8, 12 };
        const int ns = st[stages->getIndex()];
        const double inc = rate->get() / sampleRate;
        for (int i = 0; i < n; ++i)
        {
            phase += inc; if (phase >= 1) phase -= 1;
            for (int c = 0; c < 2; ++c)
            {
                const double lfo = 0.5 + 0.5 * std::sin (MathConstants<double>::twoPi * (phase + c * 0.15));
                const double fc = centre->get() * std::pow (2.0, (lfo - 0.5) * 4.0 * depth->get());
                const double t = std::tan (MathConstants<double>::pi * jmin (fc, sampleRate * 0.45) / sampleRate);
                const float a = (float) ((t - 1) / (t + 1));
                const float x = b.getSample (c, i);
                float y = x + last[c] * fb->get();
                for (int k = 0; k < ns; ++k) { const float o = a * y + z[c][(size_t) k]; z[c][(size_t) k] = y - a * o; y = o; }
                last[c] = y;
                b.setSample (c, i, x * (1 - mix->get() * 0.5f) + y * mix->get());
            }
        }
    }
    AudioParameterFloat *rate, *depth, *centre, *fb, *mix; AudioParameterChoice* stages;
    std::array<std::array<float, 12>, 2> z {}; float last[2] {}; double phase = 0;
};

// ------------------------------------------------------------------------------------------------ stereo spreader
class Spreader : public ZoneFX
{
public:
    Spreader() : ZoneFX ("Spreader", "spreader", "Stereo width: make sounds wider (or mono), keep the bass centred")
    {
        width = addFloat ("width", "Width", 0, 2, 1.3f);
        haas  = addFloat ("haas", "Haas Delay", 0, 30, 0, 0, "ms");
        bass  = addFloat ("bassmono", "Mono Bass Below", 20, 400, 120, 120, "Hz");
        out   = addFloat ("out", "Output", -12, 6, 0, 0, "dB");
    }
private:
    void prepareFX() override { dl.prepare ((int) (sampleRate * 0.04)); lpS = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const float a = std::exp (-2.0f * MathConstants<float>::pi * bass->get() / (float) sampleRate);
        const double d = haas->get() * 0.001 * sampleRate;
        const float g = db (out->get());
        for (int i = 0; i < n; ++i)
        {
            const float l = b.getSample (0, i), r = b.getSample (1, i);
            const float m = (l + r) * 0.5f; float s = (l - r) * 0.5f;
            lpS = s * (1 - a) + lpS * a;
            s = lpS + (s - lpS) * width->get();          // only widen above the bass split
            float L = m + s, R = m - s;
            dl.push (L, R);
            if (d > 0.5) R = dl.read (1, d);
            b.setSample (0, i, L * g); b.setSample (1, i, R * g);
        }
    }
    AudioParameterFloat *width, *haas, *bass, *out; ZDelayLine dl; float lpS = 0;
};

// ------------------------------------------------------------------------------------------------ 3-band compressor
class MultiComp : public ZoneFX
{
public:
    MultiComp() : ZoneFX ("Zone Multiband", "multicomp", "3-band compressor - tighten lows, mids and highs separately (great on the master)")
    {
        lowX  = addFloat ("lowx", "Low / Mid", 60, 600, 180, 180, "Hz");
        highX = addFloat ("highx", "Mid / High", 1000, 10000, 3500, 3500, "Hz");
        for (int k = 0; k < 3; ++k)
        {
            const String nm = k == 0 ? "Low" : (k == 1 ? "Mid" : "High");
            th[k] = addFloat ("th" + String (k), nm + " Threshold", -48, 0, -18, 0, "dB");
            gn[k] = addFloat ("gn" + String (k), nm + " Gain", -12, 12, 0, 0, "dB");
        }
        ratio = addFloat ("ratio", "Ratio", 1, 10, 3, 3);
        speed = addFloat ("speed", "Speed", 0, 1, 0.5f);
    }
private:
    void prepareFX() override
    {
        dsp::ProcessSpec spec { sampleRate, (uint32) jmax (maxBlock, 4096), 1 };
        for (auto* f : { &lp1, &hp1, &lp2, &hp2 }) for (auto& x : *f) { x.prepare (spec); x.reset(); }
        for (auto& x : lp1) x.setType (dsp::LinkwitzRileyFilterType::lowpass);
        for (auto& x : hp1) x.setType (dsp::LinkwitzRileyFilterType::highpass);
        for (auto& x : lp2) x.setType (dsp::LinkwitzRileyFilterType::lowpass);
        for (auto& x : hp2) x.setType (dsp::LinkwitzRileyFilterType::highpass);
        for (auto& e : env) e = 0;
    }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        for (int c = 0; c < 2; ++c) { lp1[(size_t) c].setCutoffFrequency (lowX->get()); hp1[(size_t) c].setCutoffFrequency (lowX->get()); lp2[(size_t) c].setCutoffFrequency (highX->get()); hp2[(size_t) c].setCutoffFrequency (highX->get()); }
        const float att = std::exp (-1.0f / (float) (sampleRate * (0.002 + 0.03 * (1 - speed->get())))), rel = std::exp (-1.0f / (float) (sampleRate * (0.05 + 0.4 * (1 - speed->get()))));
        const float r = ratio->get();
        for (int i = 0; i < n; ++i)
        {
            float band[3][2];
            for (int c = 0; c < 2; ++c)
            {
                const float x = b.getSample (c, i);
                const float lo = lp1[(size_t) c].processSample (0, x), rest = hp1[(size_t) c].processSample (0, x);
                band[0][c] = lo; band[1][c] = lp2[(size_t) c].processSample (0, rest); band[2][c] = hp2[(size_t) c].processSample (0, rest);
            }
            float outL = 0, outR = 0;
            for (int k = 0; k < 3; ++k)
            {
                const float lvl = Decibels::gainToDecibels (jmax (std::abs (band[k][0]), std::abs (band[k][1])), -120.0f);
                const float over = lvl - th[k]->get();
                const float red = over > 0 ? over * (1 - 1 / r) : 0;
                env[k] = red > env[k] ? att * env[k] + (1 - att) * red : rel * env[k] + (1 - rel) * red;
                const float g = db (gn[k]->get() - env[k]);
                outL += band[k][0] * g; outR += band[k][1] * g;
            }
            b.setSample (0, i, outL); b.setSample (1, i, outR);
        }
    }
    AudioParameterFloat *lowX, *highX, *th[3], *gn[3], *ratio, *speed;
    std::array<dsp::LinkwitzRileyFilter<float>, 2> lp1, hp1, lp2, hp2;
    float env[3] {};
};

// ------------------------------------------------------------------------------------------------ soft clipper
class SoftClipper : public ZoneFX
{
public:
    SoftClipper() : ZoneFX ("Soft Clipper", "softclip", "Shaves peaks smoothly - louder drums and 808s without harsh distortion")
    {
        drive = addFloat ("drive", "Drive", 0, 18, 3, 0, "dB");
        ceil  = addFloat ("ceil", "Ceiling", -12, 0, -0.5f, 0, "dB");
        knee  = addFloat ("knee", "Softness", 0, 1, 0.5f);
        mix   = addFloat ("mix", "Mix", 0, 1, 1);
    }
private:
    void prepareFX() override {}
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const float g = db (drive->get()), c = db (ceil->get()), k = 0.5f + knee->get() * 3.0f, m = mix->get();
        for (int ch = 0; ch < 2; ++ch)
        {
            float* d = b.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const float x = d[i] * g / c;
                const float y = x / std::pow (1.0f + std::pow (std::abs (x), 2.0f * k), 1.0f / (2.0f * k));
                d[i] = d[i] * (1 - m) + y * c * m;
            }
        }
    }
    AudioParameterFloat *drive, *ceil, *knee, *mix;
};

// ------------------------------------------------------------------------------------------------ resonant filter with tempo LFO
class ZoneFilter : public ZoneFX
{
public:
    ZoneFilter() : ZoneFX ("Zone Filter", "filter", "Resonant filter with a tempo-synced wobble - sweeps, risers and telephone sounds")
    {
        type   = addChoice ("type", "Type", { "Low-pass", "High-pass", "Band-pass", "Notch" }, 0);
        cutoff = addFloat ("cutoff", "Cutoff", 30, 18000, 2000, 1200, "Hz");
        reso   = addFloat ("reso", "Resonance", 0, 1, 0.3f);
        lfoR   = addChoice ("lforate", "LFO Speed", { "Off", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16" }, 0);
        lfoD   = addFloat ("lfodepth", "LFO Depth", 0, 1, 0.5f);
        drive  = addFloat ("drive", "Drive", 0, 18, 0, 0, "dB");
        mix    = addFloat ("mix", "Mix", 0, 1, 1);
    }
private:
    void prepareFX() override { for (auto& s : s1) s = 0; for (auto& s : s2) s = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        static const double beats[] = { 0, 16, 8, 4, 2, 1, 0.5, 0.25 };
        bool playing; const double q0 = ppq (playing);
        const double spb = 60.0 / bpm() * sampleRate;
        const double period = beats[lfoR->getIndex()];
        const float k = 2.0f - 1.95f * reso->get(), g0 = db (drive->get()), m = mix->get();
        const int t = type->getIndex();
        for (int i = 0; i < n; i += 16)
        {
            double fc = cutoff->get();
            if (period > 0) { const double ph = std::fmod (q0 + i / spb, period) / period; fc *= std::pow (2.0, std::sin (MathConstants<double>::twoPi * ph) * 3.0 * lfoD->get()); }
            const float g = (float) std::tan (MathConstants<double>::pi * jlimit (20.0, sampleRate * 0.45, fc) / sampleRate);
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            for (int j = i; j < jmin (n, i + 16); ++j)
                for (int c = 0; c < 2; ++c)
                {
                    const float x = std::tanh (b.getSample (c, j) * g0) / (g0 > 1.01f ? std::tanh (g0) : 1.0f);
                    const float v3 = x - s2[c], v1 = a1 * s1[c] + a2 * v3, v2 = s2[c] + a2 * s1[c] + a3 * v3;
                    s1[c] = 2 * v1 - s1[c]; s2[c] = 2 * v2 - s2[c];
                    const float lp = v2, bp = v1, hp = x - k * v1 - v2;
                    const float y = t == 0 ? lp : (t == 1 ? hp : (t == 2 ? bp : lp + hp));
                    b.setSample (c, j, b.getSample (c, j) * (1 - m) + y * m);
                }
        }
    }
    AudioParameterChoice *type, *lfoR; AudioParameterFloat *cutoff, *reso, *lfoD, *drive, *mix;
    float s1[2] {}, s2[2] {};
};

// ------------------------------------------------------------------------------------------------ auto-pan / tremolo
class AutoPan : public ZoneFX
{
public:
    AutoPan() : ZoneFX ("Auto Pan", "autopan", "Tempo-synced auto-pan and tremolo")
    {
        mode  = addChoice ("mode", "Mode", { "Auto-pan", "Tremolo" }, 0);
        rate  = addChoice ("rate", "Speed", { "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16" }, 3);
        depth = addFloat ("depth", "Depth", 0, 1, 0.6f);
        shape = addChoice ("shape", "Shape", { "Sine", "Triangle", "Square" }, 0);
    }
private:
    void prepareFX() override {}
    void processFX (AudioBuffer<float>& b, int n) override
    {
        static const double beats[] = { 8, 4, 2, 1, 0.5, 0.25 };
        bool playing; const double q0 = ppq (playing);
        const double spb = 60.0 / bpm() * sampleRate, period = beats[rate->getIndex()];
        for (int i = 0; i < n; ++i)
        {
            const double ph = std::fmod (q0 + i / spb, period) / period;
            double v = std::sin (MathConstants<double>::twoPi * ph);
            if (shape->getIndex() == 1) v = 1 - 4 * std::abs (ph - 0.5) - 0.0, v = jlimit (-1.0, 1.0, v);
            if (shape->getIndex() == 2) v = ph < 0.5 ? 1 : -1;
            const float d = depth->get();
            if (mode->getIndex() == 0)
            {
                const float p = (float) v * d;
                b.setSample (0, i, b.getSample (0, i) * std::sqrt (0.5f * (1 - p)) * 1.414f);
                b.setSample (1, i, b.getSample (1, i) * std::sqrt (0.5f * (1 + p)) * 1.414f);
            }
            else
            {
                const float g = 1.0f - d * (0.5f - 0.5f * (float) v);
                b.setSample (0, i, b.getSample (0, i) * g); b.setSample (1, i, b.getSample (1, i) * g);
            }
        }
    }
    AudioParameterChoice *mode, *rate, *shape; AudioParameterFloat* depth;
};

// ------------------------------------------------------------------------------------------------ pitch shifter (two crossfaded grains)
class PitchShifter : public ZoneFX
{
public:
    PitchShifter() : ZoneFX ("Pitch Shifter", "pitchshift", "Shift pitch without changing speed - octave layers, demon/chipmunk vocals")
    {
        semis = addFloat ("semis", "Semitones", -24, 24, -12, 0, "st");
        fine  = addFloat ("fine", "Fine", -100, 100, 0, 0, "ct");
        grain = addFloat ("grain", "Grain", 20, 120, 60, 0, "ms");
        mix   = addFloat ("mix", "Mix", 0, 1, 1);
    }
private:
    void prepareFX() override { dl.prepare ((int) (sampleRate * 0.5)); ph = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const double ratio = std::pow (2.0, (semis->get() + fine->get() / 100.0) / 12.0);
        const double win = grain->get() * 0.001 * sampleRate;
        const double inc = (1.0 - ratio) / win;
        for (int i = 0; i < n; ++i)
        {
            const float l = b.getSample (0, i), r = b.getSample (1, i);
            dl.push (l, r);
            ph += inc; while (ph >= 1) ph -= 1; while (ph < 0) ph += 1;
            const double p2 = std::fmod (ph + 0.5, 1.0);
            const float w1 = (float) std::sin (MathConstants<double>::pi * ph), w2 = (float) std::sin (MathConstants<double>::pi * p2);
            const double d1 = ph * win + 2, d2 = p2 * win + 2;
            for (int c = 0; c < 2; ++c)
            {
                const float y = dl.read (c, d1) * w1 * w1 + dl.read (c, d2) * w2 * w2;
                const float x = c == 0 ? l : r;
                b.setSample (c, i, x * (1 - mix->get()) + y * mix->get());
            }
        }
    }
    AudioParameterFloat *semis, *fine, *grain, *mix; ZDelayLine dl; double ph = 0;
};

// ------------------------------------------------------------------------------------------------ convolution reverb (built-in spaces)
class ZoneConvolver : public ZoneFX, private AsyncUpdater
{
public:
    ZoneConvolver() : ZoneFX ("Zone Convolver", "convolver", "Real-space reverb from impulse responses: room, hall, plate, spring, cave")
    {
        space  = addChoice ("space", "Space", { "Small Room", "Big Hall", "Plate", "Spring", "Cave", "Snake Pit" }, 1);
        lowcut = addFloat ("lowcut", "Low Cut", 20, 1000, 180, 180, "Hz");
        mix    = addFloat ("mix", "Mix", 0, 1, 0.25f);
    }
private:
    void prepareFX() override
    {
        dsp::ProcessSpec spec { sampleRate, (uint32) jmax (maxBlock, 4096), 2 };
        conv.prepare (spec);
        wet.setSize (2, jmax (maxBlock, 4096));
        loaded = -1; triggerAsyncUpdate();
    }
    void handleAsyncUpdate() override
    {
        const int s = space->getIndex();
        static const float decays[] = { 0.35f, 2.6f, 1.6f, 1.2f, 4.0f, 2.0f };
        const double sr = sampleRate;
        const int len = (int) (sr * decays[s] * 1.3);
        AudioBuffer<float> ir (2, len);
        Random rnd (1234 + s);
        float lp[2] {};
        const float bright = s == 2 ? 0.9f : (s == 4 ? 0.25f : 0.5f);
        for (int i = 0; i < len; ++i)
        {
            const float t = (float) (i / sr);
            float env = std::exp (-6.9f * t / decays[s]);
            if (t < 0.005f) env *= t / 0.005f;
            for (int c = 0; c < 2; ++c)
            {
                float x = (rnd.nextFloat() * 2 - 1);
                if (s == 3) x *= 0.6f + 0.4f * std::sin (t * 2200.0f + c);           // springy ring
                if (s == 5 && (i % (int) (sr * 0.083)) < 40) x += 1.5f;                // rattling echoes
                lp[c] = lp[c] + (x - lp[c]) * (bright - 0.35f * t / decays[s]);
                ir.setSample (c, i, lp[c] * env);
            }
        }
        conv.loadImpulseResponse (std::move (ir), sr, dsp::Convolution::Stereo::yes, dsp::Convolution::Trim::no, dsp::Convolution::Normalise::yes);
        loaded = s;
    }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        if (space->getIndex() != loaded && ! isUpdatePending()) triggerAsyncUpdate();
        if (n > wet.getNumSamples()) return;
        for (int c = 0; c < 2; ++c) wet.copyFrom (c, 0, b, c, 0, n);
        AudioBuffer<float> view (wet.getArrayOfWritePointers(), 2, n);
        dsp::AudioBlock<float> blk (view);
        conv.process (dsp::ProcessContextReplacing<float> (blk));
        const auto c2 = dsp::IIR::ArrayCoefficients<float>::makeHighPass (sampleRate, lowcut->get());
        *hp[0].coefficients = c2; *hp[1].coefficients = c2;
        const float m = mix->get();
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) b.setSample (c, i, b.getSample (c, i) * (1 - m * 0.5f) + hp[c].processSample (view.getSample (c, i)) * m);
    }
    AudioParameterChoice* space; AudioParameterFloat *lowcut, *mix;
    dsp::Convolution conv; AudioBuffer<float> wet; std::atomic<int> loaded { -1 };
    dsp::IIR::Filter<float> hp[2];
};

// ------------------------------------------------------------------------------------------------ analysers (pass audio through, show a display)
class AnalyserFX : public ZoneFX
{
public:
    AnalyserFX (const String& name, const String& fxid, const String& blurbText) : ZoneFX (name, fxid, blurbText) { fifo.assign (8192, 0.0f); }
    void copyLatest (std::vector<float>& out, int n)
    {
        out.resize ((size_t) n);
        const int w = write.load();
        for (int i = 0; i < n; ++i) out[(size_t) i] = fifo[(size_t) ((w - n + i + 8192) % 8192)];
    }
    double getRate() const { return sampleRate; }
protected:
    void prepareFX() override {}
    void processFX (AudioBuffer<float>& b, int n) override
    {
        int w = write.load();
        for (int i = 0; i < n; ++i) { fifo[(size_t) w] = (b.getSample (0, i) + b.getSample (1, i)) * 0.5f; w = (w + 1) % 8192; }
        write = w;
    }
    std::vector<float> fifo; std::atomic<int> write { 0 };
};
class SpectrumFX : public AnalyserFX
{
public:
    SpectrumFX() : AnalyserFX ("Zone Spectrum", "spectrum", "See your frequencies - find mud, harshness and clashing sounds")
    { smooth = addFloat ("smooth", "Smoothing", 0, 0.95f, 0.7f); }
    AudioParameterFloat* smooth;
};
class TunerFX : public AnalyserFX
{
public:
    TunerFX() : AnalyserFX ("Zone Tuner", "tuner", "Shows the note and how in-tune it is - tune samples, 808s and guitars")
    { ref = addFloat ("ref", "A4 Reference", 420, 460, 440, 0, "Hz"); }
    AudioParameterFloat* ref;
};

// ------------------------------------------------------------------------------------------------ factory
} // namespace zs
#include "FX2.h"
#include "EQ7.h"
#include "VocalFX.h"
namespace zs
{

struct FXInfo { const char* id; const char* name; const char* blurb; };
inline const std::vector<FXInfo>& zoneFXList()
{
    static const std::vector<FXInfo> v {
        { "eq7", "Zone EQ 7", "7-band EQ, cuts up to 48 dB" }, { "comp2", "Zone Comp 2", "Compressor with knee types" },
        { "delay2", "Zone Delay 2", "Echo in steps, panned, ping-pong" }, { "stereo", "Zone Stereo", "Width, L / R delay, polarity" }, { "max", "Zone Max", "3-band maximizer" }, { "eq", "Zone EQ", "Simple 3-band tone" }, { "comp", "Zone Comp", "Compressor with sidechain" },
        { "verb", "Zone Verb", "Reverb" }, { "delay", "Zone Delay", "Tempo-synced delay" },
        { "limiter", "Zone Limiter", "Loudness / safety limiter" }, { "venom", "Venom", "Distortion" },
        { "fangsplit", "Fang Split", "Transient / sustain splitter" }, { "coiltime", "Coil Time", "Gate, pump, stutter, tape stop" },
        { "chorus", "Zone Chorus", "Chorus / flanger / vibrato" }, { "flange", "Zone Flange", "Slow flange, dry / wet / cross" }, { "phaser", "Zone Phaser", "Phaser" }, { "spreader", "Spreader", "Stereo width" },
        { "multicomp", "Zone Multiband", "3-band compressor" }, { "softclip", "Soft Clipper", "Smooth peak clipper" },
        { "filter", "Zone Filter", "Resonant filter + tempo LFO" }, { "autopan", "Auto Pan", "Auto-pan / tremolo" },
        { "pitchshift", "Pitch Shifter", "Shift pitch, keep timing" }, { "convolver", "Zone Convolver", "Impulse-response reverb" },
        { "strike", "Strike", "Transient shaper" }, { "gate", "Zone Gate", "Noise gate" }, { "deesser", "De-Esser", "Tames harsh S sounds" },
        { "bitcrush", "Bit Crush", "Lo-fi bits / sample rate" }, { "tape", "Warm Tape", "Tape saturation + wow" }, { "vocoder", "Zone Vocoder", "Robot voice" },
        { "spectrum", "Zone Spectrum", "Frequency analyser" }, { "tuner", "Zone Tuner", "Tuner" } };
    return v;
}
inline std::unique_ptr<ZoneFX> createZoneFX (const String& id)
{
    if (id == "eq7") return std::make_unique<ZoneEQ7>();
    if (id == "comp2") return std::make_unique<ZoneComp2>();
    if (id == "delay2") return std::make_unique<ZoneDelay2>();
    if (id == "stereo") return std::make_unique<ZoneStereo>();
    if (id == "max") return std::make_unique<ZoneMax>();
    if (id == "eq") return std::make_unique<ZoneEQ>();
    if (id == "comp") return std::make_unique<ZoneComp>();
    if (id == "verb") return std::make_unique<ZoneVerb>();
    if (id == "delay") return std::make_unique<ZoneDelay>();
    if (id == "limiter") return std::make_unique<ZoneLimiter>();
    if (id == "venom") return std::make_unique<Venom>();
    if (id == "fangsplit") return std::make_unique<FangSplit>();
    if (id == "coiltime") return std::make_unique<CoilTime>();
    if (id == "chorus") return std::make_unique<ZoneChorus>();
    if (id == "flange") return std::make_unique<ZoneFlange>();
    if (id == "phaser") return std::make_unique<ZonePhaser>();
    if (id == "spreader") return std::make_unique<Spreader>();
    if (id == "multicomp") return std::make_unique<MultiComp>();
    if (id == "softclip") return std::make_unique<SoftClipper>();
    if (id == "filter") return std::make_unique<ZoneFilter>();
    if (id == "autopan") return std::make_unique<AutoPan>();
    if (id == "pitchshift") return std::make_unique<PitchShifter>();
    if (id == "convolver") return std::make_unique<ZoneConvolver>();
    if (id == "spectrum") return std::make_unique<SpectrumFX>();
    if (id == "tuner") return std::make_unique<TunerFX>();
    if (id == "strike") return std::make_unique<Strike>();
    if (id == "gate") return std::make_unique<ZoneGate>();
    if (id == "deesser") return std::make_unique<DeEsser>();
    if (id == "bitcrush") return std::make_unique<BitCrush>();
    if (id == "tape") return std::make_unique<WarmTape>();
    if (id == "vocoder") return std::make_unique<ZoneVocoder>();
    return nullptr;
}
inline PluginDescription zoneFXDescription (const String& id)
{
    PluginDescription d;
    if (auto fx = createZoneFX (id)) fx->fillInPluginDescription (d);
    return d;
}

// ------------------------------------------------------------------------------------------------ editor
class ZoneFXEditor : public AudioProcessorEditor, private Timer
{
public:
    explicit ZoneFXEditor (ZoneFX& p) : AudioProcessorEditor (p), fx (p)
    {
        analyser = dynamic_cast<AnalyserFX*> (&p);
        for (auto* prm : p.getParameters())
        {
            auto* rp = dynamic_cast<RangedAudioParameter*> (prm);
            if (rp == nullptr) continue;
            auto* item = items.add (new Item());
            item->param = rp;
            item->label.setText (rp->getName (24).toUpperCase(), dontSendNotification);
            item->label.setJustificationType (Justification::centred);
            item->label.setFont (zfont (11.0f, true));
            item->label.setColour (Label::textColourId, col::dim);
            addAndMakeVisible (item->label);
            item->value.setJustificationType (Justification::centred);
            item->value.setFont (zfont (11.5f));
            addAndMakeVisible (item->value);
            if (auto* ch = dynamic_cast<AudioParameterChoice*> (rp))
            {
                item->combo = std::make_unique<ComboBox>();
                item->combo->addItemList (ch->choices, 1);
                item->comboAtt = std::make_unique<ComboBoxParameterAttachment> (*ch, *item->combo);
                addAndMakeVisible (*item->combo);
            }
            else
            {
                item->knob = std::make_unique<MiniKnob> (rp->getNormalisableRange().start < 0 && rp->getNormalisableRange().end > 0);
                item->knobAtt = std::make_unique<SliderParameterAttachment> (*rp, *item->knob);
                item->knob->setDoubleClickReturnValue (true, rp->convertFrom0to1 (rp->getDefaultValue()));
                addAndMakeVisible (*item->knob);
            }
        }
        addAndMakeVisible (presets);
        presets.setButtonText ("PRESETS");
        presets.onClick = [this] { presetMenu(); };
        const int cols = jmin (4, jmax (1, items.size()));
        const int rows = (items.size() + cols - 1) / cols;
        setSize (jmax (420, cols * 104 + 32), 92 + rows * 112 + (analyser != nullptr ? 220 : 0));
        startTimerHz (analyser != nullptr ? 30 : 15);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (col::bg);
        ColourGradient gr (tok::surface3, 0, 0, col::bg, 0, 80, false);
        g.setGradientFill (gr); g.fillRect (0, 0, getWidth(), 80);
        g.setColour (col::accent); g.setFont (zfont (22.0f, true));
        g.drawText (fx.title.toUpperCase(), 16, 10, getWidth() - 140, 30, Justification::centredLeft);
        g.setColour (col::dim); g.setFont (zfont (12.0f));
        g.drawText (fx.blurb, 16, 40, getWidth() - 32, 20, Justification::centredLeft);
        g.setColour (col::accent.withAlpha (0.5f)); g.drawHorizontalLine (68, 16.0f, (float) getWidth() - 16);
        float red = -1;
        if (auto* c = dynamic_cast<ZoneComp*> (&fx)) red = c->reduction.load();
        if (auto* l = dynamic_cast<ZoneLimiter*> (&fx)) red = l->reduction.load();
        if (red >= 0)
        {
            auto r = Rectangle<float> ((float) getWidth() - 260, 22, 110, 10);
            g.setColour (col::raised); g.fillRoundedRectangle (r, 3);
            g.setColour (col::ember); g.fillRoundedRectangle (r.withWidth (jlimit (0.0f, 1.0f, red / 24.0f) * r.getWidth()), 3);
            g.setColour (col::dim); g.setFont (zfont (10.0f)); g.drawText ("GAIN REDUCTION", r.translated (0, 12).toNearestInt(), Justification::centredLeft);
        }
        if (analyser != nullptr) paintAnalyser (g, displayRect());
    }
    void resized() override
    {
        presets.setBounds (getWidth() - 110, 14, 94, 26);
        const int cols = jmin (4, jmax (1, items.size()));
        const int cw = (getWidth() - 32) / cols;
        const int y0 = analyser != nullptr ? 300 : 80;
        for (int i = 0; i < items.size(); ++i)
        {
            auto* it = items[i];
            Rectangle<int> cell (16 + (i % cols) * cw, y0 + (i / cols) * 112, cw, 108);
            it->label.setBounds (cell.removeFromTop (18));
            it->value.setBounds (cell.removeFromBottom (18));
            if (it->knob) it->knob->setBounds (cell.withSizeKeepingCentre (64, 64));
            if (it->combo) it->combo->setBounds (cell.withSizeKeepingCentre (cw - 10, 28));
        }
    }

private:
    Rectangle<int> displayRect() const { return { 16, 78, getWidth() - 32, 212 }; }

    void paintAnalyser (Graphics& g, Rectangle<int> area)
    {
        auto r = area.toFloat();
        g.setColour (tok::surface0); g.fillRoundedRectangle (r, 6);
        g.setColour (tok::surface3); g.drawRoundedRectangle (r, 6, 1);
        const double sr = analyser->getRate();
        if (auto* sp = dynamic_cast<SpectrumFX*> (analyser))
        {
            for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
            {
                const float x = r.getX() + (float) (std::log (f / 20.0) / std::log (1000.0)) * r.getWidth();
                g.setColour (tok::surface3); g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
                g.setColour (col::dim); g.setFont (zfont (9.5f)); g.drawText (f >= 1000 ? String (f / 1000, 0) + "k" : String ((int) f), (int) x + 2, (int) r.getBottom() - 14, 30, 12, Justification::centredLeft);
            }
            Path p; bool first = true;
            const int bins = (int) spectrum.size();
            for (int px = 0; px < (int) r.getWidth(); px += 2)
            {
                const double f = 20.0 * std::pow (1000.0, px / r.getWidth());
                const int bin = jlimit (1, bins - 1, (int) (f / (sr * 0.5) * bins));
                const float db = Decibels::gainToDecibels (spectrum[(size_t) bin], -90.0f);
                const float y = r.getBottom() - 4 - jlimit (0.0f, 1.0f, (db + 90.0f) / 90.0f) * (r.getHeight() - 8);
                if (first) { p.startNewSubPath (r.getX() + px, y); first = false; } else p.lineTo (r.getX() + px, y);
            }
            Path fill (p); fill.lineTo (r.getRight(), r.getBottom()); fill.lineTo (r.getX(), r.getBottom()); fill.closeSubPath();
            ColourGradient fg (col::accent.withAlpha (0.45f), 0, r.getY(), col::accent.withAlpha (0.02f), 0, r.getBottom(), false);
            g.setGradientFill (fg); g.fillPath (fill);
            g.setColour (col::accent); g.strokePath (p, PathStrokeType (1.6f));
            ignoreUnused (sp);
        }
        else if (auto* tu = dynamic_cast<TunerFX*> (analyser))
        {
            String name = "-"; float cents = 0;
            if (detectedHz > 20)
            {
                const double midi = 69 + 12 * std::log2 (detectedHz / tu->ref->get());
                const int nn = (int) std::round (midi);
                cents = (float) ((midi - nn) * 100.0);
                name = noteName (nn);
            }
            g.setColour (std::abs (cents) < 5 && detectedHz > 20 ? col::good : col::accent);
            g.setFont (zfont (64.0f, true)); g.drawText (name, r.removeFromTop (110).toNearestInt(), Justification::centred);
            g.setColour (col::dim); g.setFont (zfont (13.0f));
            g.drawText (detectedHz > 20 ? String (detectedHz, 1) + " Hz   " + (cents >= 0 ? "+" : "") + String (cents, 0) + " cents" : String ("play a single note"), r.removeFromTop (24).toNearestInt(), Justification::centred);
            auto bar = r.reduced (30, 20).withHeight (16);
            g.setColour (tok::surface2); g.fillRoundedRectangle (bar, 4);
            g.setColour (col::bone); g.fillRect (bar.getCentreX() - 1, bar.getY() - 4, 2.0f, bar.getHeight() + 8);
            if (detectedHz > 20) { const float x = bar.getCentreX() + cents / 50.0f * bar.getWidth() * 0.5f; g.setColour (std::abs (cents) < 5 ? col::good : col::accent); g.fillEllipse (x - 7, bar.getCentreY() - 7, 14, 14); }
        }
    }

    void timerCallback() override
    {
        for (auto* it : items) it->value.setText (it->param->getCurrentValueAsText() + " " + it->param->getLabel(), dontSendNotification);
        if (analyser != nullptr)
        {
            if (auto* sp = dynamic_cast<SpectrumFX*> (analyser))
            {
                analyser->copyLatest (buf, 4096);
                std::vector<float> data (8192, 0.0f);
                for (int i = 0; i < 4096; ++i) data[(size_t) i] = buf[(size_t) i] * (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * i / 4095.0f));
                fft.performFrequencyOnlyForwardTransform (data.data());
                spectrum.resize (2048);
                const float sm = sp->smooth->get();
                for (int i = 0; i < 2048; ++i) spectrum[(size_t) i] = spectrum[(size_t) i] * sm + data[(size_t) i] / 1024.0f * (1 - sm);
            }
            else
            {
                analyser->copyLatest (buf, 4096);
                detectedHz = detectPitch (buf, analyser->getRate());
            }
            repaint (displayRect());
        }
        repaint (getWidth() - 270, 0, 160, 60);
    }

    // normalized autocorrelation pitch detector (good for single notes)
    static double detectPitch (const std::vector<float>& x, double sr)
    {
        const int n = (int) x.size();
        float energy = 0; for (float v : x) energy += v * v;
        if (energy / n < 1e-6f) return 0;
        const int minLag = (int) (sr / 1500), maxLag = jmin (n / 2, (int) (sr / 30));
        double best = 0; int bestLag = 0;
        for (int lag = minLag; lag < maxLag; ++lag)
        {
            double acc = 0, e1 = 0, e2 = 0;
            for (int i = 0; i < n - maxLag; i += 2) { acc += x[(size_t) i] * x[(size_t) (i + lag)]; e1 += x[(size_t) i] * x[(size_t) i]; e2 += x[(size_t) (i + lag)] * x[(size_t) (i + lag)]; }
            const double r = acc / std::sqrt (e1 * e2 + 1e-12);
            if (r > best + 0.02 || (r > 0.9 && bestLag == 0)) { best = r; bestLag = lag; if (r > 0.93) break; }
        }
        return best > 0.6 && bestLag > 0 ? sr / bestLag : 0;
    }

    File presetDir() const
    {
        auto d = File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Zone Studios").getChildFile ("FX Presets").getChildFile (fx.title);
        d.createDirectory(); return d;
    }
    void presetMenu()
    {
        PopupMenu m;
        m.addItem (1, "Save preset...");
        m.addItem (2, "Reset to default");
        auto files = presetDir().findChildFiles (File::findFiles, false, "*.zfx");
        files.sort();
        if (! files.isEmpty()) m.addSeparator();
        for (int i = 0; i < files.size(); ++i) m.addItem (100 + i, files[i].getFileNameWithoutExtension());
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&presets), [this, files] (int r)
        {
            if (r == 1)
            {
                auto* aw = new AlertWindow ("Save preset", "Name your " + fx.title + " preset", MessageBoxIconType::NoIcon);
                aw->addTextEditor ("n", "My preset");
                aw->addButton ("Save", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
                aw->enterModalState (true, ModalCallbackFunction::create ([this, aw] (int res)
                {
                    if (res != 1) return;
                    MemoryBlock mb; fx.getStateInformation (mb);
                    presetDir().getChildFile (File::createLegalFileName (aw->getTextEditorContents ("n")) + ".zfx").replaceWithData (mb.getData(), mb.getSize());
                }), true);
            }
            else if (r == 2) { for (auto* prm : fx.getParameters()) prm->setValueNotifyingHost (prm->getDefaultValue()); }
            else if (r >= 100) { MemoryBlock mb; files[r - 100].loadFileAsData (mb); fx.setStateInformation (mb.getData(), (int) mb.getSize()); }
        });
    }

    struct Item
    {
        RangedAudioParameter* param = nullptr;
        Label label, value;
        std::unique_ptr<MiniKnob> knob; std::unique_ptr<ComboBox> combo;
        std::unique_ptr<SliderParameterAttachment> knobAtt; std::unique_ptr<ComboBoxParameterAttachment> comboAtt;
    };
    ZoneFX& fx;
    AnalyserFX* analyser = nullptr;
    OwnedArray<Item> items;
    TextButton presets;
    dsp::FFT fft { 12 };
    std::vector<float> buf, spectrum;
    double detectedHz = 0;
};

inline AudioProcessorEditor* ZoneFX::createEditor() { return new ZoneFXEditor (*this); }

} // namespace zs
