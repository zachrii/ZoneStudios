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
    bool slideFull = false;     // the slide takes its whole length and never sounds on its own (FL Studio imports)
    float probability = 1.0f;   // chance the note plays each time (step probability)
    float fine = 0.0f;    // fine pitch in cents (-100..100)
    float modX = 0.5f;    // per-note filter cutoff (0.5 = unchanged, 0 = 4 octaves down, 1 = 4 octaves up)
    float modY = 0.0f;    // per-note resonance added (0..1)
    String label;         // user label shown inside the note
};

inline Note mkNote (int pitch, double start, double length, float vel) { Note n; n.pitch = pitch; n.start = start; n.length = length; n.velocity = vel; return n; }

struct SynthParams
{
    int   wave = 0;          // 0 saw, 1 square, 2 sine, 3 supersaw, 4 triangle, 5 FM, 6 wavetable
    float attack = 0.005f, decay = 0.25f, sustain = 0.7f, release = 0.25f;
    float cutoff = 6000.0f, resonance = 0.2f;
    float detune = 0.2f;     // supersaw spread
    int   octave = 0;
    float glide = 0.06f;     // seconds, used by slide notes
    // FM (wave 5): a sine modulator at ratio x the note bends a sine carrier; the amount falls from fmIndex over fmDecay s
    float fmRatio = 2.0f, fmIndex = 3.0f, fmDecay = 0.4f, fmFeedback = 0.0f;
    // wavetable (wave 6): position through 8 morphing shapes, swept by an LFO
    float wtPos = 0.3f, wtLfoRate = 0.5f, wtLfoDepth = 0.0f;
    static constexpr int kFM = 5, kWavetable = 6;
    void writeExtra (XmlElement& e) const
    {
        if (wave < kFM) return;
        e.setAttribute ("fmr", fmRatio); e.setAttribute ("fmi", fmIndex); e.setAttribute ("fmd", fmDecay); e.setAttribute ("fmf", fmFeedback);
        e.setAttribute ("wtp", wtPos); e.setAttribute ("wtl", wtLfoRate); e.setAttribute ("wtd", wtLfoDepth);
    }
    void readExtra (const XmlElement& e)
    {
        fmRatio = (float) e.getDoubleAttribute ("fmr", 2.0); fmIndex = (float) e.getDoubleAttribute ("fmi", 3.0);
        fmDecay = (float) e.getDoubleAttribute ("fmd", 0.4); fmFeedback = (float) e.getDoubleAttribute ("fmf", 0.0);
        wtPos = (float) e.getDoubleAttribute ("wtp", 0.3); wtLfoRate = (float) e.getDoubleAttribute ("wtl", 0.5); wtLfoDepth = (float) e.getDoubleAttribute ("wtd", 0.0);
    }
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
        // FM:        wave  A       D      S     R      cutoff    res   det  oct glide  ratio index decay  fb
        { "FM E-Piano",     "Keys",   { 5, 0.002f, 1.20f, 0.3f, 0.60f, 12000.0f, 0.0f, 0.0f, 0, 0.06f, 1.0f, 2.2f, 0.6f, 0.0f } },
        { "FM Bell",        "Keys",   { 5, 0.001f, 2.00f, 0.0f, 1.80f, 16000.0f, 0.0f, 0.0f, 1, 0.06f, 3.5f, 4.0f, 1.2f, 0.0f } },
        { "FM Growl Bass",  "Bass",   { 5, 0.003f, 0.30f, 0.8f, 0.15f, 4000.0f, 0.2f, 0.0f, -1, 0.06f, 1.0f, 5.0f, 2.0f, 0.4f } },
        { "FM Pluck",       "Plucks", { 5, 0.001f, 0.35f, 0.0f, 0.30f, 9000.0f, 0.1f, 0.0f, 0, 0.06f, 2.0f, 6.0f, 0.12f, 0.1f } },
        // wavetable:  wave A       D      S     R      cutoff    res   det  oct glide  (fm x4 unused)              pos   lfo   depth
        { "Morph Pad",      "Pads",   { 6, 0.80f, 1.00f, 0.9f, 1.50f, 6000.0f, 0.1f, 0.0f, 0, 0.06f, 2.0f, 3.0f, 0.4f, 0.0f, 0.35f, 0.15f, 0.6f } },
        { "Vowel Lead",     "Leads",  { 6, 0.01f, 0.30f, 0.8f, 0.25f, 9000.0f, 0.2f, 0.0f, 0, 0.06f, 2.0f, 3.0f, 0.4f, 0.0f, 0.72f, 3.0f, 0.25f } },
        { "Digital Keys",   "Keys",   { 6, 0.002f, 0.60f, 0.2f, 0.40f, 10000.0f, 0.1f, 0.0f, 0, 0.06f, 2.0f, 3.0f, 0.4f, 0.0f, 0.9f, 0.0f, 0.0f } },
    };
    return v;
}

// DAHDSR envelope with curve shapes (used for volume, pitch and filter)
struct EnvParams
{
    bool on = true;
    float delay = 0, attack = 0.001f, hold = 0, decay = 0.3f, sustain = 1.0f, release = 0.05f;   // seconds / level 0..1
    float amount = 1.0f;          // volume: depth 0..1   pitch: semitones (-48..48)   filter: octaves (-8..8)
    float attackCurve = 0, decayCurve = 0, releaseCurve = 0;   // -1 (fast) .. 0 (linear) .. +1 (slow)
    bool operator== (const EnvParams& o) const
    {
        return on == o.on && delay == o.delay && attack == o.attack && hold == o.hold && decay == o.decay && sustain == o.sustain && release == o.release
            && amount == o.amount && attackCurve == o.attackCurve && decayCurve == o.decayCurve && releaseCurve == o.releaseCurve;
    }
    void write (XmlElement& e) const
    {
        e.setAttribute ("on", on); e.setAttribute ("dl", delay); e.setAttribute ("a", attack); e.setAttribute ("h", hold); e.setAttribute ("d", decay);
        e.setAttribute ("s", sustain); e.setAttribute ("r", release); e.setAttribute ("amt", amount);
        e.setAttribute ("ac", attackCurve); e.setAttribute ("dc", decayCurve); e.setAttribute ("rc", releaseCurve);
    }
    void read (const XmlElement& e)
    {
        on = e.getBoolAttribute ("on", on); delay = (float) e.getDoubleAttribute ("dl", delay); attack = (float) e.getDoubleAttribute ("a", attack);
        hold = (float) e.getDoubleAttribute ("h", hold); decay = (float) e.getDoubleAttribute ("d", decay); sustain = (float) e.getDoubleAttribute ("s", sustain);
        release = (float) e.getDoubleAttribute ("r", release); amount = (float) e.getDoubleAttribute ("amt", amount);
        attackCurve = (float) e.getDoubleAttribute ("ac", attackCurve); decayCurve = (float) e.getDoubleAttribute ("dc", decayCurve); releaseCurve = (float) e.getDoubleAttribute ("rc", releaseCurve);
    }
};

struct LfoParams
{
    enum Wave { Sine = 0, Triangle, Square, Saw, Random };
    enum Dest { ToPitch = 0, ToFilter, ToVolume, ToPan };
    bool on = false;
    int wave = Sine;
    float rate = 4.0f;            // Hz when not synced
    int sync = 0;                 // 0 = free, otherwise an index into lfoDivisions()
    float amount = 0.25f;         // pitch: semitones/12 (1 = an octave)  filter: octaves/4  volume / pan: 0..1
    float delay = 0, fade = 0;    // seconds before it starts / to fade in
    int dest = ToPitch;
    bool retrigger = true;
    void write (XmlElement& e) const
    {
        e.setAttribute ("on", on); e.setAttribute ("w", wave); e.setAttribute ("rate", rate); e.setAttribute ("sync", sync); e.setAttribute ("amt", amount);
        e.setAttribute ("dl", delay); e.setAttribute ("fade", fade); e.setAttribute ("dest", dest); e.setAttribute ("rt", retrigger);
    }
    void read (const XmlElement& e)
    {
        on = e.getBoolAttribute ("on", on); wave = jlimit (0, 4, e.getIntAttribute ("w", wave)); rate = (float) e.getDoubleAttribute ("rate", rate);
        sync = e.getIntAttribute ("sync", sync); amount = (float) e.getDoubleAttribute ("amt", amount); delay = (float) e.getDoubleAttribute ("dl", delay);
        fade = (float) e.getDoubleAttribute ("fade", fade); dest = jlimit (0, 3, e.getIntAttribute ("dest", dest)); retrigger = e.getBoolAttribute ("rt", retrigger);
    }
};
// tempo-synced LFO lengths in beats
inline const std::vector<std::pair<String, double>>& lfoDivisions()
{
    static const std::vector<std::pair<String, double>> d {
        { "Free", 0 }, { "4 bars", 16 }, { "2 bars", 8 }, { "1 bar", 4 }, { "1/2", 2 }, { "1/4", 1 }, { "1/8", 0.5 }, { "1/16", 0.25 }, { "1/32", 0.125 },
        { "1/4 T", 2.0 / 3.0 }, { "1/8 T", 1.0 / 3.0 }, { "1/16 T", 1.0 / 6.0 }, { "1/4 D", 1.5 }, { "1/8 D", 0.75 }, { "1/16 D", 0.375 } };
    return d;
}

// the Zone Sampler (808s, one-shots, loops). Everything here changes the sound - nothing is cosmetic.
struct SamplerParams
{
    // kept from 2.1 (attack/release are the volume envelope's)
    float pitch = 0;              // semitones
    bool reverse = false;
    bool oneShot = true;          // play to the end, ignore note-off
    // tuning / level
    float fine = 0;               // cents
    float gainDb = 0;
    float width = 1.0f;           // 0 = mono, 1 = as recorded, 2 = extra wide
    bool invert = false, swapLR = false;
    // region + looping (fractions of the sample)
    float start = 0, end = 1;
    enum LoopMode { NoLoop = 0, LoopForward, LoopPingPong };
    int loop = NoLoop;
    float loopStart = 0, loopEnd = 1;
    float crossfade = 0;          // 0..0.5 of the loop length
    bool declick = true;          // tiny fades so starts/ends/cuts never click
    // voices
    enum VoiceMode { Poly = 0, Mono, Legato };
    int voiceMode = Poly;
    float glide = 0;              // seconds (mono / legato)
    int maxVoices = 16;
    bool cutItself = false;       // a new note cuts the previous one (classic 808)
    int chokeGroup = 0;           // 0 = none; channels in the same group cut each other (open/closed hats)
    float chokeFade = 0.004f;
    // response
    float velToVolume = 1.0f, velToFilter = 0, velToPitch = 0;   // 0..1, 0..1, semitones
    float bendRange = 2;          // semitones
    float keyTrack = 0;           // filter follows the note: 0..1
    // filter
    enum FilterType { FilterOff = 0, LowPass, HighPass, BandPass };
    int filterType = FilterOff;
    float cutoff = 18000, resonance = 0.1f;
    EnvParams volEnv, pitchEnv, filterEnv;
    LfoParams lfo;

    SamplerParams()
    {
        // like FL Studio: with the volume envelope OFF a sound plays to its end (one-shot);
        // switching it ON makes the note length matter (note-off starts the release)
        volEnv.on = false; volEnv.decay = 0.3f; volEnv.sustain = 1.0f;
        pitchEnv.on = false; pitchEnv.attack = 0; pitchEnv.decay = 0.08f; pitchEnv.sustain = 0; pitchEnv.release = 0.05f; pitchEnv.amount = 12;
        filterEnv.on = false; filterEnv.attack = 0.002f; filterEnv.decay = 0.25f; filterEnv.sustain = 0.3f; filterEnv.release = 0.2f; filterEnv.amount = 3;
    }
    // legacy names
    float& attackRef() { return volEnv.attack; }
    float& releaseRef() { return volEnv.release; }

    void write (XmlElement& parent) const
    {
        auto* e = parent.createNewChildElement ("Sampler");
        e->setAttribute ("v", 3);
        e->setAttribute ("fine", fine); e->setAttribute ("gain", gainDb); e->setAttribute ("width", width); e->setAttribute ("inv", invert); e->setAttribute ("swap", swapLR);
        e->setAttribute ("st", start); e->setAttribute ("en", end); e->setAttribute ("loop", loop); e->setAttribute ("ls", loopStart); e->setAttribute ("le", loopEnd);
        e->setAttribute ("xf", crossfade); e->setAttribute ("dc", declick);
        e->setAttribute ("vm", voiceMode); e->setAttribute ("gl", glide); e->setAttribute ("mv", maxVoices); e->setAttribute ("cut", cutItself);
        e->setAttribute ("choke", chokeGroup); e->setAttribute ("cf", chokeFade);
        e->setAttribute ("vvol", velToVolume); e->setAttribute ("vflt", velToFilter); e->setAttribute ("vpit", velToPitch);
        e->setAttribute ("bend", bendRange); e->setAttribute ("kt", keyTrack);
        e->setAttribute ("ft", filterType); e->setAttribute ("fc", cutoff); e->setAttribute ("fr", resonance);
        volEnv.write (*e->createNewChildElement ("VolEnv")); pitchEnv.write (*e->createNewChildElement ("PitchEnv"));
        filterEnv.write (*e->createNewChildElement ("FilterEnv")); lfo.write (*e->createNewChildElement ("Lfo"));
    }
    void read (const XmlElement& parent)
    {
        auto* e = parent.getChildByName ("Sampler");
        if (e == nullptr) return;
        fine = (float) e->getDoubleAttribute ("fine"); gainDb = (float) e->getDoubleAttribute ("gain"); width = (float) e->getDoubleAttribute ("width", 1);
        invert = e->getBoolAttribute ("inv"); swapLR = e->getBoolAttribute ("swap");
        start = jlimit (0.0f, 1.0f, (float) e->getDoubleAttribute ("st")); end = jlimit (0.0f, 1.0f, (float) e->getDoubleAttribute ("en", 1));
        loop = jlimit (0, 2, e->getIntAttribute ("loop")); loopStart = jlimit (0.0f, 1.0f, (float) e->getDoubleAttribute ("ls"));
        loopEnd = jlimit (0.0f, 1.0f, (float) e->getDoubleAttribute ("le", 1)); crossfade = jlimit (0.0f, 0.5f, (float) e->getDoubleAttribute ("xf"));
        declick = e->getBoolAttribute ("dc", true);
        voiceMode = jlimit (0, 2, e->getIntAttribute ("vm")); glide = (float) e->getDoubleAttribute ("gl"); maxVoices = jlimit (1, 64, e->getIntAttribute ("mv", 16));
        cutItself = e->getBoolAttribute ("cut"); chokeGroup = jlimit (0, 16, e->getIntAttribute ("choke")); chokeFade = (float) e->getDoubleAttribute ("cf", 0.004);
        velToVolume = (float) e->getDoubleAttribute ("vvol", 1); velToFilter = (float) e->getDoubleAttribute ("vflt"); velToPitch = (float) e->getDoubleAttribute ("vpit");
        bendRange = (float) e->getDoubleAttribute ("bend", 2); keyTrack = (float) e->getDoubleAttribute ("kt");
        filterType = jlimit (0, 3, e->getIntAttribute ("ft")); cutoff = (float) e->getDoubleAttribute ("fc", 18000); resonance = (float) e->getDoubleAttribute ("fr", 0.1);
        if (auto* x = e->getChildByName ("VolEnv")) volEnv.read (*x);
        if (auto* x = e->getChildByName ("PitchEnv")) pitchEnv.read (*x);
        if (auto* x = e->getChildByName ("FilterEnv")) filterEnv.read (*x);
        if (auto* x = e->getChildByName ("Lfo")) lfo.read (*x);
        // v3: one switch, as in FL Studio. Older files: ONE-SHOT decided note length and the envelope was always on
        if (e->getIntAttribute ("v", 2) >= 3) oneShot = ! volEnv.on;
        else volEnv.on = ! oneShot;
    }
    // volume envelope on = the note length matters (FL Studio behaviour); off = plays to the end
    void setFollowNoteLength (bool follow) { volEnv.on = follow; oneShot = ! follow; }
    // the 2.1 attributes on a channel element (still written, so older versions open new projects)
    void writeLegacy (XmlElement& e) const
    {
        e.setAttribute ("sa", volEnv.attack); e.setAttribute ("sr", volEnv.release); e.setAttribute ("sp", pitch);
        e.setAttribute ("srev", reverse); e.setAttribute ("sone", oneShot);
        write (e);
    }
    void readLegacy (const XmlElement& e)
    {
        *this = SamplerParams();
        volEnv.attack = (float) e.getDoubleAttribute ("sa", 0.001); volEnv.release = (float) e.getDoubleAttribute ("sr", 0.05);
        pitch = (float) e.getDoubleAttribute ("sp"); reverse = e.getBoolAttribute ("srev"); oneShot = e.getBoolAttribute ("sone", true);
        volEnv.on = ! oneShot;          // 2.1 files have no Sampler element: their ONE-SHOT flag decides
        read (e);
    }
};

// an extra sound stacked on a sampler channel (drum pads: kick + sub, clap + snare...)
struct SampleLayer
{
    String path;
    float gainDb = 0.0f, pitch = 0.0f, pan = 0.0f;
    bool operator== (const SampleLayer& o) const { return path == o.path && gainDb == o.gainDb && pitch == o.pitch && pan == o.pan; }
    static constexpr int kMax = 3;
    static void write (const std::vector<SampleLayer>& ls, XmlElement& e, std::function<void (XmlElement&, const SampleLayer&)> pathWriter = nullptr)
    {
        for (auto& l : ls)
        {
            auto* x = e.createNewChildElement ("Layer");
            if (pathWriter) pathWriter (*x, l); else x->setAttribute ("path", l.path);
            x->setAttribute ("g", l.gainDb); x->setAttribute ("p", l.pitch); x->setAttribute ("pn", l.pan);
        }
    }
    static std::vector<SampleLayer> read (const XmlElement& e)
    {
        std::vector<SampleLayer> out;
        for (auto* x : e.getChildWithTagNameIterator ("Layer"))
        {
            if ((int) out.size() >= kMax) break;
            SampleLayer l; l.path = x->getStringAttribute ("path");
            l.gainDb = (float) x->getDoubleAttribute ("g"); l.pitch = (float) x->getDoubleAttribute ("p"); l.pan = (float) x->getDoubleAttribute ("pn");
            out.push_back (l);
        }
        return out;
    }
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
    std::vector<SampleLayer> layers;   // extra sounds played together with samplePath
    float volume = 0.8f, pan = 0.0f;
    bool mute = false, solo = false;
    int mixerTrack = 1;            // 1..32
    int rootNote = 60;             // note used by the step sequencer
    Colour colour { 0xffd0142f };
    // InstType::Plugin: the loaded instrument (shared, so undo snapshots keep it alive) ...
    std::shared_ptr<AudioPluginInstance> plugin;
    // ... or, when it couldn't be loaded on this Mac, what it was (<PLUGIN> description + state) so it isn't lost
    String missingPlugin;
    String pluginError;            // why the plugin didn't start on this Mac (not saved)
    String pluginNote;             // what happened when its settings were restored (not saved)
    // the settings as originally saved, when they couldn't be applied here (e.g. saved with the AU, only the
    // VST3 is installed and can't take them). Saved with the project so they're never lost.
    String keptPlugin;
};

// a controller drawn over time inside a pattern (Piano Roll event lanes): mod wheel, pitch bend, expression, plugin parameter
struct CCLane
{
    enum Kind { ModWheel = 0, PitchBend, Expression, PluginParam, NumKinds };
    int channel = 0, kind = ModWheel, param = 0;
    std::vector<std::pair<double, float>> points;      // (step, value 0..1), sorted by step; pitch bend 0.5 = centre

    float valueAt (double pos) const
    {
        if (points.empty()) return neutral();
        if (pos <= points.front().first) return points.front().second;
        for (size_t i = 1; i < points.size(); ++i)
            if (pos < points[i].first)
            {
                const auto& a = points[i - 1]; const auto& b = points[i];
                return a.second + (b.second - a.second) * (float) ((pos - a.first) / jmax (1e-9, b.first - a.first));
            }
        return points.back().second;
    }
    float neutral() const { return kind == PitchBend ? 0.5f : (kind == Expression ? 1.0f : (kind == ModWheel ? 0.0f : 0.5f)); }
    bool same (int c, int k, int p) const { return channel == c && kind == k && (k != PluginParam || param == p); }
    // set a value at a step, replacing points within +-half a resolution
    void setAt (double pos, float v, double res = 0.25)
    {
        points.erase (std::remove_if (points.begin(), points.end(), [&] (const std::pair<double, float>& p) { return std::abs (p.first - pos) < res * 0.5; }), points.end());
        points.insert (std::lower_bound (points.begin(), points.end(), std::make_pair (pos, -1.0f)), { pos, jlimit (0.0f, 1.0f, v) });
    }
    void eraseRange (double a, double b) { points.erase (std::remove_if (points.begin(), points.end(), [&] (const std::pair<double, float>& p) { return p.first >= a && p.first <= b; }), points.end()); }
    bool operator== (const CCLane& o) const { return channel == o.channel && kind == o.kind && param == o.param && points == o.points; }

    // compact text, stored as an attribute so older versions simply ignore it
    static String encode (const std::vector<CCLane>& ls)
    {
        StringArray parts;
        for (auto& l : ls)
        {
            if (l.points.empty()) continue;
            String s; s << l.channel << "," << l.kind << "," << l.param << ":";
            for (auto& p : l.points) s << String (p.first, 4) << "/" << String (p.second, 4) << " ";
            parts.add (s.trimEnd());
        }
        return parts.joinIntoString ("|");
    }
    static std::vector<CCLane> decode (const String& text)
    {
        std::vector<CCLane> out;
        for (auto& part : StringArray::fromTokens (text, "|", {}))
        {
            const auto head = StringArray::fromTokens (part.upToFirstOccurrenceOf (":", false, false), ",", {});
            if (head.size() < 3) continue;
            CCLane l; l.channel = head[0].getIntValue(); l.kind = jlimit (0, NumKinds - 1, head[1].getIntValue()); l.param = head[2].getIntValue();
            for (auto& pt : StringArray::fromTokens (part.fromFirstOccurrenceOf (":", false, false), " ", {}))
                if (pt.contains ("/")) l.points.push_back ({ pt.upToFirstOccurrenceOf ("/", false, false).getDoubleValue(), jlimit (0.0f, 1.0f, pt.fromFirstOccurrenceOf ("/", false, false).getFloatValue()) });
            std::sort (l.points.begin(), l.points.end());
            if (! l.points.empty()) out.push_back (l);
        }
        return out;
    }
};

struct Pattern
{
    String name = "Pattern 1";
    int lengthSteps = kStepsPerBar;
    Colour colour { 0xffb3122b };
    std::vector<std::vector<Note>> notes;   // [channel] -> notes
    std::vector<CCLane> lanes;              // controller lanes drawn in the Piano Roll
    CCLane* lane (int channel, int kind, int param, bool create)
    {
        for (auto& l : lanes) if (l.same (channel, kind, param)) return &l;
        if (! create) return nullptr;
        CCLane l; l.channel = channel; l.kind = kind; l.param = param; lanes.push_back (l);
        return &lanes.back();
    }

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
    int insert = -1;         // mixer insert of this clip (-1 = its Playlist track's insert; FL routes every clip on its own)
    float gain = 1.0f;       // audio clip gain
    float pitch = 0;         // semitones (audio: resample)
    bool reverse = false;
    double fadeIn = 0, fadeOut = 0;   // seconds
    bool muted = false;
    String name;
    Colour colour { 0 };     // 0 = default
    int takeGroup = 0, take = 0;   // recorded takes: clips of one group are alternatives (comping); 0 = not a take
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
    std::array<float, 3> eqGain {}, eqFreq { 90.0f, 658.0f, 7176.0f };      // track EQ after the effects: low shelf, peak, high shelf (0 dB = off)
    bool mute = false, solo = false, invert = false;
    int route = 0;                              // 0 = master; -1 = nowhere
    std::array<Send, kMaxSends> sends {};       // level 0 = unused
    Colour colour { 0 };
    std::array<std::unique_ptr<AudioPluginInstance>, kSlotsPerTrack> slots;
    std::array<bool, kSlotsPerTrack> bypass {};
    // an effect that couldn't be loaded (not installed / didn't start / still loading): its saved <Plugin> element,
    // kept so saving the project never loses it, and why it isn't running
    std::array<String, kSlotsPerTrack> missingSlot;
    std::array<String, kSlotsPerTrack> slotError;
    std::array<String, kSlotsPerTrack> keptSlot;      // original settings that couldn't be applied here (kept, saved)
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
    String workspaceXml;           // the window layout this project was saved with (Zone Studios 3)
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
    struct Mix { String name; float volume, pan, width; bool mute, solo, invert; int route; std::array<Send, kMaxSends> sends; Colour colour; std::array<float, kSlotsPerTrack> slotMix; std::array<float, 3> eqGain, eqFreq; };
    std::vector<Mix> mixer;
    double bpm; int key, scale; float swing;
    std::map<int, String> keyLabels;
    std::vector<Project::Marker> markers;
    uint32 remoteEpoch = 0;     // live sessions: how many collaborator changes had arrived when this was taken

    static Snapshot take (const Project& p)
    {
        Snapshot s;
        s.channels = p.channels; s.patterns = p.patterns; s.clips = p.clips; s.assets = p.assets; s.tracks = p.tracks;
        for (auto& m : p.mixer) s.mixer.push_back ({ m->name, m->volume, m->pan, m->width, m->mute, m->solo, m->invert, m->route, m->sends, m->colour, m->slotMix, m->eqGain, m->eqFreq });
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
            m.route = s.route; m.sends = s.sends; m.colour = s.colour; m.invert = s.invert; m.slotMix = s.slotMix; m.eqGain = s.eqGain; m.eqFreq = s.eqFreq;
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
