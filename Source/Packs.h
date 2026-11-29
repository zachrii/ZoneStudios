// Zone Studios - builds the built-in "Zone Starter Kit" sound pack (all synthesized here, royalty-free)
#pragma once
#include "Instruments.h"
#include <random>

namespace zs
{

struct Packs
{
    static File root()
    {
        auto d = File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Zone Studios").getChildFile ("Packs");
        d.createDirectory();
        return d;
    }
    static File kit() { return root().getChildFile ("Zone Starter Kit"); }

    static bool writeWav (const File& f, const AudioBuffer<float>& b, double sr, int bits = 24)
    {
        f.getParentDirectory().createDirectory();
        f.deleteFile();
        std::unique_ptr<FileOutputStream> os (f.createOutputStream());
        if (os == nullptr) return false;
        WavAudioFormat wav;
        std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, (unsigned) b.getNumChannels(), bits, {}, 0));
        if (w == nullptr) return false;
        os.release();
        return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    // build the kit once (fast: ~100 short files)
    static void ensureBuilt()
    {
        auto k = kit();
        if (k.getChildFile ("version.txt").loadFileAsString().trim() == "2") return;
        const double sr = 44100.0;
        struct Cat { const char* folder; DrumKind kind; int pitch; double secs; };
        const Cat cats[] = { { "Kicks", DrumKind::Kick, 60, 1.2 }, { "Snares", DrumKind::Snare, 60, 0.8 }, { "Claps", DrumKind::Clap, 60, 0.9 },
                             { "Hi-Hats", DrumKind::HiHat, 60, 0.4 }, { "Open Hats", DrumKind::OpenHat, 60, 2.0 }, { "808s", DrumKind::Bass808, 36, 3.0 },
                             { "Rims", DrumKind::Rim, 60, 0.3 }, { "Percs", DrumKind::Perc, 67, 1.0 } };
        const char* adj[] = { "Venom", "Coil", "Fang", "Shadow", "Crypt", "Scale", "Blood", "Hiss", "Viper", "Ash" };
        std::minstd_rand rng (2027);
        std::uniform_real_distribution<float> u (0.0f, 1.0f);
        for (auto& c : cats)
            for (int v = 0; v < 8; ++v)
            {
                DrumInstrument::Shape sh { 0.85f + 0.3f * u (rng), 0.6f + 0.9f * u (rng), 0.7f + 0.7f * u (rng), 0.8f + 1.2f * u (rng) };
                if (c.kind == DrumKind::Bass808) { sh.tune = 1.0f; sh.decay = 0.7f + 0.8f * u (rng); }
                auto b = renderDrumHit (c.kind, sh, (unsigned) (v * 977 + 13), c.pitch, sr, c.secs * sh.decay + 0.2);
                String name = String ("ZS ") + adj[(v + (int) c.kind) % 10] + " " + String (c.folder).trimCharactersAtEnd ("s").replace ("Hi-Hat", "Hat") + " " + String (v + 1);
                if (c.kind == DrumKind::Bass808) name = String ("ZS ") + adj[v % 10] + " 808 (C1)";
                writeWav (k.getChildFile (c.folder).getChildFile (name + ".wav"), b, sr);
            }
        writeFX (k.getChildFile ("FX"), sr);
        k.getChildFile ("version.txt").replaceWithText ("2");
    }

private:
    static void writeFX (const File& dir, double sr)
    {
        std::minstd_rand rng (7);
        std::uniform_real_distribution<float> nd (-1.0f, 1.0f);
        auto make = [&] (double secs) { AudioBuffer<float> b (2, (int) (sr * secs)); b.clear(); return b; };
        auto finish = [&] (AudioBuffer<float>& b) { const float pk = b.getMagnitude (0, b.getNumSamples()); if (pk > 0) b.applyGain (0.85f / pk); };
        const double twoPi = MathConstants<double>::twoPi;

        { // riser: noise through a rising band-pass + rising tone
            auto b = make (4.0); Biquad bpL, bpR; double ph = 0;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double t = i / sr, k = t / 4.0;
                if (i % 32 == 0) { bpL.bandpass (300 + 9000 * k * k, 2.0, sr); bpR = bpL; }
                ph += (200 + 1800 * k * k) / sr;
                const float tone = (float) std::sin (twoPi * ph) * 0.2f * (float) k;
                b.setSample (0, i, (bpL.process (nd (rng)) * 1.5f + tone) * (float) k);
                b.setSample (1, i, (bpR.process (nd (rng)) * 1.5f + tone) * (float) k);
            }
            finish (b); Packs::writeWav (dir.getChildFile ("ZS Serpent Riser.wav"), b, sr);
        }
        { // downlifter
            auto b = make (3.0); Biquad bp;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double k = 1.0 - i / (sr * 3.0);
                if (i % 32 == 0) bp.bandpass (200 + 8000 * k * k, 1.5, sr);
                const float s = bp.process (nd (rng)) * (float) (k * k) * 1.5f;
                b.setSample (0, i, s); b.setSample (1, i, s);
            }
            finish (b); Packs::writeWav (dir.getChildFile ("ZS Shed Downlifter.wav"), b, sr);
        }
        { // impact: sub boom + noise burst
            auto b = make (3.0); double ph = 0; OnePole lp; lp.setLP (2500, sr);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double t = i / sr;
                ph += (35 + 80 * std::exp (-t / 0.08)) / sr;
                const float s = (float) (std::sin (twoPi * ph) * std::exp (-t / 0.9)) + lp.lp (nd (rng)) * (float) std::exp (-t / 0.25) * 0.8f;
                b.setSample (0, i, std::tanh (s * 1.5f)); b.setSample (1, i, std::tanh (s * 1.5f));
            }
            finish (b); Packs::writeWav (dir.getChildFile ("ZS Strike Impact.wav"), b, sr);
        }
        { // crash: metallic partials + noise
            auto b = make (3.5); Biquad hp; hp.highpass (3000, 0.7, sr); double ph[6] {};
            const double fr[6] = { 3150, 4410, 5230, 6870, 7940, 9310 };
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double t = i / sr; float m = 0;
                for (int k = 0; k < 6; ++k) { ph[k] += fr[k] / sr; m += (float) (std::sin (twoPi * ph[k]) > 0 ? 1 : -1); }
                const float s = (hp.process (nd (rng)) + m * 0.08f) * (float) std::exp (-t / 0.9);
                b.setSample (0, i, s); b.setSample (1, i, hp.process (nd (rng)) * (float) std::exp (-t / 0.9) + m * 0.06f * (float) std::exp (-t / 0.9));
            }
            finish (b); Packs::writeWav (dir.getChildFile ("ZS Crash 1.wav"), b, sr);
            AudioBuffer<float> r (2, b.getNumSamples());
            for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) r.setSample (c, i, b.getSample (c, b.getNumSamples() - 1 - i));
            Packs::writeWav (dir.getChildFile ("ZS Reverse Crash.wav"), r, sr);
        }
        { // vinyl/hiss ambience loop
            auto b = make (8.0); OnePole lp; lp.setLP (5000, sr);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                float s = lp.lp (nd (rng)) * 0.08f;
                if (nd (rng) > 0.9993f) s += nd (rng) * 0.6f;     // crackle
                b.setSample (0, i, s); b.setSample (1, i, lp.lp (nd (rng)) * 0.08f + (s - lp.z) * 0.2f);
            }
            finish (b); b.applyGain (0.5f); Packs::writeWav (dir.getChildFile ("ZS Crypt Hiss Ambience.wav"), b, sr);
        }
    }
};

} // namespace zs
