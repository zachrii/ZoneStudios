// Zone Studios - project data model (v2)
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <map>
#include <set>
#include <memory>
#include <vector>

namespace zs
{
using namespace juce;

constexpr int kStepsPerBeat      = 4;     // 1 step = a 16th note
constexpr int kStepsPerBar       = 16;
constexpr int kNumMixerTracks    = 33;    // 0 = master, 1..32 inserts
constexpr int kNumPlaylistTracks = 60;
constexpr int kSlotsPerTrack     = 10;   // same as FL Studio
constexpr int kMaxSends          = 4;

enum class InstType { Drum = 0, Synth, Sampler, Plugin };   // Plugin = an AU / VST3 instrument (Serum, Spire, Kontakt...)
enum class DrumKind { Kick = 0, Snare, Clap, HiHat, OpenHat, Bass808, Rim, Perc, NumKinds };

inline String drumName (DrumKind k)
{
    static const char* n[] = { "Kick", "Snare", "Clap", "Hi-Hat", "Open Hat", "808", "Rim", "Perc" };
    return n[(int) k];
}

struct Note
{
    int pitch = 60;
    double start = 0;     // steps (16ths)
    double length = 1;    // steps
    float velocity = 0.8f;
    float pan = 0.0f;
    bool slide = false;   // glide from the previous note (808s / leads)
    float probability = 1.0f;   // chance the note plays each time (step probability)
    String label;         // user label shown inside the note
};

inline Note mkNote (int pitch, double start, double length, float vel) { Note n; n.pitch = pitch; n.start = start; n.length = length; n.velocity = vel; return n; }

struct SynthParams
{
    int   wave = 0;          // 0 saw, 1 square, 2 sine, 3 supersaw, 4 triangle
    float attack = 0.005f, decay = 0.25f, sustain = 0.7f, release = 0.25f;
    float cutoff = 6000.0f, resonance = 0.2f;
    float detune = 0.2f;     // supersaw spread
    int   octave = 0;
    float glide = 0.06f;     // seconds, used by slide notes
};

struct SynthPreset { const char* name; const char* category; SynthParams p; };
inline const std::vector<SynthPreset>& synthPresets()
{
    static const std::vector<SynthPreset> v {
        { "Dark Pluck",     "Plucks", { 0, 0.002f, 0.30f, 0.0f, 0.25f, 2500.0f, 0.35f, 0.2f, 0 } },
        { "Glass Pluck",    "Plucks", { 4, 0.001f, 0.45f, 0.0f, 0.40f, 8000.0f, 0.25f, 0.0f, 1 } },
        { "Drill Pluck",    "Plucks", { 1, 0.001f, 0.18f, 0.0f, 0.15f, 3200.0f, 0.45f, 0.0f, 0 } },
        { "Supersaw Lead",  "Leads",  { 3, 0.005f, 0.20f, 0.8f, 0.30f, 7000.0f, 0.15f, 0.35f, 0 } },
        { "Venom Lead",     "Leads",  { 0, 0.003f, 0.30f, 0.7f, 0.20f, 4200.0f, 0.55f, 0.0f, 0, 0.08f } },
        { "Square Lead",    "Leads",  { 1, 0.004f, 0.20f, 0.8f, 0.20f, 5000.0f, 0.20f, 0.0f, 0, 0.05f } },
        { "Warm Pad",       "Pads",   { 3, 0.60f, 0.80f, 0.8f, 1.20f, 2200.0f, 0.10f, 0.25f, 0 } },
        { "Crypt Pad",      "Pads",   { 3, 1.20f, 1.00f, 0.9f, 2.00f, 1400.0f, 0.30f, 0.45f, -1 } },
        { "Ghost Choir",    "Pads",   { 4, 0.90f, 1.00f, 0.9f, 1.60f, 3000.0f, 0.05f, 0.0f, 0 } },
        { "Sub Bass",       "Bass",   { 2, 0.005f, 0.20f, 1.0f, 0.15f, 600.0f, 0.0f, 0.0f, -1 } },
        { "Reese Bass",     "Bass",   { 3, 0.01f, 0.30f, 0.9f, 0.20f, 900.0f, 0.25f, 0.30f, -2 } },
        { "Square Keys",    "Keys",   { 1, 0.004f, 0.40f, 0.4f, 0.35f, 3500.0f, 0.2f, 0.0f, 0 } },
        { "Soft Bell",      "Keys",   { 4, 0.002f, 0.90f, 0.0f, 0.80f, 9000.0f, 0.1f, 0.0f, 1 } },
        { "Music Box",      "Keys",   { 2, 0.001f, 1.20f, 0.0f, 1.00f, 9000.0f, 0.0f, 0.0f, 2 } },
        { "Night Organ",    "Keys",   { 4, 0.01f, 0.30f, 1.0f, 0.10f, 2500.0f, 0.1f, 0.0f, 0 } },
        { "Siren Lead",     "Leads",  { 2, 0.01f, 0.30f, 0.9f, 0.30f, 9000.0f, 0.0f, 0.0f, 1, 0.12f } },
    };
    return v;
}

struct SamplerParams
{
    float attack = 0.001f, release = 0.05f;
    float pitch = 0;          // semitones
    bool reverse = false;
    bool oneShot = true;      // ignore note-off
};

struct Channel
{
    String name = "Kick";
    InstType type = InstType::Drum;
    DrumKind drum = DrumKind::Kick;
    SynthParams synth;
    int synthPreset = 0;
    SamplerParams sampler;
    String samplePath;
    float volume = 0.8f, pan = 0.0f;
    bool mute = false, solo = false;
    int mixerTrack = 1;            // 1..32
    int rootNote = 60;             // note used by the step sequencer
    Colour colour { 0xffd0142f };
    // InstType::Plugin: the loaded instrument (shared, so undo snapshots keep it alive) ...
    std::shared_ptr<AudioPluginInstance> plugin;
    // ... or, when it couldn't be loaded on this Mac, what it was (<PLUGIN> description + state) so it isn't lost
    String missingPlugin;
};

struct Pattern
{
    String name = "Pattern 1";
    int lengthSteps = kStepsPerBar;
    Colour colour { 0xffb3122b };
    std::vector<std::vector<Note>> notes;   // [channel] -> notes

    std::vector<Note>& forChannel (int c)
    {
        if ((int) notes.size() <= c) notes.resize ((size_t) c + 1);
        return notes[(size_t) c];
    }
    const std::vector<Note>* channelNotes (int c) const
    {
        return isPositiveAndBelow (c, (int) notes.size()) ? &notes[(size_t) c] : nullptr;
    }
    bool isEmpty() const { for (auto& v : notes) if (! v.empty()) return false; return true; }
};

struct AudioAsset
{
    String name;
    AudioBuffer<float> buffer;    // stereo
    double sampleRate = 44100.0;
    File file;
};

// what an automation clip controls
struct AutoTarget
{
    enum Kind { None = 0, MixerVolume, MixerPan, ChannelVolume, ChannelPan, SynthCutoff, Tempo, PluginParam };
    Kind kind = None;
    int index = 0;        // mixer track / channel
    int slot = 0, param = 0;   // plugin parameter
    bool operator== (const AutoTarget& o) const { return kind == o.kind && index == o.index && slot == o.slot && param == o.param; }
};

struct AutoPoint { double pos = 0; float value = 0.5f; float tension = 0; };  // pos in steps from clip start

struct Clip
{
    enum Kind { PatternClip = 0, AudioClip = 1, AutomationClip = 2 };
    Kind kind = PatternClip;
    int track = 0;           // playlist row
    double start = 0;        // steps
    double length = 16;      // steps
    int pattern = 0;
    int asset = -1;
    double offsetSec = 0;    // where in the audio the clip starts
    float gain = 1.0f;       // audio clip gain
    float pitch = 0;         // semitones (audio: resample)
    bool reverse = false;
    double fadeIn = 0, fadeOut = 0;   // seconds
    bool muted = false;
    String name;
    Colour colour { 0 };     // 0 = default
    AutoTarget target;
    std::vector<AutoPoint> points;

    // value of an automation clip at local step position
    float valueAt (double local) const
    {
        if (points.empty()) return 0.5f;
        if (local <= points.front().pos) return points.front().value;
        for (size_t i = 1; i < points.size(); ++i)
        {
            if (local <= points[i].pos)
            {
                const auto& a = points[i - 1]; const auto& b = points[i];
                double t = (local - a.pos) / jmax (1e-9, b.pos - a.pos);
                const double ten = b.tension;               // -1..1 curve
                if (std::abs (ten) > 0.001) t = ten > 0 ? std::pow (t, 1.0 + ten * 4.0) : 1.0 - std::pow (1.0 - t, 1.0 - ten * 4.0);
                return (float) (a.value + (b.value - a.value) * t);
            }
        }
        return points.back().value;
    }
};

struct Send { int target = 0; float level = 0.0f; bool pre = false; };

struct MixerTrack
{
    String name;
    float volume = 0.8f, pan = 0.0f, width = 1.0f;
    bool mute = false, solo = false, invert = false;
    int route = 0;                              // 0 = master; -1 = nowhere
    std::array<Send, kMaxSends> sends {};       // level 0 = unused
    Colour colour { 0 };
    std::array<std::unique_ptr<AudioPluginInstance>, kSlotsPerTrack> slots;
    std::array<bool, kSlotsPerTrack> bypass {};
    std::array<float, kSlotsPerTrack> slotMix { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };     // wet/dry per effect
    std::array<std::atomic<float>, kSlotsPerTrack> slotCpu {};                // share of the audio budget each effect uses
    std::atomic<float> peakL { 0 }, peakR { 0 }, rms { 0 };
    std::atomic<int> clips { 0 };
    // delay-compensation line (engine owned)
    AudioBuffer<float> delayLine;
    int delayWrite = 0;
};

struct PlaylistTrack
{
    String name;
    Colour colour { 0 };
    bool mute = false, solo = false;
    float height = 1.0f;
    int insert = 0;          // mixer insert that audio clips on this track play through (0 = master)
};

struct Project
{
    String name = "Untitled";
    File file;
    double bpm = 140.0;
    int key = 11, scale = 1;        // B major by default
    float swing = 0.0f;             // 0..1
    std::vector<Channel> channels;
    std::vector<Pattern> patterns;
    std::vector<Clip> clips;
    std::vector<std::shared_ptr<AudioAsset>> assets;
    std::vector<std::unique_ptr<MixerTrack>> mixer;
    std::array<PlaylistTrack, kNumPlaylistTracks> tracks;
    std::map<int, String> keyLabels;   // piano-roll key names
    struct MidiLink { int cc; AutoTarget target; String name; };
    std::vector<MidiLink> midiLinks;   // MIDI learn: controller knob -> parameter
    struct Marker { double pos; String name; };
    std::vector<Marker> markers;       // song sections on the Playlist ruler
    struct Info { String title, author, genre, description, notes, artwork; } info;
    bool anyTrackSolo() const { for (auto& t : tracks) if (t.solo) return true; return false; }
    bool trackPlays (int t) const { const auto& tr = tracks[(size_t) jlimit (0, kNumPlaylistTracks - 1, t)]; return ! tr.mute && (! anyTrackSolo() || tr.solo); }

    CriticalSection lock;           // the audio thread holds this while rendering

    Project() { resetMixerAndTracks(); patterns.push_back ({}); }

    void resetMixerAndTracks()
    {
        mixer.clear();
        for (int i = 0; i < kNumMixerTracks; ++i)
        {
            mixer.push_back (std::make_unique<MixerTrack>());
            mixer.back()->name = i == 0 ? "Master" : "Insert " + String (i);
        }
        for (int i = 0; i < kNumPlaylistTracks; ++i) tracks[(size_t) i] = { "Track " + String (i + 1), Colour (0), false, false, 1.0f, i < kNumMixerTracks - 1 ? i + 1 : 0 };
    }

    double songLengthSteps() const
    {
        double end = 0;
        for (auto& c : clips) end = jmax (end, c.start + c.length);
        return end;
    }
};

// state captured for undo/redo (everything except plugin instances)
struct Snapshot
{
    std::vector<Channel> channels;
    std::vector<Pattern> patterns;
    std::vector<Clip> clips;
    std::vector<std::shared_ptr<AudioAsset>> assets;
    std::array<PlaylistTrack, kNumPlaylistTracks> tracks;
    struct Mix { String name; float volume, pan, width; bool mute, solo, invert; int route; std::array<Send, kMaxSends> sends; Colour colour; std::array<float, kSlotsPerTrack> slotMix; };
    std::vector<Mix> mixer;
    double bpm; int key, scale; float swing;
    std::map<int, String> keyLabels;
    std::vector<Project::Marker> markers;
    uint32 remoteEpoch = 0;     // live sessions: how many collaborator changes had arrived when this was taken

    static Snapshot take (const Project& p)
    {
        Snapshot s;
        s.channels = p.channels; s.patterns = p.patterns; s.clips = p.clips; s.assets = p.assets; s.tracks = p.tracks;
        for (auto& m : p.mixer) s.mixer.push_back ({ m->name, m->volume, m->pan, m->width, m->mute, m->solo, m->invert, m->route, m->sends, m->colour, m->slotMix });
        s.bpm = p.bpm; s.key = p.key; s.scale = p.scale; s.swing = p.swing; s.keyLabels = p.keyLabels; s.markers = p.markers;
        return s;
    }
    void restore (Project& p) const
    {
        p.channels = channels; p.patterns = patterns; p.clips = clips; p.assets = assets; p.tracks = tracks;
        for (size_t i = 0; i < mixer.size() && i < p.mixer.size(); ++i)
        {
            auto& m = *p.mixer[i]; auto& s = mixer[i];
            m.name = s.name; m.volume = s.volume; m.pan = s.pan; m.width = s.width; m.mute = s.mute; m.solo = s.solo;
            m.route = s.route; m.sends = s.sends; m.colour = s.colour; m.invert = s.invert; m.slotMix = s.slotMix;
        }
        p.bpm = bpm; p.key = key; p.scale = scale; p.swing = swing; p.keyLabels = keyLabels; p.markers = markers;
    }
};

// ---------------------------------------------------------------- scales & chords
inline const StringArray& keyNames()
{
    static const StringArray k { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return k;
}
inline const StringArray& scaleNames()
{
    static const StringArray s { "Chromatic", "Major", "Minor", "Harmonic Minor", "Minor Pentatonic", "Major Pentatonic", "Blues", "Phrygian", "Dorian" };
    return s;
}
inline const std::vector<int>& scaleIntervals (int scale)
{
    static const std::vector<std::vector<int>> iv {
        { 0,1,2,3,4,5,6,7,8,9,10,11 }, { 0,2,4,5,7,9,11 }, { 0,2,3,5,7,8,10 }, { 0,2,3,5,7,8,11 },
        { 0,3,5,7,10 }, { 0,2,4,7,9 }, { 0,3,5,6,7,10 }, { 0,1,3,5,7,8,10 }, { 0,2,3,5,7,9,10 } };
    return iv[(size_t) jlimit (0, (int) iv.size() - 1, scale)];
}
inline int scaleMask (int key, int scale)
{
    int m = 0;
    for (int i : scaleIntervals (scale)) m |= 1 << ((i + key) % 12);
    return m;
}
inline bool inScale (int pitch, int mask) { return (mask >> (((pitch % 12) + 12) % 12)) & 1; }
inline int snapToScale (int pitch, int mask)
{
    if (inScale (pitch, mask)) return pitch;
    for (int d = 1; d < 12; ++d)
    {
        if (inScale (pitch - d, mask)) return pitch - d;
        if (inScale (pitch + d, mask)) return pitch + d;
    }
    return pitch;
}
inline String noteName (int pitch) { return keyNames()[((pitch % 12) + 12) % 12] + String (pitch / 12 - 1); }

struct ChordType { const char* name; const char* suffix; std::vector<int> iv; };
inline const std::vector<ChordType>& chordTypes()
{
    static const std::vector<ChordType> c {
        { "Major", "", { 0, 4, 7 } }, { "Minor", "m", { 0, 3, 7 } }, { "Dim", "dim", { 0, 3, 6 } }, { "Aug", "aug", { 0, 4, 8 } },
        { "Sus2", "sus2", { 0, 2, 7 } }, { "Sus4", "sus4", { 0, 5, 7 } }, { "Power", "5", { 0, 7 } },
        { "Major 7", "maj7", { 0, 4, 7, 11 } }, { "Minor 7", "m7", { 0, 3, 7, 10 } }, { "Dominant 7", "7", { 0, 4, 7, 10 } },
        { "Half-dim 7", "m7b5", { 0, 3, 6, 10 } }, { "Dim 7", "dim7", { 0, 3, 6, 9 } }, { "Minor-Major 7", "mMaj7", { 0, 3, 7, 11 } },
        { "Add 9", "add9", { 0, 4, 7, 14 } }, { "Minor add 9", "madd9", { 0, 3, 7, 14 } }, { "Major 9", "maj9", { 0, 4, 7, 11, 14 } },
        { "Minor 9", "m9", { 0, 3, 7, 10, 14 } }, { "6", "6", { 0, 4, 7, 9 } }, { "Minor 6", "m6", { 0, 3, 7, 9 } },
    };
    return c;
}

// name the chord made by a set of pitches ("" if fewer than 2 distinct pitch classes)
inline String detectChord (const std::vector<int>& pitches)
{
    if (pitches.empty()) return {};
    int mask = 0, lowest = 999;
    for (int p : pitches) { mask |= 1 << (((p % 12) + 12) % 12); lowest = jmin (lowest, p); }
    int count = 0; for (int i = 0; i < 12; ++i) count += (mask >> i) & 1;
    if (count < 2) return {};
    String best; int bestScore = -1000;
    for (int root = 0; root < 12; ++root)
    {
        if (! ((mask >> root) & 1)) continue;
        for (auto& ct : chordTypes())
        {
            int cm = 0; for (int i : ct.iv) cm |= 1 << ((root + i) % 12);
            const int missing = countNumberOfBits ((uint32) (cm & ~mask)), extra = countNumberOfBits ((uint32) (mask & ~cm));
            if (missing > 0) continue;                   // every chord tone must be present
            int score = 10 * countNumberOfBits ((uint32) (cm)) - 14 * extra + (root == ((lowest % 12) + 12) % 12 ? 3 : 0);
            if (score > bestScore)
            {
                bestScore = score;
                best = keyNames()[root] + ct.suffix;
                const int bass = ((lowest % 12) + 12) % 12;
                if (bass != root) best << "/" << keyNames()[bass];
                if (extra > 0) best << "*";
            }
        }
    }
    return best;
}

} // namespace zs
