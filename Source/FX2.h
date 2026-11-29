// Zone Studios - effects, part 2: Strike (transient shaper), Zone Gate (noise gate), De-Esser, Bit Crush,
// Warm Tape (tape saturation + wow/flutter), Zone Vocoder (16 bands, built-in buzz or any insert as the carrier).
// Included from FX.h (uses the ZoneFX base).
#pragma once

namespace zs
{

// simple TPT state-variable filter, one channel
struct SvfMono
{
    float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set (double hz, double q, double sr)
    {
        g = (float) std::tan (MathConstants<double>::pi * jlimit (10.0, sr * 0.49, hz) / sr);
        k = (float) (1.0 / jmax (0.05, q));
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void reset() { ic1 = ic2 = 0; }
    // returns band-pass; low / high through refs
    float process (float x, float& lp, float& hp)
    {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        lp = v2; hp = x - k * v1 - v2;
        return v1;
    }
};

// ------------------------------------------------------------------------------------------------ transient shaper
class Strike : public ZoneFX
{
public:
    Strike() : ZoneFX ("Strike", "strike", "Transient shaper - more or less snap on drums, longer or shorter tails")
    {
        attack  = addFloat ("attack", "Attack", -100, 100, 30, 0, "%");
        sustain = addFloat ("sustain", "Sustain", -100, 100, 0, 0, "%");
        out     = addFloat ("out", "Output", -18, 12, 0, 0, "dB");
        mix     = addFloat ("mix", "Mix", 0, 1, 1);
    }
private:
    void prepareFX() override { fast = slow = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        auto coef = [this] (float ms) { return std::exp (-1.0f / (float) (sampleRate * ms * 0.001)); };
        const float fa = coef (0.3f), fr = coef (25.0f), sa = coef (20.0f), sr2 = coef (180.0f);
        const float at = *attack / 100.0f, su = *sustain / 100.0f, o = db (*out), m = *mix;
        float* L = b.getWritePointer (0); float* R = b.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float x = jmax (std::abs (L[i]), std::abs (R[i]));
            fast = x > fast ? fa * fast + (1 - fa) * x : fr * fast + (1 - fr) * x;
            slow = x > slow ? sa * slow + (1 - sa) * x : sr2 * slow + (1 - sr2) * x;
            const float eps = 1.0e-6f;
            const float tr = jlimit (0.0f, 1.0f, (fast - slow) / (fast + eps));      // in a transient
            const float tl = jlimit (0.0f, 1.0f, (slow - fast) / (slow + eps));      // in the tail
            const float gDb = at * 15.0f * tr + su * 15.0f * tl;
            const float g = db (gDb) * o;
            L[i] = L[i] * (1 - m) + L[i] * g * m;
            R[i] = R[i] * (1 - m) + R[i] * g * m;
        }
    }
    AudioParameterFloat *attack, *sustain, *out, *mix;
    float fast = 0, slow = 0;
};

// ------------------------------------------------------------------------------------------------ noise gate
class ZoneGate : public ZoneFX
{
public:
    ZoneGate() : ZoneFX ("Zone Gate", "gate", "Noise gate - silences hiss, bleed and room noise between words or hits")
    {
        thresh  = addFloat ("thresh", "Threshold", -80, 0, -45, 0, "dB");
        range   = addFloat ("range", "Range", -80, 0, -60, 0, "dB");
        attack  = addFloat ("attack", "Attack", 0.05f, 50, 1, 5, "ms");
        hold    = addFloat ("hold", "Hold", 0, 500, 40, 60, "ms");
        release = addFloat ("release", "Release", 5, 2000, 150, 200, "ms");
        sc      = addChoice ("sc", "Key input", insertChoices ("Off (self)"), 0);
    }
    int sidechainTrack() const override { return sc->getIndex(); }
    std::atomic<bool> open { false };
private:
    void prepareFX() override { env = 0; gain = 0; holdLeft = 0; isOpen = false; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const float th = db (*thresh), closeTh = db (*thresh - 4.0f), floorG = db (*range);
        const float aC = std::exp (-1.0f / (float) (sampleRate * *attack * 0.001)), rC = std::exp (-1.0f / (float) (sampleRate * *release * 0.001));
        const float envR = std::exp (-1.0f / (float) (sampleRate * 0.010));
        const int holdS = (int) (sampleRate * *hold * 0.001);
        const bool useSc = sidechain != nullptr && sc->getIndex() > 0;
        float* L = b.getWritePointer (0); float* R = b.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float x = useSc ? jmax (std::abs (sidechain->getSample (0, i)), std::abs (sidechain->getSample (1, i))) : jmax (std::abs (L[i]), std::abs (R[i]));
            env = x > env ? x : envR * env + (1 - envR) * x;                  // peak detector, 10 ms fall
            if (env >= th) { isOpen = true; holdLeft = holdS; }
            else if (isOpen && env < closeTh) { if (holdLeft > 0) --holdLeft; else isOpen = false; }   // hysteresis + hold
            const float target = isOpen ? 1.0f : 0.0f;
            gain = target > gain ? aC * gain + (1 - aC) * target : rC * gain + (1 - rC) * target;
            const float g = floorG + (1 - floorG) * gain;
            L[i] *= g; R[i] *= g;
        }
        open = isOpen;
    }
    AudioParameterFloat *thresh, *range, *attack, *hold, *release; AudioParameterChoice* sc;
    float env = 0, gain = 0; int holdLeft = 0; bool isOpen = false;
};

// ------------------------------------------------------------------------------------------------ de-esser
class DeEsser : public ZoneFX
{
public:
    DeEsser() : ZoneFX ("De-Esser", "deesser", "Tames harsh S and T sounds in vocals")
    {
        freq   = addFloat ("freq", "Frequency", 2500, 12000, 6000, 6000, "Hz");
        thresh = addFloat ("thresh", "Threshold", -60, 0, -28, 0, "dB");
        range  = addFloat ("range", "Max cut", 0, 24, 10, 0, "dB");
        modeP  = addChoice ("mode", "Mode", { "Highs only (split)", "Whole signal (wide)" }, 0);
        listen = addChoice ("listen", "Listen", { "Off", "Hear the S's" }, 0);
    }
    std::atomic<float> reduction { 0 };
private:
    void prepareFX() override { for (auto& f : det) f.reset(); for (auto& f : split) f.reset(); env = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        for (auto& f : det) f.set (*freq, 1.2, sampleRate);
        for (auto& f : split) f.set (*freq * 0.7f, 0.707, sampleRate);
        const float th = *thresh, maxCut = *range;
        const float aC = std::exp (-1.0f / (float) (sampleRate * 0.0005)), rC = std::exp (-1.0f / (float) (sampleRate * 0.06));
        const bool wide = modeP->getIndex() == 1, hear = listen->getIndex() == 1;
        float* d[2] = { b.getWritePointer (0), b.getWritePointer (1) };
        float maxRed = 0;
        for (int i = 0; i < n; ++i)
        {
            float lp, hp, bandL, bandR;
            bandL = det[0].process (d[0][i], lp, hp); bandR = det[1].process (d[1][i], lp, hp);
            const float lvl = Decibels::gainToDecibels (jmax (std::abs (bandL), std::abs (bandR)) * 1.41f, -120.0f);
            const float want = jlimit (0.0f, maxCut, (lvl - th) * 0.75f);          // 4:1 above the threshold
            env = want > env ? aC * env + (1 - aC) * want : rC * env + (1 - rC) * want;
            const float g = db (-env);
            maxRed = jmax (maxRed, env);
            for (int c = 0; c < 2; ++c)
            {
                if (hear) { d[c][i] = c == 0 ? bandL : bandR; continue; }
                if (wide) { d[c][i] *= g; continue; }
                float lo, hi;
                split[c].process (d[c][i], lo, hi);
                d[c][i] = lo + (d[c][i] - lo) * g;                                 // only the top end is turned down (low + its exact complement)
            }
        }
        reduction = maxRed;
    }
    AudioParameterFloat *freq, *thresh, *range; AudioParameterChoice *modeP, *listen;
    SvfMono det[2], split[2]; float env = 0;
};

// ------------------------------------------------------------------------------------------------ bit crusher
class BitCrush : public ZoneFX
{
public:
    BitCrush() : ZoneFX ("Bit Crush", "bitcrush", "Lo-fi: fewer bits and a lower sample rate - old samplers, video games, grit")
    {
        bits = addFloat ("bits", "Bits", 1, 24, 8, 8);
        rate = addFloat ("rate", "Sample rate", 500, 48000, 11025, 8000, "Hz");
        mix  = addFloat ("mix", "Mix", 0, 1, 1);
        out  = addFloat ("out", "Output", -24, 6, 0, 0, "dB");
    }
private:
    void prepareFX() override { phase = 1; held[0] = held[1] = 0; }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const float levels = std::pow (2.0f, *bits - 1.0f);
        const double step = jmin (1.0, (double) *rate / sampleRate);
        const float m = *mix, o = db (*out);
        float* d[2] = { b.getWritePointer (0), b.getWritePointer (1) };
        for (int i = 0; i < n; ++i)
        {
            phase += step;
            if (phase >= 1.0) { phase -= 1.0; for (int c = 0; c < 2; ++c) held[c] = std::round (jlimit (-1.0f, 1.0f, d[c][i]) * levels) / levels; }
            for (int c = 0; c < 2; ++c) d[c][i] = (d[c][i] * (1 - m) + held[c] * m) * o;
        }
    }
    AudioParameterFloat *bits, *rate, *mix, *out;
    double phase = 1; float held[2] {};
};

// ------------------------------------------------------------------------------------------------ tape
class WarmTape : public ZoneFX
{
public:
    WarmTape() : ZoneFX ("Warm Tape", "tape", "Tape saturation with gentle wow and flutter - warmth and glue")
    {
        drive = addFloat ("drive", "Drive", 0, 24, 6, 0, "dB");
        tone  = addFloat ("tone", "Tone", 2000, 20000, 12000, 8000, "Hz");
        wow   = addFloat ("wow", "Wow / flutter", 0, 1, 0.15f);
        mix   = addFloat ("mix", "Mix", 0, 1, 1);
        out   = addFloat ("out", "Output", -24, 6, -2, 0, "dB");
    }
private:
    void prepareFX() override
    {
        line.setSize (2, (int) (sampleRate * 0.05) + 8); line.clear(); dryLine.makeCopyOf (line); wp = 0; ph1 = ph2 = 0; lp[0] = lp[1] = 0;
    }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        const float g = db (*drive), o = db (*out), m = *mix, w = *wow;
        const float a = std::exp (-2.0f * MathConstants<float>::pi * *tone / (float) sampleRate);
        const int len = line.getNumSamples();
        float* d[2] = { b.getWritePointer (0), b.getWritePointer (1) };
        for (int i = 0; i < n; ++i)
        {
            ph1 += 0.55 / sampleRate; ph2 += 6.3 / sampleRate; ph1 -= std::floor (ph1); ph2 -= std::floor (ph2);
            const double delay = (0.004 + w * (0.0025 * std::sin (ph1 * MathConstants<double>::twoPi) + 0.0004 * std::sin (ph2 * MathConstants<double>::twoPi))) * sampleRate;
            for (int c = 0; c < 2; ++c)
            {
                const float x = d[c][i];
                const float y = std::tanh (g * (x + 0.15f * x * x)) / g;         // unity for quiet parts, saturates the loud ones
                lp[c] = y * (1 - a) + lp[c] * a;
                line.setSample (c, wp, lp[c]); dryLine.setSample (c, wp, x);
                double rp = wp - delay; while (rp < 0) rp += len;
                const int i0 = (int) rp; const float fr = (float) (rp - i0);
                const float wet = line.getSample (c, i0 % len) * (1 - fr) + line.getSample (c, (i0 + 1) % len) * fr;
                const float dry = dryLine.getSample (c, (wp - (int) (0.004 * sampleRate) + len) % len);     // dry delayed the same, so MIX never combs
                d[c][i] = (dry * (1 - m) + wet * m) * o;
            }
            wp = (wp + 1) % len;
        }
    }
    double getTailLengthSeconds() const override { return 0.05; }
    AudioParameterFloat *drive, *tone, *wow, *mix, *out;
    AudioBuffer<float> line, dryLine; int wp = 0; double ph1 = 0, ph2 = 0; float lp[2] {};
};

// ------------------------------------------------------------------------------------------------ vocoder
class ZoneVocoder : public ZoneFX
{
public:
    static constexpr int kBands = 16;
    ZoneVocoder() : ZoneFX ("Zone Vocoder", "vocoder", "Robot voice: your vocal shapes a synth. Use the built-in buzz or pick an insert with a synth on it as the carrier")
    {
        carrier = addChoice ("carrier", "Carrier", insertChoices ("Built-in buzz"), 0);
        note    = addFloat ("note", "Buzz note", 24, 72, 45, 0, "");
        release = addFloat ("release", "Release", 5, 300, 40, 50, "ms");
        shift   = addFloat ("shift", "Formant", -12, 12, 0, 0, "st");
        mix     = addFloat ("mix", "Mix", 0, 1, 1);
        out     = addFloat ("out", "Output", -24, 24, 0, 0, "dB");
    }
    int sidechainTrack() const override { return carrier->getIndex(); }
private:
    void prepareFX() override { for (auto& f : modF) f.reset(); for (auto& f : carF) f.reset(); for (auto& e : env) e = 0; buzzPh = 0; lastShift = 1.0e9f; }
    void setBands()
    {
        for (int k = 0; k < kBands; ++k)
        {
            const double f = 120.0 * std::pow (8000.0 / 120.0, k / (double) (kBands - 1));
            modF[k].set (f, 6.0, sampleRate);
            carF[k].set (f * std::pow (2.0, *shift / 12.0), 6.0, sampleRate);
        }
        lastShift = *shift;
    }
    void processFX (AudioBuffer<float>& b, int n) override
    {
        if (lastShift != *shift) setBands();
        const float rC = std::exp (-1.0f / (float) (sampleRate * *release * 0.001)), aC = std::exp (-1.0f / (float) (sampleRate * 0.002));
        const bool ext = sidechain != nullptr && carrier->getIndex() > 0;
        const double hz = 440.0 * std::pow (2.0, (*note - 69.0) / 12.0);
        const float m = *mix, o = db (*out);
        float* L = b.getWritePointer (0); float* R = b.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float mod = 0.5f * (L[i] + R[i]);
            float car;
            if (ext) car = 0.5f * (sidechain->getSample (0, i) + sidechain->getSample (1, i));
            else { buzzPh += hz / sampleRate; buzzPh -= std::floor (buzzPh); car = (float) (2.0 * buzzPh - 1.0) * 0.6f + (random.nextFloat() - 0.5f) * 0.05f; }
            float y = 0, lp, hp;
            for (int k = 0; k < kBands; ++k)
            {
                const float mb = std::abs (modF[k].process (mod, lp, hp));
                env[k] = mb > env[k] ? aC * env[k] + (1 - aC) * mb : rC * env[k] + (1 - rC) * mb;
                y += carF[k].process (car, lp, hp) * env[k];
            }
            y *= 1.5f;
            L[i] = (L[i] * (1 - m) + y * m) * o;
            R[i] = (R[i] * (1 - m) + y * m) * o;
        }
    }
    AudioParameterChoice* carrier; AudioParameterFloat *note, *release, *shift, *mix, *out;
    SvfMono modF[kBands], carF[kBands]; float env[kBands] {}; double buzzPh = 0; float lastShift = 1.0e9f; Random random;
};

} // namespace zs
