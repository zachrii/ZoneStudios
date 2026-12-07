// Sound quality: high-quality interpolation (playlist clips, sampler, resample) and dithered 16-bit export
#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#define private public
#define protected public
#include "MainComponent.h"
#undef private
#undef protected
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static double db (double x) { return 20 * std::log10 (jmax (1e-12, x)); }

// level of a sine at `hz` in x (sample rate sr), by correlation
static double level (const float* x, int n, double hz, double sr)
{
    double c = 0, s = 0;
    for (int i = 0; i < n; ++i) { const double ph = MathConstants<double>::twoPi * hz * i / sr; c += x[i] * std::cos (ph); s += x[i] * std::sin (ph); }
    return 2 * std::sqrt (c * c + s * s) / n;
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    interp::warm();
    // 1. a 44.1 kHz file played on a 48 kHz device keeps its top end (the old straight-line reading lost several dB here)
    {
        const double inSr = 44100, outSr = 48000; const int n = 44100;
        std::vector<float> src ((size_t) n);
        for (int i = 0; i < n; ++i) src[(size_t) i] = 0.5f * (float) std::sin (MathConstants<double>::twoPi * 17000 * i / inSr);
        std::vector<float> out (40000), lin (40000);
        for (int i = 0; i < 40000; ++i)
        {
            const double p = 2000 + i * inSr / outSr; const int k = (int) p; const float f = (float) (p - k);
            out[(size_t) i] = interp::read (src.data(), n, p, inSr / outSr);
            lin[(size_t) i] = src[(size_t) k] + (src[(size_t) k + 1] - src[(size_t) k]) * f;
        }
        const double a = db (level (out.data(), 40000, 17000, outSr) / 0.5), b = db (level (lin.data(), 40000, 17000, outSr) / 0.5);
        std::printf ("      17 kHz at 44.1 -> 48 kHz: new %.2f dB, old %.2f dB\n", a, b);
        check (std::abs (a) < 0.3, "17 kHz keeps its level when a 44.1 kHz sample plays at 48 kHz");
        check (b < a - 1.5, "...and the old method really was duller (test can tell them apart)");
    }
    // 2. pitching a sample an octave up doesn't fold its highs back down as metallic noise
    {
        const double sr = 48000; const int n = 96000;
        std::vector<float> src ((size_t) n);
        for (int i = 0; i < n; ++i) src[(size_t) i] = 0.5f * (float) std::sin (MathConstants<double>::twoPi * 15000 * i / sr);
        std::vector<float> out (40000), old (40000);
        auto hermite = [&] (double pos) { const int i = (int) pos; const float f = (float) (pos - i); const float* d = src.data();
            const float xm1 = d[i - 1], x0 = d[i], x1 = d[i + 1], x2 = d[i + 2];
            const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            return ((c3 * f + c2) * f + c1) * f + x0; };
        for (int i = 0; i < 40000; ++i) { out[(size_t) i] = interp::read (src.data(), n, 100 + i * 2.0001, 2.0001); old[(size_t) i] = hermite (100 + i * 2.0001); }
        const double fold = 48000 - 30000.0 * 1.00005;   // 30 kHz folds back to ~18 kHz
        const double alias = db (level (out.data(), 40000, fold, sr) / 0.5), was = db (level (old.data(), 40000, fold, sr) / 0.5);
        std::printf ("      15 kHz pitched up an octave: alias at 18 kHz new %.1f dB, old sampler %.1f dB\n", alias, was);
        check (alias < -30 && alias < was - 15, "pitching up an octave folds far less noise back down than the old sampler");
    }
    // 3. steady levels stay exactly the same at any position and speed
    {
        std::vector<float> dc (4000, 0.5f); bool ok = true;
        for (double step : { 0.5, 1.0, 1.37, 2.5, 5.0 })
            for (double p = 100; p < 3000; p += 37.123) ok = ok && std::abs (interp::read (dc.data(), 4000, p, step) - 0.5f) < 1e-4f;
        check (ok, "a steady level reads back unchanged at every speed");
    }
    // 4. same rate, no pitch: samples come out bit-exact (nothing is filtered when nothing needs it)
    {
        std::vector<float> r (1000); Random rng (1); for (auto& x : r) x = rng.nextFloat() - 0.5f;
        bool ok = true; for (int i = 0; i < 1000; ++i) ok = ok && interp::read (r.data(), 1000, (double) i) == r[(size_t) i];
        check (ok, "unpitched clips at the project rate play bit-exact");
    }
    // 5. 16-bit exports are dithered: a very quiet fade doesn't turn into stepped distortion
    {
        AppState st; st.engine.prepareOffline (48000, 512);
        File dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("zs_quality"); dir.deleteRecursively(); dir.createDirectory();
        File quiet = dir.getChildFile ("quiet.wav");
        {
            WavAudioFormat wav; std::unique_ptr<FileOutputStream> os (quiet.createOutputStream());
            std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), 48000, 2, 32, {}, 0)); os.release();
            AudioBuffer<float> b (2, 48000);
            for (int i = 0; i < 48000; ++i) b.setSample (0, i, 0.4f / 32768.0f * (float) std::sin (MathConstants<double>::twoPi * 1000 * i / 48000)), b.setSample (1, i, b.getSample (0, i));
            w->writeFromAudioSampleBuffer (b, 0, 48000);
        }
        st.edit ([&] (Project& p) { p.bpm = 120; });
        auto asset = std::make_shared<AudioAsset>();
        { AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (quiet)); asset->buffer.setSize (2, (int) r->lengthInSamples); r->read (&asset->buffer, 0, (int) r->lengthInSamples, 0, true, true); asset->sampleRate = r->sampleRate; }
        st.edit ([&] (Project& p) { p.assets.push_back (asset); Clip c; c.kind = Clip::AudioClip; c.asset = 0; c.track = 0; c.start = 0; c.length = 8; p.clips.push_back (c); });
        Engine::ExportOptions o; o.ext = "wav"; o.master = true;
        File out = dir.getChildFile ("out.wav");
        check (st.engine.exportAudio (out, {}, o, 16), "16-bit export runs");
        AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (out));
        AudioBuffer<float> got (2, 40000); if (r) r->read (&got, 0, 40000, 0, true, true);
        std::set<int> values; for (int i = 2000; i < 30000; ++i) values.insert (roundToInt (got.getSample (0, i) * 32768.0f));
        // without dither a 0.4-step sine rounds to silence (one value); with dither the signal survives as a few levels
        const double l = level (got.getReadPointer (0) + 2000, 28000, 1000, 48000) * 32768.0;
        std::printf ("      quiet 1 kHz after 16-bit export: %.2f steps (was 0.4 in)\n", l);
        check (r != nullptr && values.size() >= 3 && l > 0.2 && l < 0.6, "a sound quieter than one 16-bit step survives a 16-bit export (dither)");
        dir.deleteRecursively();
    }
    std::printf (fails ? "%d FAILED\n" : "ALL PASS\n", fails);
    return fails;
}
