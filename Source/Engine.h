// Zone Studios - real-time audio engine (v2)
//  pattern + song sequencing with swing and slides, built-in instruments, audio clips (gain / pitch / reverse / fades),
//  automation clips, 32-insert mixer with routing, sends, sidechain and splitter outputs, plugin delay compensation,
//  live input monitoring + recording, MIDI keyboard input + recording, metronome, browser preview, audio logger,
//  offline export (master and/or split stems).
#pragma once
#include "Model.h"
#include "Instruments.h"
#include "FX.h"
#include "Interp.h"

namespace zs
{

class Engine : public AudioIODeviceCallback, public AudioPlayHead
{
public:
    explicit Engine (Project& p) : project (p)
    {
        interp::warm();
        recordFifoData.resize ((size_t) recordFifo.getTotalSize() * 2);
        midiRecData.resize ((size_t) midiRecFifo.getTotalSize());
        midiCollector.reset (44100.0);
    }

    // ---- transport (any thread)
    std::atomic<bool> playing { false }, songMode { false }, metronome { false }, recording { false };
    std::atomic<double> position { 0.0 };      // steps
    std::atomic<int> currentPattern { 0 };
    std::atomic<int> armedTrack { -1 };        // mixer insert (1..32) taking the mic, -1 = none
    std::atomic<bool> monitorInput { true };
    std::atomic<float> inputPeak { 0 };
    std::atomic<double> loopStart { 0 }, loopEnd { 0 };   // song-mode loop (0/0 = whole song)
    std::atomic<double> punchIn { 0 }, punchOut { 0 };    // recording keeps only this range (0/0 = no punch)
    std::atomic<int> liveChannel { 0 };        // channel the MIDI keyboard plays
    std::atomic<bool> midiRecord { true };     // record MIDI notes while recording
    std::atomic<float> masterPitch { 0 };      // semitones (instruments)
    std::atomic<double> recordStartSteps { 0 };

    MidiMessageCollector midiCollector;        // fed by the MIDI input callback

    void prepareOffline (double rate, int block) { sampleRate = rate; blockSize = block; prepareAll(); }
    bool isPrepared() const { return ! trackBufs.empty(); }
    double getSampleRate() const { return sampleRate; }
    int getBlockSize() const { return blockSize; }
    int getRoundTripLatency() const { return roundTripLatency; }
    int getMaxPluginLatency() const { return maxPluginLatency; }

    void play()  { playing = true; }
    void stop()
    {
        playing = false; recording = false;
        const ScopedLock sl (project.lock);
        for (auto& i : instruments) if (i) i->allOff();
        pendingOffs.clear();
    }
    void togglePlay() { if (playing) stop(); else play(); }
    void rewind() { position = songMode ? loopStart.load() : 0.0; }

    // ---- instruments (message thread; call after changing channels)
    void rebuildInstruments()
    {
        std::vector<std::unique_ptr<Instrument>> fresh;
        for (auto& c : project.channels)
        {
            std::shared_ptr<AudioBuffer<float>> smp; double rate = 44100;
            if (c.type == InstType::Sampler) loadSample (c.samplePath, smp, rate);
            auto inst = makeInstrument (c, smp, rate);
            inst->prepare (sampleRate);
            if (auto* si = dynamic_cast<SamplerInstrument*> (inst.get()))
                for (auto& ly : c.layers)
                {
                    std::shared_ptr<AudioBuffer<float>> lb; double lr = 44100;
                    loadSample (ly.path, lb, lr);
                    si->addLayer (lb, lr, ly);
                }
            fresh.push_back (std::move (inst));
        }
        std::vector<int> chokes (fresh.size() + 1, -1);
        std::vector<LaneState> ls (fresh.size() + 1);
        const ScopedLock sl (project.lock);
        instruments.swap (fresh);
        chokeAt.swap (chokes);
        laneState.swap (ls);
        pendingOffs.clear();
    }

    void updateSynthParams (int channel)
    {
        const ScopedLock sl (project.lock);
        if (! isPositiveAndBelow (channel, (int) instruments.size()) || ! isPositiveAndBelow (channel, (int) project.channels.size())) return;
        auto& ch = project.channels[(size_t) channel];
        if (auto* s = dynamic_cast<SynthInstrument*> (instruments[(size_t) channel].get())) s->setParams (ch.synth);
        if (auto* s = dynamic_cast<SamplerInstrument*> (instruments[(size_t) channel].get())) s->setParams (ch.sampler);
    }

    void previewNote (int channel, int pitch, float vel = 0.8f, double seconds = 0.25)
    {
        const ScopedLock sl (project.lock);
        if (! isPositiveAndBelow (channel, (int) instruments.size())) return;
        if (isPositiveAndBelow (channel, (int) project.channels.size()) && project.channels[(size_t) channel].type == InstType::Sampler)
            if (const int g = project.channels[(size_t) channel].sampler.chokeGroup; g > 0)
                for (int d = 0; d < (int) instruments.size() && d < (int) project.channels.size(); ++d)
                    if (d != channel && project.channels[(size_t) d].type == InstType::Sampler && project.channels[(size_t) d].sampler.chokeGroup == g) instruments[(size_t) d]->choke();
        instruments[(size_t) channel]->noteOn (pitch, vel);
        pendingOffs.push_back ({ channel, pitch, (int) (sampleRate * seconds) });
    }

    // ---- browser preview of an audio file (message thread)
    void previewFile (const File& f)
    {
        std::shared_ptr<AudioBuffer<float>> b; double rate = 44100;
        loadSample (f.getFullPathName(), b, rate, 30.0);
        const ScopedLock sl (project.lock);
        preview = b; previewRate = rate; previewPos = 0;
    }
    void stopPreview() { const ScopedLock sl (project.lock); preview.reset(); }
    void previewBuffer (std::shared_ptr<AudioBuffer<float>> b, double rate, int startSample = 0)
    {
        const ScopedLock sl (project.lock);
        preview = std::move (b); previewRate = rate; previewPos = startSample; previewEnd = -1;
    }
    void previewRange (std::shared_ptr<AudioBuffer<float>> b, double rate, int s0, int s1)
    {
        const ScopedLock sl (project.lock);
        preview = std::move (b); previewRate = rate; previewPos = s0; previewEnd = s1;
    }
    double previewPosition() const { return preview != nullptr ? previewPos : -1.0; }

    // ---- plugins (message thread)
    void preparePlugin (AudioPluginInstance& p)
    {
        p.enableAllBuses();
        p.setPlayConfigDetails (p.getTotalNumInputChannels() > 0 ? 2 : 0, 2, sampleRate, blockSize);   // instruments have no audio input
        p.setPlayHead (this);
        p.prepareToPlay (sampleRate, blockSize);
    }
    // re-preparing a plugin that is already running (audio device restarted, sample rate changed, exporting) must
    // never change its sound: some plugins reset parts of their state when they're re-initialised, so the state is
    // read before and put back if the plugin changed it
    void reprepareKeepingState (AudioPluginInstance& p)
    {
        MemoryBlock before; p.getStateInformation (before);
        preparePlugin (p);
        if (before.getSize() == 0) return;
        MemoryBlock after; p.getStateInformation (after);
        if (after != before) { p.setStateInformation (before.getData(), (int) before.getSize()); ++statesKeptOnPrepare; }
    }
    int statesKeptOnPrepare = 0;       // how often that happened (tests / diagnostics)
    void recalcLatency() { const ScopedLock sl (project.lock); recalcLatencyLocked(); }

    // ---- recording (message thread polls)
    void drainRecording (std::vector<float>& into)
    {
        int s1, n1, s2, n2;
        const int ready = recordFifo.getNumReady();
        if (ready <= 0) return;
        recordFifo.prepareToRead (ready, s1, n1, s2, n2);
        into.insert (into.end(), recordFifoData.begin() + s1, recordFifoData.begin() + s1 + n1);
        if (n2 > 0) into.insert (into.end(), recordFifoData.begin() + s2, recordFifoData.begin() + s2 + n2);
        recordFifo.finishedRead (n1 + n2);
    }
    // drum pads / computer keys: hit any channel (several at once), sample-accurate, recorded like MIDI
    struct PadEv { int channel, pitch; float vel; bool on; };
    void padHit (int channel, int pitch, float vel, bool on)
    {
        int s1, n1, s2, n2;
        padFifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 + n2 == 0) return;
        padData[(size_t) (n1 > 0 ? s1 : s2)] = { channel, pitch, vel, on };
        padFifo.finishedWrite (1);
    }
    AbstractFifo padFifo { 256 };
    std::array<PadEv, 256> padData {};

    struct MidiRec { double pos; int channel; int pitch; float vel; bool on; };
    void drainMidiRecording (std::vector<MidiRec>& into)
    {
        int s1, n1, s2, n2;
        const int ready = midiRecFifo.getNumReady();
        if (ready <= 0) return;
        midiRecFifo.prepareToRead (ready, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) into.push_back (midiRecData[(size_t) (s1 + i)]);
        for (int i = 0; i < n2; ++i) into.push_back (midiRecData[(size_t) (s2 + i)]);
        midiRecFifo.finishedRead (n1 + n2);
    }
    std::atomic<int> midiActivity { 0 }, lastCC { -1 };
    std::atomic<float> metroVolume { 1.0f };
    std::atomic<int64> countInLeft { 0 }; int64 countInTotal = 0;
    void startCountIn (int bars) { countInTotal = (int64) (bars * 4 * sampleRate * 60.0 / project.bpm); countInLeft = countInTotal; }

    // ---- audio logger: the last 60 seconds of the master output (message thread)
    AudioBuffer<float> grabLogger()
    {
        const ScopedLock sl (project.lock);
        const int len = logger.getNumSamples(), filled = (int) jmin<int64> (len, loggerTotal);
        AudioBuffer<float> out (2, jmax (1, filled));
        out.clear();
        for (int i = 0; i < filled; ++i)
        {
            const int r = (int) (((loggerTotal - filled + i) % len + len) % len);
            out.setSample (0, i, logger.getSample (0, r)); out.setSample (1, i, logger.getSample (1, r));
        }
        // trim leading silence
        int first = 0; while (first < filled - 1 && std::abs (out.getSample (0, first)) < 1e-5f && std::abs (out.getSample (1, first)) < 1e-5f) ++first;
        if (first > 0) { AudioBuffer<float> t (2, filled - first); for (int c = 0; c < 2; ++c) t.copyFrom (c, 0, out, c, first, filled - first); return t; }
        return out;
    }

    // master scope for the visualizer
    void readScope (std::vector<float>& into)
    {
        into.resize (scope.size());
        const int w = scopeWrite.load();
        for (size_t i = 0; i < scope.size(); ++i) into[i] = scope[(size_t) ((w + (int) i) % (int) scope.size())];
    }

    // ---- AudioPlayHead (plugins get tempo + position)
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (project.bpm);
        p.setTimeSignature (TimeSignature { 4, 4 });
        const double q = position.load() / kStepsPerBeat;
        p.setPpqPosition (q);
        p.setPpqPositionOfLastBarStart (std::floor (q / 4.0) * 4.0);
        p.setTimeInSeconds (q * 60.0 / project.bpm);
        p.setTimeInSamples ((int64) (q * 60.0 / project.bpm * sampleRate));
        p.setIsPlaying (playing.load());
        p.setIsRecording (recording.load());
        return p;
    }

    // ---- AudioIODeviceCallback
    void audioDeviceAboutToStart (AudioIODevice* d) override
    {
        sampleRate = d->getCurrentSampleRate();
        blockSize = jmax (32, d->getCurrentBufferSizeSamples());
        roundTripLatency = d->getInputLatencyInSamples() + d->getOutputLatencyInSamples();
        midiCollector.reset (sampleRate);
        prepareAll();
    }
    void audioDeviceStopped() override {}

    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                           int n, const AudioIODeviceCallbackContext&) override
    {
        const ScopedNoDenormals noDenormals;
        for (int c = 0; c < numOut; ++c) if (out[c]) FloatVectorOperations::clear (out[c], n);
        const ScopedTryLock sl (project.lock);
        if (! sl.isLocked() || n > maxBlock) return;     // UI is mid-edit: skip one block (played notes wait in the collector, so none hang)
        MidiBuffer midi;
        midiCollector.removeNextBlockOfMessages (midi, n);
        processBlock (in, numIn, out, numOut, n, true, &midi);
    }

    // ---- offline export
    struct ExportOptions { bool master = true, stems = false; int onlyTrack = -1; double from = -1, to = -1; String ext = "wav"; };
    bool exportAudio (const File& masterFile, const File& stemFolder, ExportOptions opt, int bits, std::function<void(float)> progress = nullptr)
    {
        playing = false;
        const ScopedLock sl (project.lock);
        const double songLen = project.songLengthSteps();
        const bool useRange = opt.to > opt.from && opt.from >= 0;
        const bool useSong = songLen > 0 || useRange;
        const double lenSteps = useRange ? opt.to - opt.from : (useSong ? songLen : (double) patternLength() * 4);
        const double stepsPerSec = project.bpm / 60.0 * kStepsPerBeat;
        const int64 total = (int64) (lenSteps / stepsPerSec * sampleRate + sampleRate * 2.0);

        WavAudioFormat wav; FlacAudioFormat flac; OggVorbisAudioFormat ogg;
        auto makeWriter = [&] (const File& f0) -> std::unique_ptr<AudioFormatWriter>
        {
            const File f = f0.withFileExtension (opt.ext);
            f.deleteFile();
            std::unique_ptr<FileOutputStream> os (f.createOutputStream());
            if (os == nullptr) return nullptr;
            AudioFormat* fmt = opt.ext == "flac" ? (AudioFormat*) &flac : (opt.ext == "ogg" ? (AudioFormat*) &ogg : (AudioFormat*) &wav);
            const int b = opt.ext == "flac" ? jmin (bits, 24) : (opt.ext == "ogg" ? 32 : bits);
            std::unique_ptr<AudioFormatWriter> w (fmt->createWriterFor (os.get(), sampleRate, 2, b, {}, opt.ext == "ogg" ? 8 : 0));
            if (w != nullptr) os.release();
            return w;
        };
        std::unique_ptr<AudioFormatWriter> mw;
        if (opt.master) { mw = makeWriter (masterFile); if (mw == nullptr) return false; }
        std::vector<std::unique_ptr<AudioFormatWriter>> stems ((size_t) kNumMixerTracks);
        if (opt.stems)
        {
            stemFolder.createDirectory();
            for (int t = 1; t < kNumMixerTracks; ++t)
                if (trackHasSources (t) && (opt.onlyTrack < 0 || opt.onlyTrack == t))
                    stems[(size_t) t] = makeWriter (stemFolder.getChildFile (String (t).paddedLeft ('0', 2) + " " + File::createLegalFileName (project.mixer[(size_t) t]->name) + ".wav"));
        }

        const bool savedSong = songMode; const double savedPos = position;
        const ScopedValueSetter<bool> keepPeaks (floatExport, opt.ext == "wav" && bits == 32);
        songMode = useSong; position = useRange ? opt.from : 0.0; playing = true;
        for (auto& i : instruments) i->allOff();
        pendingOffs.clear();
        resetPluginsAndDelays();
        for (size_t t = 0; t < stems.size(); ++t) stemTap[t] = stems[t].get();
        ditherExport = bits <= 16 && opt.ext != "ogg";
        ditherBuf.setSize (2, blockSize);

        const ScopedNoDenormals noDenormals;
        AudioBuffer<float> buf (2, blockSize);
        int64 done = 0;
        while (done < total)
        {
            const int n = (int) jmin<int64> (blockSize, total - done);
            float* outs[2] = { buf.getWritePointer (0), buf.getWritePointer (1) };
            for (auto* o : outs) FloatVectorOperations::clear (o, n);
            if (done * 1.0 / sampleRate * stepsPerSec >= lenSteps) playing = false;
            processBlock (nullptr, 0, outs, 2, n, false, nullptr);
            if (mw) writeExport (mw.get(), buf, n);
            done += n;
            if (progress) progress ((float) done / (float) total);
        }
        for (auto& t : stemTap) t = nullptr;
        playing = false; songMode = savedSong; position = savedPos;
        for (auto& i : instruments) i->allOff();
        pendingOffs.clear();
        return true;
    }

    static void loadSample (const String& path, std::shared_ptr<AudioBuffer<float>>& out, double& rate, double maxSeconds = 60.0)
    {
        File f (path);
        if (! f.existsAsFile()) return;
        AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return;
        const int len = (int) jmin<int64> (r->lengthInSamples, (int64) (r->sampleRate * maxSeconds));
        auto b = std::make_shared<AudioBuffer<float>> (2, jmax (1, len));
        r->read (b.get(), 0, len, 0, true, true);
        out = b; rate = r->sampleRate;
    }

private:
    struct PendingOff { int channel, pitch, samplesLeft; };

    int patternLength() const
    {
        const int p = currentPattern.load();
        return isPositiveAndBelow (p, (int) project.patterns.size()) ? project.patterns[(size_t) p].lengthSteps : kStepsPerBar;
    }
    bool trackHasSources (int t) const
    {
        for (auto& c : project.channels) if (c.mixerTrack == t) return true;
        for (auto& c : project.clips) if (c.kind == Clip::AudioClip && c.insert == t) return true;
        for (auto& tr : project.tracks) if (tr.insert == t) for (auto& c : project.clips) if (c.kind == Clip::AudioClip && project.tracks[(size_t) jlimit (0, kNumPlaylistTracks - 1, c.track)].insert == t) return true;
        for (int s = 1; s < kNumMixerTracks; ++s) { if (project.mixer[(size_t) s]->route == t) return true; for (auto& snd : project.mixer[(size_t) s]->sends) if (snd.level > 0 && snd.target == t) return true; }
        return false;
    }

    void prepareAll()
    {
        maxBlock = jmax (blockSize, 4096);
        const ScopedLock sl (project.lock);
        for (auto& i : instruments) i->prepare (sampleRate);
        trackBufs.clear(); outBufs.clear();
        for (int t = 0; t < kNumMixerTracks; ++t) { trackBufs.emplace_back (2, maxBlock); outBufs.emplace_back (2, maxBlock); }
        chanBuf.setSize (2, maxBlock);
        dryBuf.setSize (2, maxBlock);
        order.reserve (kNumMixerTracks + 1);
        onBuf.reserve (4096); liveBuf.reserve (512); padBuf.reserve (512); evBuf.reserve (4096); pendingOffs.reserve (8192); sustained.reserve (256);
        for (auto& mt : project.mixer)
            for (auto& s : mt->slots) if (s) reprepareKeepingState (*s);
        for (auto& c : project.channels) if (c.plugin) reprepareKeepingState (*c.plugin);
        recalcLatencyLocked();
        clickPhase = 0; clickLeft = 0;
        logger.setSize (2, (int) (sampleRate * 60.0)); logger.clear(); loggerTotal = 0;
    }

    void resetPluginsAndDelays()
    {
        for (auto& c : project.channels) if (c.plugin) c.plugin->reset();
        for (auto& mt : project.mixer)
        {
            for (auto& s : mt->slots) if (s) s->reset();
            mt->delayLine.clear();
        }
    }

    void recalcLatencyLocked()
    {
        maxPluginLatency = 0;
        for (int t = 1; t < kNumMixerTracks; ++t) maxPluginLatency = jmax (maxPluginLatency, trackLatency (t));
        for (int t = 1; t < kNumMixerTracks; ++t)
        {
            auto& mt = *project.mixer[(size_t) t];
            const int need = maxPluginLatency - trackLatency (t);
            mt.delayLine.setSize (2, jmax (1, need + 1), false, true, true);
            mt.delayLine.clear(); mt.delayWrite = 0;
        }
    }
    int trackLatency (int t) const
    {
        int lat = 0;
        auto& mt = *project.mixer[(size_t) t];
        for (int s = 0; s < kSlotsPerTrack; ++s) if (mt.slots[(size_t) s] && ! mt.bypass[(size_t) s]) lat += mt.slots[(size_t) s]->getLatencySamples();
        return lat;
    }

    // order in which inserts are processed so every source is ready before it is summed into its destination
    void computeOrder (std::vector<int>& ord)
    {
        // allocation-free Kahn sort over a fixed adjacency matrix (runs every block on the audio thread)
        bool adj[kNumMixerTracks][kNumMixerTracks] = {};
        int indeg[kNumMixerTracks] = {};
        auto edge = [&] (int a, int b)
        {
            if (a >= 1 && b >= 1 && a != b && a < kNumMixerTracks && b < kNumMixerTracks && ! adj[a][b]) { adj[a][b] = true; ++indeg[b]; }
        };
        for (int t = 1; t < kNumMixerTracks; ++t)
        {
            auto& mt = *project.mixer[(size_t) t];
            edge (t, mt.route);
            for (auto& sd : mt.sends) if (sd.level > 0) edge (t, sd.target);
            for (auto& sl : mt.slots)
                if (auto* fx = dynamic_cast<ZoneFX*> (sl.get()))
                {
                    edge (fx->sidechainTrack(), t);
                    edge (t, fx->extraTargetA()); edge (t, fx->extraTargetB());
                }
        }
        ord.clear();                                  // capacity reserved in prepareAll
        bool done[kNumMixerTracks] = {};
        int queue[kNumMixerTracks]; int qh = 0, qt = 0;
        for (int t = 1; t < kNumMixerTracks; ++t) if (indeg[t] == 0) queue[qt++] = t;
        while (qh < qt)
        {
            const int t = queue[qh++];
            ord.push_back (t); done[t] = true;
            for (int b = 1; b < kNumMixerTracks; ++b) if (adj[t][b] && --indeg[b] == 0) queue[qt++] = b;
        }
        for (int t = 1; t < kNumMixerTracks; ++t) if (! done[t]) ord.push_back (t);   // cycle: index order
    }

    // schedule note on/offs for notes of one pattern between local steps [a, b)
    struct On { int channel, pitch; float vel; bool slide; int offset; double length; float pan; float fine = 0, modX = 0.5f, modY = 0; float slideSec = 0; };
    void collectNotes (const Pattern& pat, double a, double b, double blockStartSteps, double stepsPerSample, double clipEnd, std::vector<On>& ons)
    {
        const double plen = jmax (1, pat.lengthSteps);
        double la = std::fmod (a, plen); if (la < 0) la += plen;
        const double lb = la + (b - a);
        const double swingShift = project.swing * 0.5;
        for (int c = 0; c < (int) pat.notes.size() && c < (int) project.channels.size(); ++c)
            for (auto& nt : pat.notes[(size_t) c])
            {
                double s0 = nt.start;
                const double inPair = std::fmod (s0, 2.0);
                if (swingShift > 0 && inPair >= 1.0 && inPair < 1.0 + 1e-6) s0 += swingShift;
                for (double wrap : { 0.0, plen })
                {
                    const double st = s0 + wrap;
                    if (st >= la && st < lb)
                    {
                        const double absSteps = blockStartSteps + (st - la);
                        if (absSteps >= clipEnd) continue;
                        if (nt.probability < 0.999f && random.nextFloat() > nt.probability) continue;   // step probability
                        ons.push_back ({ c, nt.pitch, nt.velocity, nt.slide, (int) ((st - la) / stepsPerSample), jmin (nt.length, clipEnd - absSteps), nt.pan, nt.fine, nt.modX, nt.modY,
                                         nt.slide && nt.slideFull ? (float) (nt.length / stepsPerSample / sampleRate) : 0.0f });
                    }
                }
            }
    }

    bool channelAudible (int c) const
    {
        bool anySolo = false;
        for (auto& ch : project.channels) anySolo |= ch.solo;
        auto& ch = project.channels[(size_t) c];
        return ! ch.mute && (! anySolo || ch.solo);
    }

    void applyAutomation (double pos)
    {
        for (auto& clip : project.clips)
        {
            if (clip.kind != Clip::AutomationClip || clip.muted || pos < clip.start || pos >= clip.start + clip.length) continue;
            if (! project.trackPlays (clip.track)) continue;
            applyTarget (clip.target, clip.valueAt (pos - clip.start));
        }
    }
    void applyTarget (const AutoTarget& tg, float v)
    {
        {
            switch (tg.kind)
            {
                case AutoTarget::MixerVolume: if (isPositiveAndBelow (tg.index, kNumMixerTracks)) project.mixer[(size_t) tg.index]->volume = v * 1.25f; break;
                case AutoTarget::MixerPan:    if (isPositiveAndBelow (tg.index, kNumMixerTracks)) project.mixer[(size_t) tg.index]->pan = v * 2 - 1; break;
                case AutoTarget::ChannelVolume: if (isPositiveAndBelow (tg.index, (int) project.channels.size())) project.channels[(size_t) tg.index].volume = v; break;
                case AutoTarget::ChannelPan:  if (isPositiveAndBelow (tg.index, (int) project.channels.size())) project.channels[(size_t) tg.index].pan = v * 2 - 1; break;
                case AutoTarget::SynthCutoff:
                    if (isPositiveAndBelow (tg.index, (int) project.channels.size()) && isPositiveAndBelow (tg.index, (int) instruments.size()))
                    {
                        auto& ch = project.channels[(size_t) tg.index];
                        ch.synth.cutoff = 40.0f * std::pow (500.0f, v);
                        if (auto* s = dynamic_cast<SynthInstrument*> (instruments[(size_t) tg.index].get())) s->setParams (ch.synth);
                    }
                    break;
                case AutoTarget::Tempo: project.bpm = 60.0 + v * 140.0; break;
                case AutoTarget::PluginParam:
                    if (isPositiveAndBelow (tg.index, kNumMixerTracks) && isPositiveAndBelow (tg.slot, kSlotsPerTrack))
                        if (auto* pl = project.mixer[(size_t) tg.index]->slots[(size_t) tg.slot].get())
                        {
                            auto params = pl->getParameters();
                            if (isPositiveAndBelow (tg.param, params.size()) && std::abs (params[tg.param]->getValue() - v) > 1e-4f) params[tg.param]->setValue (v);
                        }
                    break;
                default: break;
            }
        }
    }

    void renderAudioClips (double pos0, int n, double stepsPerSample, double stepsPerSec)
    {
        for (auto& clip : project.clips)
        {
            if (clip.kind != Clip::AudioClip || clip.muted || ! isPositiveAndBelow (clip.asset, (int) project.assets.size())) continue;
            const auto& tr = project.tracks[(size_t) jlimit (0, kNumPlaylistTracks - 1, clip.track)];
            if (! project.trackPlays (clip.track)) continue;
            const double a = jmax (pos0, clip.start), b = jmin (pos0 + n * stepsPerSample, clip.start + clip.length);
            if (b <= a) continue;
            auto& asset = *project.assets[(size_t) clip.asset];
            const int len = asset.buffer.getNumSamples();
            const float* AL = asset.buffer.getReadPointer (0);
            const float* AR = asset.buffer.getReadPointer (asset.buffer.getNumChannels() > 1 ? 1 : 0);
            auto& tb = trackBufs[(size_t) jlimit (0, kNumMixerTracks - 1, clip.insert >= 0 ? clip.insert : tr.insert)];
            const double rate = std::pow (2.0, clip.pitch / 12.0);
            const double step = rate * asset.sampleRate / sampleRate; // source samples per output sample
            const double clipSec = clip.length / stepsPerSec;
            const int i0 = (int) ((a - pos0) / stepsPerSample), i1 = jmin (n, (int) std::ceil ((b - pos0) / stepsPerSample));
            for (int i = i0; i < i1; ++i)
            {
                const double local = (pos0 + i * stepsPerSample - clip.start) / stepsPerSec;       // seconds into clip
                double src = local * rate + clip.offsetSec;
                if (clip.reverse) src = (double) len / asset.sampleRate - src;
                const double sp = src * asset.sampleRate;
                const int s0 = (int) sp;
                if (s0 < 0 || s0 + 1 >= len) continue;
                float g = clip.gain;
                if (clip.fadeIn > 0 && local < clip.fadeIn) g *= (float) (local / clip.fadeIn);
                if (clip.fadeOut > 0 && clipSec - local < clip.fadeOut) g *= (float) jmax (0.0, (clipSec - local) / clip.fadeOut);
                const float l = interp::read (AL, len, sp, step);
                tb.getWritePointer (0)[i] += l * g;
                tb.getWritePointer (1)[i] += (AR == AL ? l : interp::read (AR, len, sp, step)) * g;
            }
        }
    }

    void processBlock (const float* const* in, int numIn, float* const* out, int numOut, int n, bool live, MidiBuffer* midi)
    {
        for (auto& b : trackBufs) b.clear (0, n);
        const double pos0 = position.load();
        const bool counting = live && countInLeft > 0 && playing.load();
        const bool isPlaying = playing.load() && ! counting;
        const bool song = songMode.load();
        if (isPlaying && song) applyAutomation (pos0);
        const double stepsPerSec = project.bpm / 60.0 * kStepsPerBeat;
        const double stepsPerSample = stepsPerSec / sampleRate;

        // ---------- sequencing
        auto& ons = onBuf; ons.clear();      // kept between blocks: no allocation while playing
        double newPos = pos0;
        if (isPlaying)
        {
            const double span = n * stepsPerSample;
            if (! song)
            {
                const int p = jlimit (0, (int) project.patterns.size() - 1, currentPattern.load());
                const auto& pat = project.patterns[(size_t) p];
                collectNotes (pat, pos0, pos0 + span, pos0, stepsPerSample, 1e12, ons);
                if (! pat.lanes.empty()) applyLanes (pat, std::fmod (pos0, (double) jmax (1, pat.lengthSteps)));
                newPos = std::fmod (pos0 + span, (double) jmax (1, pat.lengthSteps));
            }
            else
            {
                for (auto& clip : project.clips)
                {
                    if (clip.kind != Clip::PatternClip || clip.muted || ! isPositiveAndBelow (clip.pattern, (int) project.patterns.size())) continue;
                    if (! project.trackPlays (clip.track)) continue;
                    const double a = jmax (pos0, clip.start), b = jmin (pos0 + span, clip.start + clip.length);
                    if (b <= a) continue;
                    const size_t before = ons.size();
                    collectNotes (project.patterns[(size_t) clip.pattern], a - clip.start + clip.offsetSec, b - clip.start + clip.offsetSec, a,
                                  stepsPerSample, clip.start + clip.length, ons);
                    const int shift = (int) ((a - pos0) / stepsPerSample);
                    for (size_t k = before; k < ons.size(); ++k) ons[k].offset += shift;
                    const auto& cp = project.patterns[(size_t) clip.pattern];
                    if (! cp.lanes.empty() && pos0 >= clip.start)
                        applyLanes (cp, std::fmod (pos0 - clip.start + clip.offsetSec, (double) jmax (1, cp.lengthSteps)));
                }
                newPos = pos0 + span;
                double end = loopEnd > loopStart ? loopEnd.load() : project.songLengthSteps();
                if (end <= 0) end = kStepsPerBar * 4;
                if (newPos >= end) newPos = (loopEnd > loopStart ? loopStart.load() : 0.0) + (newPos - end);
            }
        }

        releaseLanes();
        // ---------- live MIDI keyboard (+ sustain pedal, pitch bend, mod wheel, MIDI-learn links)
        auto& liveEvs = liveBuf; liveEvs.clear();
        const int live0 = liveChannel.load();
        if (midi != nullptr)
            for (const auto m : *midi)
            {
                const auto msg = m.getMessage();
                if (msg.isController())
                {
                    const int cc = msg.getControllerNumber(); const float val = msg.getControllerValue() / 127.0f;
                    lastCC = cc; midiActivity = 6;
                    if (cc == 64)
                    {
                        sustain = val >= 0.5f;
                        if (! sustain) { for (int p : sustained) liveEvs.push_back ({ m.samplePosition, false, p, 0 }); sustained.clear(); }
                    }
                    else if (cc == 1 && isPositiveAndBelow (live0, (int) instruments.size())) instruments[(size_t) live0]->setMod (val);
                    for (auto& link : project.midiLinks) if (link.cc == cc) applyTarget (link.target, val);
                    continue;
                }
                if (msg.isPitchWheel())
                {
                    if (isPositiveAndBelow (live0, (int) instruments.size())) instruments[(size_t) live0]->setBend ((msg.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
                    continue;
                }
                if (msg.isNoteOn()) liveEvs.push_back ({ m.samplePosition, true, msg.getNoteNumber(), msg.getFloatVelocity() });
                else if (msg.isNoteOff())
                {
                    if (sustain) { sustained.push_back (msg.getNoteNumber()); continue; }
                    liveEvs.push_back ({ m.samplePosition, false, msg.getNoteNumber(), 0 });
                }
                else continue;
                midiActivity = 6;
                if (recording && isPlaying && midiRecord)
                {
                    int s1, n1, s2, n2;
                    midiRecFifo.prepareToWrite (1, s1, n1, s2, n2);
                    if (n1 + n2 > 0)
                    {
                        midiRecData[(size_t) (n1 > 0 ? s1 : s2)] = { pos0 + m.samplePosition * stepsPerSample, live0, liveEvs.back().pitch, liveEvs.back().vel, liveEvs.back().on };
                        midiRecFifo.finishedWrite (1);
                    }
                }
            }

        // ---------- pad hits
        auto& padEvs = padBuf; padEvs.clear();
        {
            int s1, n1, s2, n2;
            const int ready = padFifo.getNumReady();
            if (ready > 0)
            {
                padFifo.prepareToRead (ready, s1, n1, s2, n2);
                for (int i = 0; i < n1; ++i) padEvs.push_back (padData[(size_t) (s1 + i)]);
                for (int i = 0; i < n2; ++i) padEvs.push_back (padData[(size_t) (s2 + i)]);
                padFifo.finishedRead (n1 + n2);
                midiActivity = 6;
                if (recording && isPlaying && midiRecord)
                    for (auto& p : padEvs)
                    {
                        int w1, m1, w2, m2;
                        midiRecFifo.prepareToWrite (1, w1, m1, w2, m2);
                        if (m1 + m2 == 0) break;
                        midiRecData[(size_t) (m1 > 0 ? w1 : w2)] = { pos0, p.channel, p.pitch, p.vel, p.on };
                        midiRecFifo.finishedWrite (1);
                    }
            }
        }

        // ---------- instruments: render in segments split at events
        const int mp = (int) std::round (masterPitch.load());
        // choke groups: a note on one channel cuts the others in its group, at the exact sample it starts
        const int numInst = jmin ((int) instruments.size(), (int) project.channels.size(), (int) chokeAt.size());
        for (int c = 0; c < numInst; ++c) chokeAt[(size_t) c] = -1;
        auto chokeFrom = [&] (int c, int off)
        {
            const auto& ch = project.channels[(size_t) c];
            const int g = ch.type == InstType::Sampler ? ch.sampler.chokeGroup : 0;
            if (g <= 0) return;
            for (int d = 0; d < numInst; ++d)
                if (d != c && project.channels[(size_t) d].type == InstType::Sampler && project.channels[(size_t) d].sampler.chokeGroup == g)
                    chokeAt[(size_t) d] = chokeAt[(size_t) d] < 0 ? off : jmin (chokeAt[(size_t) d], off);
        };
        for (auto& o : ons) if (o.channel < numInst && channelAudible (o.channel)) chokeFrom (o.channel, jlimit (0, n - 1, o.offset));
        if (live0 >= 0 && live0 < numInst) for (auto& e : liveEvs) if (e.on) chokeFrom (live0, jlimit (0, n - 1, e.off));
        for (auto& p : padEvs) if (p.on && isPositiveAndBelow (p.channel, numInst)) chokeFrom (p.channel, 0);
        for (int c = 0; c < (int) instruments.size() && c < (int) project.channels.size(); ++c)
        {
            auto& ch = project.channels[(size_t) c];
            chanBuf.clear (0, n);
            float* L = chanBuf.getWritePointer (0);
            float* R = chanBuf.getWritePointer (1);
            auto& evs = evBuf; evs.clear();
            for (auto& o : ons)
                if (o.channel == c)
                {
                    const int off = jlimit (0, n - 1, o.offset);
                    evs.push_back ({ off, true, o.pitch + mp, o.vel, o.slide, o.pan, o.fine, o.modX, o.modY, o.slideSec });
                    const int lenS = jmax (1, (int) (o.length / stepsPerSample));
                    pendingOffs.push_back ({ c, o.pitch + mp, off + lenS });
                }
            if (c == live0) for (auto& e : liveEvs) evs.push_back ({ jlimit (0, n - 1, e.off), e.on, e.pitch + mp, e.vel, false, 0.0f });
            for (auto& p : padEvs) if (p.channel == c) evs.push_back ({ 0, p.on, p.pitch + mp, p.vel, false, 0.0f });
            for (auto& po : pendingOffs)
                if (po.channel == c && po.samplesLeft < n) evs.push_back ({ jmax (0, po.samplesLeft), false, po.pitch, 0, false, 0.0f });
            std::stable_sort (evs.begin(), evs.end(), [] (const Ev& x, const Ev& y) { return x.off < y.off || (x.off == y.off && ! x.on && y.on); });

            int cursor = 0;
            auto& inst = *instruments[(size_t) c];
            inst.tempo = project.bpm;
            const int chokeOff = c < (int) chokeAt.size() ? chokeAt[(size_t) c] : -1;
            bool choked = chokeOff < 0;
            for (auto& e : evs)
            {
                if (! choked && chokeOff <= e.off)
                {
                    if (chokeOff > cursor) { inst.render (L + cursor, R + cursor, chokeOff - cursor); cursor = chokeOff; }
                    inst.choke(); choked = true;
                }
                if (e.off > cursor) { inst.render (L + cursor, R + cursor, e.off - cursor); cursor = e.off; }
                if (e.on) { if (channelAudible (c)) { inst.nextPan = e.pan; inst.nextFine = e.fine; inst.nextModX = e.modX; inst.nextModY = e.modY; inst.nextSlideSec = e.slideSec; inst.noteOn (e.pitch, e.vel, e.slide); inst.nextSlideSec = 0; inst.nextFine = 0; inst.nextModX = 0.5f; inst.nextModY = 0; } }
                else inst.noteOff (e.pitch);
            }
            if (! choked) { if (chokeOff > cursor) { inst.render (L + cursor, R + cursor, chokeOff - cursor); cursor = chokeOff; } inst.choke(); }
            if (cursor < n) inst.render (L + cursor, R + cursor, n - cursor);

            const float cv = ch.volume * expressionOf (c);
            const float pl = cv * std::sqrt (0.5f * (1.0f - ch.pan)), pr = cv * std::sqrt (0.5f * (1.0f + ch.pan));
            const int mt = jlimit (0, kNumMixerTracks - 1, ch.mixerTrack);
            trackBufs[(size_t) mt].addFrom (0, 0, L, n, pl * 1.414f);
            trackBufs[(size_t) mt].addFrom (1, 0, R, n, pr * 1.414f);
        }
        for (auto& po : pendingOffs) po.samplesLeft -= n;
        pendingOffs.erase (std::remove_if (pendingOffs.begin(), pendingOffs.end(), [] (const PendingOff& p) { return p.samplesLeft < 0; }), pendingOffs.end());

        if (isPlaying && song) renderAudioClips (pos0, n, stepsPerSample, stepsPerSec);

        // ---------- microphone: record + monitor through the armed track
        if (live && in != nullptr && numIn > 0)
        {
            float pk = 0;
            const int armed = armedTrack.load();
            for (int i = 0; i < n; ++i)
            {
                float s = 0;
                for (int c = 0; c < numIn; ++c) if (in[c]) s += in[c][i];
                s /= (float) numIn;
                pk = jmax (pk, std::abs (s));
                monoIn[(size_t) (i & 8191)] = s;
            }
            inputPeak = jmax (pk, inputPeak.load() * 0.9f);
            if (armed > 0 && armed < kNumMixerTracks)
            {
                if (monitorInput)
                    for (int i = 0; i < n; ++i)
                    {
                        trackBufs[(size_t) armed].getWritePointer (0)[i] += monoIn[(size_t) i];
                        trackBufs[(size_t) armed].getWritePointer (1)[i] += monoIn[(size_t) i];
                    }
                if (recording && isPlaying)
                {
                    int s1, n1, s2, n2;
                    recordFifo.prepareToWrite (n, s1, n1, s2, n2);
                    for (int i = 0; i < n1; ++i) recordFifoData[(size_t) (s1 + i)] = monoIn[(size_t) i];
                    for (int i = 0; i < n2; ++i) recordFifoData[(size_t) (s2 + i)] = monoIn[(size_t) (n1 + i)];
                    recordFifo.finishedWrite (n1 + n2);
                }
            }
        }

        // ---------- count-in clicks before recording
        if (counting)
        {
            const double spBeat = sampleRate * 60.0 / project.bpm;
            for (int i = 0; i < n; ++i)
            {
                const int64 k = countInTotal - countInLeft + i;
                if (k % (int64) spBeat == 0) { clickLeft = (int) (sampleRate * 0.03); clickFreq = (k / (int64) spBeat) % 4 == 0 ? 1760.0 : 1100.0; }
                if (clickLeft > 0)
                {
                    clickPhase += clickFreq / sampleRate;
                    const float v = (float) std::sin (2 * MathConstants<double>::pi * clickPhase) * (clickLeft / (float) (sampleRate * 0.03)) * 0.35f * metroVolume.load();
                    trackBufs[0].getWritePointer (0)[i] += v; trackBufs[0].getWritePointer (1)[i] += v;
                    --clickLeft;
                }
            }
            countInLeft -= n;
        }
        // ---------- metronome (into master)
        if (metronome && isPlaying)
        {
            for (int i = 0; i < n; ++i)
            {
                const double s = pos0 + i * stepsPerSample;
                const double prev = s - stepsPerSample;
                if (std::floor (s / kStepsPerBeat) != std::floor (prev / kStepsPerBeat) || (i == 0 && std::fmod (s, kStepsPerBeat) < stepsPerSample))
                {
                    clickLeft = (int) (sampleRate * 0.03);
                    clickFreq = (std::fmod (std::floor (s / kStepsPerBeat), 4.0) == 0.0) ? 1760.0 : 1100.0;
                }
                if (clickLeft > 0)
                {
                    clickPhase += clickFreq / sampleRate;
                    const float v = (float) std::sin (2 * MathConstants<double>::pi * clickPhase) * (clickLeft / (float) (sampleRate * 0.03)) * 0.25f * metroVolume.load();
                    trackBufs[0].getWritePointer (0)[i] += v; trackBufs[0].getWritePointer (1)[i] += v;
                    --clickLeft;
                }
            }
        }

        // ---------- mixer inserts (in dependency order) -> routes / sends -> master
        bool anySolo = false;
        for (int t = 1; t < kNumMixerTracks; ++t) anySolo |= project.mixer[(size_t) t]->solo;
        computeOrder (order);
        MidiBuffer noMidi;
        for (int t : order)
        {
            auto& mt = *project.mixer[(size_t) t];
            auto& tb = trackBufs[(size_t) t];
            AudioBuffer<float> view (tb.getArrayOfWritePointers(), 2, n);
            for (int s = 0; s < kSlotsPerTrack; ++s)
                if (auto* pl = mt.slots[(size_t) s].get())
                    if (! mt.bypass[(size_t) s])
                    {
                        auto* fx = dynamic_cast<ZoneFX*> (pl);
                        if (fx != nullptr)
                        {
                            const int sc = fx->sidechainTrack();
                            fx->sidechain = isPositiveAndBelow (sc, kNumMixerTracks) && sc > 0 ? &outBufs[(size_t) sc] : nullptr;
                        }
                        const float mixAmt = mt.slotMix[(size_t) s];
                        if (mixAmt < 0.999f) for (int c = 0; c < 2; ++c) dryBuf.copyFrom (c, 0, view, c, 0, n);
                        const auto t0 = Time::getHighResolutionTicks();
                        noMidi.clear(); pl->processBlock (view, noMidi);
                        const double used = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0) / (n / sampleRate);
                        mt.slotCpu[(size_t) s] = (float) (mt.slotCpu[(size_t) s].load() * 0.9 + used * 0.1);
                        if (mixAmt < 0.999f) for (int c = 0; c < 2; ++c) { view.applyGain (c, 0, n, mixAmt); view.addFrom (c, 0, dryBuf, c, 0, n, 1.0f - mixAmt); }
                        if (fx != nullptr)
                        {
                            if (const int a = fx->extraTargetA(); a > 0 && a < kNumMixerTracks && a != t) for (int c = 0; c < 2; ++c) trackBufs[(size_t) a].addFrom (c, 0, fx->extraA, c, 0, n);
                            if (const int b = fx->extraTargetB(); b > 0 && b < kNumMixerTracks && b != t) for (int c = 0; c < 2; ++c) trackBufs[(size_t) b].addFrom (c, 0, fx->extraB, c, 0, n);
                        }
                    }
            trackEq (t, mt, view, n);
            applyDelay (mt, view, n);
            const bool audible = ! mt.mute && (! anySolo || mt.solo || isSoloFeeder (t));
            // stereo width (mid/side)
            if (std::abs (mt.width - 1.0f) > 0.01f)
            {
                float* L = view.getWritePointer (0); float* R = view.getWritePointer (1);
                for (int i = 0; i < n; ++i) { const float m = (L[i] + R[i]) * 0.5f, sd = (L[i] - R[i]) * 0.5f * mt.width; L[i] = m + sd; R[i] = m - sd; }
            }
            if (mt.invert) view.applyGain (-1.0f);
            for (auto& sd : mt.sends)            // pre-fader sends
                if (sd.pre && sd.level > 0 && sd.target >= 0 && sd.target < kNumMixerTracks && sd.target != t && audible)
                    for (int c = 0; c < 2; ++c) trackBufs[(size_t) sd.target].addFrom (c, 0, view, c, 0, n, sd.level);
            const float gl = audible ? mt.volume * std::sqrt (1.0f - mt.pan) : 0.0f;
            const float gr = audible ? mt.volume * std::sqrt (1.0f + mt.pan) : 0.0f;
            view.applyGain (0, 0, n, gl); view.applyGain (1, 0, n, gr);
            mt.rms = jmax (view.getRMSLevel (0, 0, n), view.getRMSLevel (1, 0, n)) * 0.2f + mt.rms.load() * 0.8f;
            mt.peakL = jmax (view.getMagnitude (0, 0, n), mt.peakL.load() * 0.85f);
            mt.peakR = jmax (view.getMagnitude (1, 0, n), mt.peakR.load() * 0.85f);
            for (int c = 0; c < 2; ++c) outBufs[(size_t) t].copyFrom (c, 0, view, c, 0, n);
            if (auto* w = stemTap[(size_t) t]) writeExport (w, view, n);
            const int dest = mt.route;
            if (dest >= 0 && dest < kNumMixerTracks && dest != t)
                for (int c = 0; c < 2; ++c) trackBufs[(size_t) dest].addFrom (c, 0, view, c, 0, n);
            for (auto& sd : mt.sends)
                if (! sd.pre && sd.level > 0 && sd.target >= 0 && sd.target < kNumMixerTracks && sd.target != t)
                    for (int c = 0; c < 2; ++c) trackBufs[(size_t) sd.target].addFrom (c, 0, view, c, 0, n, sd.level);
        }

        auto& master = *project.mixer[0];
        AudioBuffer<float> mview (trackBufs[0].getArrayOfWritePointers(), 2, n);
        for (int s = 0; s < kSlotsPerTrack; ++s)
            if (auto* pl = master.slots[(size_t) s].get())
                if (! master.bypass[(size_t) s])
                {
                    const auto t0 = Time::getHighResolutionTicks();
                    const float mixAmt = master.slotMix[(size_t) s];
                    if (mixAmt < 0.999f) for (int c = 0; c < 2; ++c) dryBuf.copyFrom (c, 0, mview, c, 0, n);
                    noMidi.clear(); pl->processBlock (mview, noMidi);
                    if (mixAmt < 0.999f) for (int c = 0; c < 2; ++c) { mview.applyGain (c, 0, n, mixAmt); mview.addFrom (c, 0, dryBuf, c, 0, n, 1.0f - mixAmt); }
                    master.slotCpu[(size_t) s] = (float) (master.slotCpu[(size_t) s].load() * 0.9 + 0.1 * Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0) / (n / sampleRate));
                }
        trackEq (0, master, mview, n);
        if (std::abs (master.width - 1.0f) > 0.01f)
        {
            float* L = mview.getWritePointer (0); float* R = mview.getWritePointer (1);
            for (int i = 0; i < n; ++i) { const float m = (L[i] + R[i]) * 0.5f, sd = (L[i] - R[i]) * 0.5f * master.width; L[i] = m + sd; R[i] = m - sd; }
        }
        mview.applyGain (0, 0, n, (master.mute ? 0.0f : master.volume) * std::sqrt (1.0f - master.pan));
        mview.applyGain (1, 0, n, (master.mute ? 0.0f : master.volume) * std::sqrt (1.0f + master.pan));
        if (master.invert) mview.applyGain (-1.0f);
        if (mview.getMagnitude (0, n) > 1.0f) ++master.clips;          // would have clipped
        master.rms = jmax (mview.getRMSLevel (0, 0, n), mview.getRMSLevel (1, 0, n)) * 0.2f + master.rms.load() * 0.8f;

        // browser preview (after master gain, before the safety clip)
        if (preview != nullptr)
        {
            const int len = preview->getNumSamples();
            const double step = previewRate / sampleRate;
            for (int i = 0; i < n; ++i)
            {
                const int k = (int) previewPos;
                if (k + 1 >= len || (previewEnd > 0 && k >= previewEnd)) { preview.reset(); break; }
                mview.getWritePointer (0)[i] += preview->getSample (0, k) * 0.8f;
                mview.getWritePointer (1)[i] += preview->getSample (preview->getNumChannels() > 1 ? 1 : 0, k) * 0.8f;
                previewPos += step;
            }
        }

        for (int c = 0; c < 2 && ! floatExport; ++c)          // safety soft-clip (a 32-bit float file can hold anything above 0 dB)
        {
            float* d = mview.getWritePointer (c);
            for (int i = 0; i < n; ++i) if (std::abs (d[i]) > 0.95f) d[i] = (d[i] > 0 ? 1.0f : -1.0f) * (0.95f + 0.05f * std::tanh ((std::abs (d[i]) - 0.95f) * 20.0f));
        }
        master.peakL = jmax (mview.getMagnitude (0, 0, n), master.peakL.load() * 0.85f);
        master.peakR = jmax (mview.getMagnitude (1, 0, n), master.peakR.load() * 0.85f);
        for (int c = 0; c < numOut; ++c)
            if (out[c]) FloatVectorOperations::copy (out[c], mview.getReadPointer (jmin (c, 1)), n);

        if (live)
        {
            const int len = logger.getNumSamples();
            if (len > 0)
                for (int i = 0; i < n; ++i)
                {
                    const int w = (int) (loggerTotal % len);
                    logger.setSample (0, w, mview.getSample (0, i)); logger.setSample (1, w, mview.getSample (1, i));
                    ++loggerTotal;
                }
            int w = scopeWrite.load();
            for (int i = 0; i < n; i += 2) { scope[(size_t) w] = (mview.getSample (0, i) + mview.getSample (1, i)) * 0.5f; w = (w + 1) % (int) scope.size(); }
            scopeWrite = w;
        }

        if (isPlaying) position = newPos;
    }

    // a muted-by-solo track still plays if it feeds a soloed track
    bool isSoloFeeder (int t) const
    {
        int r = project.mixer[(size_t) t]->route, guard = 0;
        while (r > 0 && r < kNumMixerTracks && guard++ < kNumMixerTracks)
        {
            if (project.mixer[(size_t) r]->solo) return true;
            r = project.mixer[(size_t) r]->route;
        }
        return false;
    }

    // low shelf, peak, high shelf after the effects; costs nothing while flat
    void trackEq (int t, const MixerTrack& mt, AudioBuffer<float>& b, int n)
    {
        for (size_t k = 0; k < 3; ++k)
        {
            auto& z = eqState[(size_t) t][k];
            if (std::abs (mt.eqGain[k]) < 0.01f) { z = {}; continue; }
            std::array<EqBiquad, ZoneEQ7::maxSections> s;
            ZoneEQ7::design (k == 0 ? ZoneEQ7::LowShelf : k == 1 ? ZoneEQ7::Peak : ZoneEQ7::HighShelf, 0, mt.eqFreq[k], mt.eqGain[k], 0.7, sampleRate, s);
            for (size_t c = 0; c < 2; ++c)
            {
                auto* d = b.getWritePointer ((int) c); double z1 = z[c * 2], z2 = z[c * 2 + 1];
                for (int i = 0; i < n; ++i) { const double in = d[i], o = s[0].b0 * in + z1; z1 = s[0].b1 * in - s[0].a1 * o + z2; z2 = s[0].b2 * in - s[0].a2 * o; d[i] = (float) o; }
                z[c * 2] = z1; z[c * 2 + 1] = z2;
            }
        }
    }
    std::array<std::array<std::array<double, 4>, 3>, (size_t) kNumMixerTracks> eqState {};
    void applyDelay (MixerTrack& mt, AudioBuffer<float>& b, int n)
    {
        const int len = mt.delayLine.getNumSamples();
        if (len <= 1) return;
        for (int c = 0; c < 2; ++c)
        {
            float* d = b.getWritePointer (c);
            float* line = mt.delayLine.getWritePointer (c);
            int w = mt.delayWrite;
            for (int i = 0; i < n; ++i)
            {
                const float x = d[i];
                const int r = (w + 1) % len;
                d[i] = line[r];
                line[w] = x;
                w = r;
            }
            if (c == 1) mt.delayWrite = w;
        }
    }

    Project& project;
    double sampleRate = 44100.0;
    int blockSize = 512, maxBlock = 4096, roundTripLatency = 0, maxPluginLatency = 0;
    std::vector<std::unique_ptr<Instrument>> instruments;
    std::vector<int> chokeAt;        // per channel: sample in this block where its choke group cuts it (-1 = no)
    // Piano Roll controller lanes: last value sent per channel (so plugins only get changes), and which ones a lane drives
    struct LaneState { float mod = 0, bend = 0.5f, expr = 1; bool modOn = false, bendOn = false, exprOn = false, seenMod = false, seenBend = false, seenExpr = false; };
    std::vector<LaneState> laneState;
    float expressionOf (int c) const { return isPositiveAndBelow (c, (int) laneState.size()) && laneState[(size_t) c].exprOn ? laneState[(size_t) c].expr : 1.0f; }
    void applyLanes (const Pattern& pat, double local)
    {
        const int numInst = jmin ((int) instruments.size(), (int) project.channels.size(), (int) laneState.size());
        for (auto& l : pat.lanes)
        {
            if (! isPositiveAndBelow (l.channel, numInst) || l.points.empty()) continue;
            const float v = l.valueAt (local);
            auto& s = laneState[(size_t) l.channel];
            auto& inst = *instruments[(size_t) l.channel];
            switch (l.kind)
            {
                case CCLane::ModWheel:   s.seenMod = true; if (! s.modOn || std::abs (v - s.mod) > 0.004f) { inst.setMod (v); s.mod = v; s.modOn = true; } break;
                case CCLane::PitchBend:  s.seenBend = true; if (! s.bendOn || std::abs (v - s.bend) > 0.0005f) { inst.setBend ((v - 0.5f) * 4.0f); s.bend = v; s.bendOn = true; } break;
                case CCLane::Expression: s.seenExpr = true; s.expr = v; s.exprOn = true; break;
                case CCLane::PluginParam:
                    if (auto* pl = project.channels[(size_t) l.channel].plugin.get())
                    {
                        auto params = pl->getParameters();
                        if (isPositiveAndBelow (l.param, params.size()) && std::abs (params[l.param]->getValue() - v) > 1e-4f) params[l.param]->setValue (v);
                    }
                    break;
                default: break;
            }
        }
    }
    // lanes that stopped playing (pattern ended, transport stopped): put the controller back to rest
    void releaseLanes()
    {
        const int numInst = jmin ((int) instruments.size(), (int) laneState.size());
        for (int c = 0; c < numInst; ++c)
        {
            auto& s = laneState[(size_t) c];
            if (s.modOn && ! s.seenMod) { instruments[(size_t) c]->setMod (0); s.modOn = false; s.mod = 0; }
            if (s.bendOn && ! s.seenBend) { instruments[(size_t) c]->setBend (0); s.bendOn = false; s.bend = 0.5f; }
            if (s.exprOn && ! s.seenExpr) { s.exprOn = false; s.expr = 1; }
            s.seenMod = s.seenBend = s.seenExpr = false;
        }
    }
    std::vector<AudioBuffer<float>> trackBufs, outBufs;
    std::vector<int> order;
    bool floatExport = false;
    struct LiveEv { int off; bool on; int pitch; float vel; };
    struct Ev { int off; bool on; int pitch; float vel; bool slide; float pan; float fine = 0, modX = 0.5f, modY = 0; float slideSec = 0; };
    std::vector<On> onBuf; std::vector<LiveEv> liveBuf; std::vector<PadEv> padBuf; std::vector<Ev> evBuf;
    AudioBuffer<float> chanBuf, dryBuf;
    std::vector<PendingOff> pendingOffs;
    AbstractFifo recordFifo { 1 << 21 };
    std::vector<float> recordFifoData;
    AbstractFifo midiRecFifo { 4096 };
    std::vector<MidiRec> midiRecData;
    std::array<float, 8192> monoIn {};
    double clickPhase = 0, clickFreq = 1100; int clickLeft = 0;
    std::shared_ptr<AudioBuffer<float>> preview; double previewRate = 44100, previewPos = 0; int previewEnd = -1;
    AudioBuffer<float> logger; int64 loggerTotal = 0;
    std::array<float, 1024> scope {}; std::atomic<int> scopeWrite { 0 };
    std::array<AudioFormatWriter*, kNumMixerTracks> stemTap {};
    bool ditherExport = false; AudioBuffer<float> ditherBuf; interp::Dither dither;   // export only
    void writeExport (AudioFormatWriter* w, const AudioBuffer<float>& b, int n)
    {
        if (! ditherExport) { w->writeFromAudioSampleBuffer (b, 0, n); return; }
        for (int c = 0; c < 2; ++c) ditherBuf.copyFrom (c, 0, b, jmin (c, b.getNumChannels() - 1), 0, n);
        dither.apply (ditherBuf, n);
        w->writeFromAudioSampleBuffer (ditherBuf, 0, n);
    }
    Random random;
    bool sustain = false; std::vector<int> sustained;
};

} // namespace zs
