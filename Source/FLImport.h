// Zone Studios - import from FL Studio: projects (.flp), mixer-insert presets and plugin presets (.fst).
//
// FL files are a stream of "events": [id] then 1 byte (id 0-63), 2 bytes (64-127), 4 bytes (128-191),
// or a 7-bit varint length + data (192-255). FL 25+ also stores event 0xAC as [1 byte][varint length][data].
// What comes across:
//   project: tempo, title/artist/genre/notes, channels (samplers, AU/VST3 instruments with their settings),
//            patterns + notes, the playlist (pattern clips, audio clips, track names), mixer inserts
//            (names, volume, pan, routing, effects with their settings, bypass, wet/dry)
//   presets: whole mixer-insert presets (effect chains), plugin presets (VST3 settings carried over exactly)
// FL's own built-in plugins (Fruity ..., Sytrus, FL Keys...) only exist inside FL Studio: they're replaced by the
// closest Zone Studios equivalent and listed in the import report.
#pragma once
#include "AppState.h"
#include "PluginState.h"
#include "Presets.h"

namespace zs
{
namespace fl
{

// ================================================================================================ events
struct Event
{
    uint8 id = 0;
    uint32 value = 0;
    MemoryBlock data;
    bool hasData = false;
};

struct File_
{
    int format = 0, ppq = 96;
    String version;           // "26.1.7.5421"
    int major = 0;
    std::vector<Event> events;
};

// text up to the first 0 byte (FL pads strings with zeros)
inline String cString (const char* d, size_t maxLen)
{
    size_t n = 0; while (n < maxLen && d[n] != 0) ++n;
    return String::fromUTF8 (d, (int) n).trim();
}
inline String utf16String (const char* d, size_t bytes)
{
    String out;
    for (size_t i = 0; i + 1 < bytes; i += 2)
    {
        const juce_wchar c = (juce_wchar) ((uint8) d[i] | ((uint8) d[i + 1] << 8));
        if (c == 0) break;
        if (c >= 0xd800 && c < 0xdc00 && i + 3 < bytes)       // surrogate pair (emoji etc.)
        {
            const juce_wchar lo = (juce_wchar) ((uint8) d[i + 2] | ((uint8) d[i + 3] << 8));
            if (lo >= 0xdc00 && lo < 0xe000) { out += (juce_wchar) (0x10000 + ((c - 0xd800) << 10) + (lo - 0xdc00)); i += 2; continue; }
        }
        out += c;
    }
    return out.trim();
}

inline bool readVarint (const uint8* d, size_t size, size_t& p, size_t& out)
{
    out = 0;
    for (int shift = 0; shift < 35; shift += 7)
    {
        if (p >= size) return false;
        const uint8 b = d[p++];
        out |= (size_t) (b & 0x7f) << shift;
        if ((b & 0x80) == 0) return true;
    }
    return false;
}

// acMode: 0 = FL 25+ ([byte][varint][data]), 1 = plain varint, 2 = old fixed DWORD
inline bool parseEvents (const uint8* d, size_t size, int acMode, std::vector<Event>& out)
{
    out.clear();
    size_t p = 0;
    while (p < size)
    {
        Event e; e.id = d[p++];
        if (e.id == 0xAC && acMode != 2)
        {
            if (acMode == 0) { if (p >= size) return false; ++p; }
            size_t n = 0;
            if (! readVarint (d, size, p, n) || n > size - p) return false;
            e.data.append (d + p, n); e.hasData = true; p += n;
        }
        else if (e.id < 64)  { if (p + 1 > size) return false; e.value = d[p]; p += 1; }
        else if (e.id < 128) { if (p + 2 > size) return false; e.value = (uint32) d[p] | ((uint32) d[p + 1] << 8); p += 2; }
        else if (e.id < 192) { if (p + 4 > size) return false; e.value = (uint32) d[p] | ((uint32) d[p + 1] << 8) | ((uint32) d[p + 2] << 16) | ((uint32) d[p + 3] << 24); p += 4; }
        else
        {
            size_t n = 0;
            if (! readVarint (d, size, p, n) || n > size - p) return false;
            e.data.append (d + p, n); e.hasData = true; p += n;
        }
        out.push_back (std::move (e));
        if (out.size() > 5000000) return false;
    }
    return p == size;
}

inline bool parse (const MemoryBlock& mb, File_& f, String& error)
{
    const auto* d = static_cast<const uint8*> (mb.getData());
    const size_t size = mb.getSize();
    auto u32 = [&] (size_t o) { return (uint32) d[o] | ((uint32) d[o + 1] << 8) | ((uint32) d[o + 2] << 16) | ((uint32) d[o + 3] << 24); };
    if (size < 22 || std::memcmp (d, "FLhd", 4) != 0) { error = "That isn't an FL Studio file."; return false; }
    const uint32 hlen = u32 (4);
    if (hlen < 6 || 8 + (size_t) hlen + 8 > size) { error = "The FL Studio file is damaged (bad header)."; return false; }
    f.format = (int) (int16) (d[8] | (d[9] << 8));
    f.ppq = d[12] | (d[13] << 8);
    if (f.ppq <= 0 || f.ppq > 7680) f.ppq = 96;
    size_t p = 8 + hlen;
    if (std::memcmp (d + p, "FLdt", 4) != 0) { error = "The FL Studio file is damaged (no data)."; return false; }
    const size_t dlen = jmin ((size_t) u32 (p + 4), size - (p + 8));
    const uint8* ev = d + p + 8;
    // version comes first (event 199) and decides how event 0xAC is stored
    if (dlen > 2 && ev[0] == 199)
    {
        size_t q = 1, n = 0;
        if (readVarint (ev, dlen, q, n) && n <= dlen - q) f.version = cString ((const char*) ev + q, n);
    }
    f.major = f.version.upToFirstOccurrenceOf (".", false, false).getIntValue();
    const int order[3][3] = { { 0, 1, 2 }, { 2, 1, 0 }, { 1, 0, 2 } };
    const int* tryModes = f.major >= 25 ? order[0] : (f.major > 0 ? order[1] : order[2]);
    for (int k = 0; k < 3; ++k)
        if (parseEvents (ev, dlen, tryModes[k], f.events)) return true;
    error = "This FL Studio file uses a layout Zone Studios can't read yet (FL " + f.version + ").";
    return false;
}

inline String text (const Event& e, const File_& f)
{
    if (! e.hasData || e.data.getSize() == 0) return {};
    const auto* d = static_cast<const char*> (e.data.getData());
    const int n = (int) e.data.getSize();
    if (f.major >= 11 && n >= 2 && n % 2 == 0) return utf16String (d, (size_t) n);
    return cString (d, (size_t) n);
}

// ================================================================================================ plugins
struct Wrapper
{
    int type = -1;                 // 0 = VST2, 7/8 = VST3 (effect/instrument), 9/10 = AU, 11 = CLAP
    String name, vendor, path;
    MemoryBlock guid, state;
    bool valid = false;
    bool isVST3() const { return type == 7 || type == 8 || path.endsWithIgnoreCase (".vst3"); }
    bool isAU() const   { return type == 9 || type == 10 || path.endsWithIgnoreCase (".component"); }
    String formatName() const
    {
        if (isVST3()) return "VST3";
        if (isAU()) return "AudioUnit";
        if (type == 11 || path.endsWithIgnoreCase (".clap")) return "CLAP";
        return "VST";
    }
};

// "Fruity Wrapper" data: u32 kind, then records {u32 id, u64 size, data}
inline Wrapper parseWrapper (const MemoryBlock& mb)
{
    Wrapper w;
    const auto* d = static_cast<const uint8*> (mb.getData());
    const size_t n = mb.getSize();
    if (n < 4) return w;
    size_t p = 4;
    while (p + 12 <= n)
    {
        uint32 id = 0; uint64 sz = 0;
        std::memcpy (&id, d + p, 4); std::memcpy (&sz, d + p + 4, 8);
        p += 12;
        if (sz > n - p) break;
        const auto* rd = d + p;
        auto str = [&] { return cString ((const char*) rd, (size_t) sz); };
        switch (id)
        {
            case 50: if (sz >= 4) { int32 t; std::memcpy (&t, rd, 4); w.type = t; } break;
            case 52: w.guid.replaceAll (rd, (size_t) sz); break;
            case 53: w.state.replaceAll (rd, (size_t) sz); w.valid = true; break;
            case 54: w.name = str(); break;
            case 55: w.path = str(); break;
            case 56: w.vendor = str(); break;
            default: break;
        }
        p += (size_t) sz;
    }
    w.valid = w.valid || w.name.isNotEmpty();
    return w;
}

// FL's VST3 settings: [u32][u32][u64 headerLen][header] then chunks {u32 id, u64 size, data}: 3 = processor, 2 = controller
// -> JUCE's VST3 state (what AudioPluginInstance::setStateInformation expects)
inline bool vst3StateToJuce (const MemoryBlock& fl, MemoryBlock& out)
{
    const auto* d = static_cast<const uint8*> (fl.getData());
    const size_t n = fl.getSize();
    if (n < 16) return false;
    uint64 hl = 0; std::memcpy (&hl, d + 8, 8);
    if (hl > n - 16) return false;
    size_t p = 16 + (size_t) hl;
    MemoryBlock comp, ctrl;
    while (p + 12 <= n)
    {
        uint32 id = 0; uint64 sz = 0;
        std::memcpy (&id, d + p, 4); std::memcpy (&sz, d + p + 4, 8);
        p += 12;
        if (sz > n - p) return false;
        if (id == 3) comp.replaceAll (d + p, (size_t) sz);
        if (id == 2) ctrl.replaceAll (d + p, (size_t) sz);
        p += (size_t) sz;
    }
    if (comp.getSize() == 0) return false;
    XmlElement state ("VST3PluginState");
    state.createNewChildElement ("IComponent")->addTextElement (comp.toBase64Encoding());
    if (ctrl.getSize() > 0) state.createNewChildElement ("IEditController")->addTextElement (ctrl.toBase64Encoding());
    AudioProcessor::copyXmlToBinary (state, out);
    return true;
}

// FL's Audio Unit settings: [u32 0][u32 size][u32 0] + the binary plist the AU itself saved = exactly what JUCE stores
inline bool auStateToJuce (const MemoryBlock& fl, MemoryBlock& out)
{
    const auto* d = static_cast<const uint8*> (fl.getData());
    const size_t n = fl.getSize();
    for (size_t off : { (size_t) 12, (size_t) 8, (size_t) 0 })
        if (n > off + 8 && std::memcmp (d + off, "bplist", 6) == 0)
        {
            size_t len = n - off;
            if (off >= 8) { uint32 l; std::memcpy (&l, d + 4, 4); if (l > 0 && l <= n - off) len = l; }
            out.replaceAll (d + off, len);
            return true;
        }
    return false;
}
// the settings in the form the plugin found on this Mac takes (false = different formats: start from defaults)
inline bool convertState (const Wrapper& w, const PluginDescription& target, MemoryBlock& out)
{
    out.reset();
    if (w.isVST3() && target.pluginFormatName == "VST3") return vst3StateToJuce (w.state, out);
    if (w.isAU() && target.pluginFormatName == "AudioUnit") return auStateToJuce (w.state, out);
    // saved with the AU in FL, only the VST3 here: exact for plugins that keep VST3 states in their AU (Serum 2...)
    if (w.isAU() && target.pluginFormatName == "VST3") { MemoryBlock au; return auStateToJuce (w.state, au) && pstate::auToVst3 (au, out); }
    // VST2 / CLAP in FL, VST3 here. Only for plugins checked with the real plugin: they keep the same block of settings in every format.
    if (target.pluginFormatName == "VST3" && (w.formatName() == "VST" || w.formatName() == "CLAP"))
    {
        const auto* d = static_cast<const uint8*> (w.state.getData());
        size_t n = w.state.getSize(), skip = 4;
        if (w.formatName() == "VST")
        {
            if (n <= 21 || d[4] != 0x0d) return false;                  // no chunk: only a list of knob values
            skip = 21; n = jmin (n, skip + (size_t) ByteOrder::littleEndianInt (d + 9));
        }
        if (n <= skip + 8) return false;
        MemoryBlock comp;
        auto starts = [&] (const char* magic) { return std::memcmp (d + skip, magic, std::strlen (magic)) == 0; };
        if (((target.name == "Pro-Q 3" || target.name == "Pro-Q 4") && starts ("FFBS")) || (target.name == "ShaperBox 3" && starts ("#zip#"))) comp.append (d + skip, n - skip);
        else if (target.name == "Fresh Air" && w.formatName() == "VST")
        {
            uint8 head[8]; std::memset (head, 0, 8); head[0] = 1;
            const auto len = (uint32) (n - skip); for (int i = 0; i < 4; ++i) head[4 + i] = (uint8) (len >> (8 * i));
            comp.append (head, 8); comp.append (d + skip, n - skip);
        }
        else return false;
        XmlElement state ("VST3PluginState");
        state.createNewChildElement ("IComponent")->addTextElement (comp.toBase64Encoding());
        AudioProcessor::copyXmlToBinary (state, out);
        return true;
    }
    return false;
}

// the same hashes JUCE uses for VST3 ids, so Waves / shell plugins are found by their class id
inline void vst3Ids (const MemoryBlock& tuid, int& uniqueId, int& deprecatedUid)
{
    uniqueId = deprecatedUid = 0;
    if (tuid.getSize() != 16) return;
    const auto* b = static_cast<const uint8*> (tuid.getData());
    uint32 dep = 0;
    for (int i = 0; i < 16; ++i) dep = dep * 31 + (uint32) (int32) (int8) b[i];      // TUID is char[16] (signed on Mac)
    uint32 uni = 0;
    for (int i = 0; i < 4; ++i) uni = uni * 31 + (((uint32) b[i * 4] << 24) | ((uint32) b[i * 4 + 1] << 16) | ((uint32) b[i * 4 + 2] << 8) | (uint32) b[i * 4 + 3]);
    uniqueId = (int) uni; deprecatedUid = (int) dep;
}

inline PluginDescription describe (const Wrapper& w, const String& displayName)
{
    PluginDescription d;
    d.name = w.name.isNotEmpty() ? w.name : displayName;
    d.manufacturerName = w.vendor;
    d.pluginFormatName = w.formatName();
    d.fileOrIdentifier = w.path;
    if (w.isVST3() && w.guid.getSize() == 16)
    {
        // FL stores the id the Windows way round (first 4, 2 and 2 bytes reversed)
        auto id = w.guid; auto* b = static_cast<uint8*> (id.getData());
        std::swap (b[0], b[3]); std::swap (b[1], b[2]); std::swap (b[4], b[5]); std::swap (b[6], b[7]);
        vst3Ids (id, d.uniqueId, d.deprecatedUid);
    }
    return d;
}

// closest Zone effect for FL's built-in ones (empty = none)
inline String zoneEffectFor (const String& internalName)
{
    const auto n = internalName.toLowerCase();
    if (n.contains ("parametric eq 2")) return "eq7";
    if (n == "fruity compressor") return "comp2";
    if (n == "soundgoodizer" || n == "maximus") return "max";
    if (n == "fruity delay 2") return "delay2";
    if (n == "fruity stereo enhancer") return "stereo";
    if (n.contains ("parametric eq") || n.contains ("fruity eq") || n == "fruity 7 band equalizer") return "eq";
    if (n.contains ("multiband")) return "multicomp";
    if (n.contains ("limiter") || n.contains ("maximus") || n.contains ("soundgoodizer")) return "limiter";
    if (n.contains ("compressor") || n.contains ("transient")) return "comp";
    if (n.contains ("convolver")) return "convolver";
    if (n.contains ("reverb") || n.contains ("reeverb")) return "verb";
    if (n.contains ("delay")) return "delay";
    if (n.contains ("chorus") || n.contains ("flang")) return "chorus";
    if (n.contains ("phaser")) return "phaser";
    if (n.contains ("stereo") || n.contains ("spreader")) return "spreader";
    if (n.contains ("soft clipper") || n.contains ("clipper")) return "softclip";
    if (n.contains ("dist") || n.contains ("waveshaper") || n.contains ("overdrive") || n.contains ("squeeze") || n.contains ("bit") || n.contains ("hardcore")) return "venom";
    if (n.contains ("philter") || n.contains ("effector")) return {};      // many filters and shapes in one: a plain low-pass in its place muffles the track, so it is left out and reported
    if (n.contains ("filter")) return "filter";
    if (n.contains ("pan")) return "autopan";
    if (n.contains ("pitch shift") || n.contains ("pitcher") || n.contains ("newtone") || n.contains ("vocodex")) return "pitchshift";
    if (n.contains ("gross beat") || n.contains ("gate")) return "coiltime";
    if (n.contains ("spectroman") || n.contains ("wave candy")) return "spectrum";
    return {};
}
// closest Zone synth preset for FL's built-in instruments
inline int zoneSynthFor (const String& name)
{
    const auto n = name.toLowerCase();
    String cat = "Plucks";
    if (n.contains ("key") || n.contains ("piano") || n.contains ("rhodes") || n.contains ("ep")) cat = "Keys";
    else if (n.contains ("bass") || n.contains ("808") || n.contains ("sub")) cat = "Bass";
    else if (n.contains ("pad") || n.contains ("string") || n.contains ("choir")) cat = "Pads";
    else if (n.contains ("lead") || n.contains ("saw")) cat = "Leads";
    for (int i = 0; i < (int) synthPresets().size(); ++i) if (String (synthPresets()[(size_t) i].category) == cat) return i;
    return 0;
}

struct Plugin
{
    String internalName, displayName;
    MemoryBlock data;
    bool present() const { return internalName.isNotEmpty() || data.getSize() > 0; }
    bool isWrapper() const { return internalName.isEmpty() || internalName == "Fruity Wrapper"; }
    String shownName() const
    {
        if (isWrapper())
        {
            auto w = parseWrapper (data);
            if (w.name.isNotEmpty() && ! w.name.startsWithIgnoreCase ("WaveShell")) return w.name;
            if (displayName.isNotEmpty() && displayName != "Fruity Wrapper") return displayName;
            // Waves: the plugin's short name is inside its id ("...SDrSdeesser ")
            String id; const auto* g = static_cast<const char*> (w.guid.getData());
            for (size_t i = 8; i < w.guid.getSize(); ++i) if (g[i] >= 32 && g[i] < 127) id << g[i];
            id = id.trim();
            if (id.isNotEmpty()) return (w.vendor.isNotEmpty() ? w.vendor + " " : String()) + id;
            return w.vendor.isNotEmpty() ? w.vendor + " plugin" : String ("a plugin");
        }
        return displayName.isNotEmpty() ? displayName : internalName;
    }
};

// ================================================================================================ model
struct NoteRec { uint32 pos = 0, len = 0; int channel = 0, key = 60; float vel = 0.78f, pan = 0, fine = 0, modX = 0.5f, modY = 0; bool slide = false; };
// FL channel envelope (event 218, five per channel: panning, volume, mod X, mod Y, pitch). Times are FL's raw 100..65536.
struct Envelope { bool valid = false, enabled = false; int32 predelay = 0, attack = 0, hold = 0, decay = 0, sustain = 128, release = 0, amount = 128, attackTension = 0, decayTension = 0, releaseTension = 0; };
struct Channel
{
    int iid = 0, type = 0, insert = 0; String name, sample; float vol = 0.78f, pan = 0; Plugin plugin;
    Envelope envs[5]; int envCount = 0;
    int rootNote = 60, pitchCents = 0;   // FL leaves the root out of the file when it is C5 (60)
    int cutSelf = 0, cutBy = 0;       // FL "cut" groups: equal and non-zero = cuts itself
};
struct Pattern { int iid = 0; String name; Colour colour; bool hasColour = false; std::vector<NoteRec> notes; };
struct Item { uint32 pos = 0, len = 0; int pattern = -1, channel = -1, track = 0; float startMs = -1, endMs = -1; int startTicks = 0; bool muted = false; };
struct Slot { int index = 0; Plugin plugin; bool enabled = true; float mix = 1.0f; };
struct Insert
{
    int index = 0; String name; Colour colour; bool hasColour = false;
    std::vector<int> routes;
    float vol = 1.0f, pan = 0.0f, width = 1.0f; bool hasLevels = false;
    std::array<float, 3> eqGain {}, eqFreq { 90.0f, 658.0f, 7176.0f };      // the 3-band EQ built into every FL insert
    std::vector<Slot> slots;
};
struct Project
{
    int format = 0, ppq = 96, major = 0; String version;
    double bpm = 0; String title, author, genre, comments;
    std::vector<Channel> channels;
    std::map<int, Pattern> patterns;
    std::vector<Item> items;
    std::vector<Insert> inserts;
    std::map<int, String> trackNames;
    Plugin loosePlugin;         // a plugin preset (.fst) holds just this
};

inline Insert& insertAt (Project& p, int index)
{
    for (auto& i : p.inserts) if (i.index == index) return i;
    p.inserts.push_back ({}); p.inserts.back().index = index;
    return p.inserts.back();
}

inline bool read (const MemoryBlock& mb, Project& out, String& error)
{
    File_ f;
    if (! parse (mb, f, error)) return false;
    out = {};
    out.format = f.format; out.ppq = f.ppq; out.version = f.version; out.major = f.major;
    enum Ctx { None, InChannel, InMixer } ctx = None;
    Channel* ch = nullptr;
    int pattern = -1, insertIdx = 0;
    bool sawInsertStart = false;
    Plugin pending;
    String pendingInsertName; Colour pendingInsertColour; bool pendingHasColour = false;
    bool firstPlaylist = true;
    int lastTrack = -1;
    double tempoCoarse = 0, tempoFine = 0;

    auto u16 = [] (const uint8* d) { return (uint32) d[0] | ((uint32) d[1] << 8); };
    auto u32 = [] (const uint8* d) { return (uint32) d[0] | ((uint32) d[1] << 8) | ((uint32) d[2] << 16) | ((uint32) d[3] << 24); };

    for (auto& e : f.events)
    {
        const auto* d = static_cast<const uint8*> (e.data.getData());
        const size_t n = e.data.getSize();
        switch (e.id)
        {
            // ---- project
            case 156: out.bpm = e.value / 1000.0; break;
            case 66:  tempoCoarse = e.value; break;
            case 93:  tempoFine = (int16) e.value; break;
            case 194: out.title = text (e, f); break;
            case 195: out.comments = text (e, f); break;
            case 206: out.genre = text (e, f); break;
            case 207: out.author = text (e, f); break;

            // ---- channels
            case 64:
                out.channels.push_back ({}); ch = &out.channels.back(); ch->iid = (int) e.value; ctx = InChannel; pending = {};
                break;
            case 21: if (ctx == InChannel && ch) ch->type = (int) e.value; break;
            case 104: if (ctx == InChannel && ch) ch->insert = (int) e.value; break;
            case 196: if (ctx == InChannel && ch) ch->sample = text (e, f); break;
            case 218:
                if (ctx == InChannel && ch && n >= 36 && ch->envCount < 5)
                {
                    auto& en = ch->envs[ch->envCount++];
                    auto i32 = [&] (int off) { return (size_t) off + 4 <= (size_t) n ? (int32) u32 (d + off) : 0; };
                    en.valid = true; en.enabled = i32 (4) != 0;
                    en.predelay = i32 (8); en.attack = i32 (12); en.hold = i32 (16); en.decay = i32 (20); en.sustain = i32 (24); en.release = i32 (28); en.amount = i32 (32);
                    en.attackTension = i32 (56); en.decayTension = i32 (60); en.releaseTension = i32 (64);
                }
                break;
            case 135: if (ctx == InChannel && ch) ch->rootNote = jlimit (0, 127, (int) e.value); break;
            case 132: if (ctx == InChannel && ch) { ch->cutSelf = (int) (e.value & 0xffff); ch->cutBy = (int) ((e.value >> 16) & 0xffff); } break;
            case 219:
                if (ctx == InChannel && ch && n >= 8) { ch->pan = jlimit (-1.0f, 1.0f, ((float) u32 (d) - 6400.0f) / 6400.0f); ch->vol = jlimit (0.0f, 1.0f, (float) u32 (d + 4) / 12800.0f); if (n >= 12) ch->pitchCents = jlimit (-4800, 4800, (int) (int32) u32 (d + 8)); }
                break;

            // ---- plugin events (channel generator, or an effect waiting for its slot number)
            case 201: if (ctx == InChannel && ch) ch->plugin.internalName = text (e, f); else pending.internalName = text (e, f); break;
            case 203:
                if (ctx == InChannel && ch) { ch->name = text (e, f); ch->plugin.displayName = ch->name; }
                else pending.displayName = text (e, f);
                break;
            case 213: if (ctx == InChannel && ch) ch->plugin.data = e.data; else pending.data = e.data; break;

            // ---- patterns
            case 65: pattern = (int) e.value; if (ctx == InChannel) ctx = None; out.patterns[pattern].iid = pattern; break;
            case 193: if (pattern >= 0) out.patterns[pattern].name = text (e, f); break;
            case 150: if (pattern >= 0) { out.patterns[pattern].colour = Colour ((uint8) (e.value & 0xff), (uint8) ((e.value >> 8) & 0xff), (uint8) ((e.value >> 16) & 0xff)); out.patterns[pattern].hasColour = true; } break;
            case 224:
                if (pattern < 0) break;            // FL 26 writes a small header before the first pattern
                for (size_t k = 0; k + 24 <= n; k += 24)
                {
                    const auto* r = d + k;
                    NoteRec nr;
                    nr.pos = u32 (r); nr.slide = (u16 (r + 4) & 8) != 0; nr.channel = (int) u16 (r + 6); nr.len = u32 (r + 8); nr.key = (int) u16 (r + 12);
                    nr.pan = jlimit (-1.0f, 1.0f, ((float) r[20] - 64.0f) / 64.0f);
                    nr.vel = jlimit (0.0f, 1.0f, (float) r[21] / 128.0f);
                    nr.fine = jlimit (-100.0f, 100.0f, (float) r[16] - 120.0f);         // 120 = centre, 1 unit = 1 cent
                    nr.modX = jlimit (0.0f, 1.0f, (float) r[22] / 255.0f);
                    nr.modY = jlimit (0.0f, 1.0f, (float) r[23] / 255.0f);
                    if (r[22] == 128 || r[22] == 0) nr.modX = 0.5f;                        // FL's default / unused
                    if (r[23] == 128 || r[23] == 0) nr.modY = 0.0f;
                    out.patterns[pattern].notes.push_back (nr);
                }
                break;

            // ---- arrangement / playlist
            case 99: ctx = None; break;
            case 233:
            {
                if (! firstPlaylist) break;        // only the first arrangement
                firstPlaylist = false;
                int rs = f.major >= 26 ? 88 : (f.major >= 24 ? 80 : (f.major >= 21 ? 60 : 32));
                for (int alt : { rs, 88, 80, 60, 32 }) if (n % (size_t) alt == 0) { rs = alt; break; }
                if (n % (size_t) rs != 0) break;
                for (size_t k = 0; k + (size_t) rs <= n; k += (size_t) rs)
                {
                    const auto* r = d + k;
                    Item it;
                    it.pos = u32 (r);
                    const int base = (int) u16 (r + 4), idx = (int) u16 (r + 6);
                    it.len = u32 (r + 8);
                    it.track = jlimit (0, 499, 499 - (int) u16 (r + 12));
                    const uint32 flags = u16 (r + 18);
                    it.muted = (flags & 0x2000) != 0;
                    if (idx > base)
                    {
                        it.pattern = idx - base;
                        const auto off = (int32) u32 (r + 24);      // where in the pattern the clip starts (-1 = the beginning)
                        if (off > 0 && off < (1 << 24)) it.startTicks = off;
                    }
                    else
                    {
                        it.channel = idx;
                        float a, b; std::memcpy (&a, r + 24, 4); std::memcpy (&b, r + 28, 4);
                        if (std::isfinite (a)) it.startMs = a;
                        if (std::isfinite (b)) it.endMs = b;
                    }
                    if (it.len > 0) out.items.push_back (it);
                }
                break;
            }
            case 238: if (n >= 4) lastTrack = (int) u32 (d) - 1; break;
            case 239: if (lastTrack >= 0) out.trackNames[lastTrack] = text (e, f); break;

            // ---- mixer
            case 204: pendingInsertName = text (e, f); break;
            case 149: if (ctx != InChannel) { pendingInsertColour = Colour ((uint8) (e.value & 0xff), (uint8) ((e.value >> 8) & 0xff), (uint8) ((e.value >> 16) & 0xff)); pendingHasColour = true; } break;
            case 236:
            {
                if (ctx == InChannel) ctx = None;
                if (sawInsertStart) ++insertIdx;
                sawInsertStart = true;
                auto& ins = insertAt (out, insertIdx);
                if (pendingInsertName.isNotEmpty()) ins.name = pendingInsertName;
                if (pendingHasColour) { ins.colour = pendingInsertColour; ins.hasColour = true; }
                pendingInsertName = {}; pendingHasColour = false;
                ctx = InMixer;
                break;
            }
            case 98:
            {
                if (ctx == InChannel) ctx = None;
                auto& ins = insertAt (out, insertIdx);
                if (! sawInsertStart && ins.name.isEmpty()) ins.name = pendingInsertName;
                if (pending.present())
                {
                    Slot s; s.index = (int) e.value; s.plugin = pending;
                    ins.slots.push_back (std::move (s));
                }
                pending = {};
                break;
            }
            case 235:
            {
                auto& ins = insertAt (out, insertIdx);
                ins.routes.clear();
                for (size_t k = 0; k < n; ++k) if (d[k] != 0) ins.routes.push_back ((int) k);
                break;
            }
            case 147: if (ctx == InMixer) ctx = None; break;
            case 225:
            {
                // {u32, u8 id, u8, u16 where, i32 value}: where = insert << 6 | slot
                std::vector<std::array<int, 4>> recs;
                int maxIns = 0;
                for (size_t k = 0; k + 12 <= n; k += 12)
                {
                    const auto* r = d + k;
                    const int id = r[4]; const uint32 where = u16 (r + 6); int32 val; std::memcpy (&val, r + 8, 4);
                    recs.push_back ({ id, (int) ((where >> 6) & 0x7f), (int) (where & 0x3f), val });
                    maxIns = jmax (maxIns, (int) ((where >> 6) & 0x7f));
                }
                const bool single = out.inserts.size() <= 1 && out.channels.empty();
                const int offset = (! single && f.major >= 25) ? 64 : 0;
                for (auto& r : recs)
                {
                    const int ins = single ? (out.inserts.empty() ? 0 : out.inserts[0].index) : r[1] - offset;
                    if (ins < 0 || ins > 200) continue;
                    bool exists = false; for (auto& i : out.inserts) exists |= i.index == ins;
                    if (! exists) continue;
                    auto& in = insertAt (out, ins);
                    switch (r[0])
                    {
                        case 0: for (auto& s : in.slots) if (s.index == r[2]) s.enabled = r[3] != 0; break;
                        case 1: for (auto& s : in.slots) if (s.index == r[2]) s.mix = jlimit (0.0f, 1.0f, r[3] / 12800.0f); break;
                        case 192: { const float v = jlimit (0.0f, 2.0f, r[3] / 12800.0f); in.vol = v * v * v; in.hasLevels = true; break; }   // FL fader: 12800 = 0 dB
                        case 193: in.pan = jlimit (-1.0f, 1.0f, r[3] / 6400.0f); in.hasLevels = true; break;
                        case 194: in.width = jlimit (0.0f, 2.0f, 1.0f - r[3] / 64.0f); in.hasLevels = true; break;      // FL separation: -64 = widest, 64 = mono
                        case 208: case 209: case 210: in.eqGain[(size_t) (r[0] - 208)] = jlimit (-18.0f, 18.0f, r[3] / 100.0f); in.hasLevels = true; break;
                        case 216: case 217: case 218: in.eqFreq[(size_t) (r[0] - 216)] = (float) (20.0 * std::pow (1000.0, jlimit (0.0, 1.0, r[3] / 65536.0))); break;
                        default: break;
                    }
                }
                ignoreUnused (maxIns);
                break;
            }
            default: break;
        }
    }
    if (out.bpm <= 0 && tempoCoarse > 0) out.bpm = tempoCoarse + tempoFine / 1000.0;
    if (pending.present()) out.loosePlugin = pending;
    return true;
}

// ================================================================================================ into Zone Studios
struct Report
{
    StringArray replaced, missing, missingSamples, notes;
    String summary() const
    {
        String s;
        if (! notes.isEmpty()) s << notes.joinIntoString ("\n") << "\n\n";
        if (! missing.isEmpty()) s << "Not installed on this Mac (kept, but silent / bypassed):\n  " << missing.joinIntoString ("\n  ") << "\n\n";
        if (! replaced.isEmpty()) s << "FL Studio's built-in plugins only work inside FL - replaced with Zone Studios versions (default settings):\n  " << replaced.joinIntoString ("\n  ") << "\n\n";
        auto list = [] (const StringArray& a) { StringArray b; for (int i = 0; i < jmin (15, a.size()); ++i) b.add (a[i]); if (a.size() > 15) b.add ("... and " + String (a.size() - 15) + " more"); return b.joinIntoString ("\n  "); };
        if (! missingSamples.isEmpty()) s << "Sounds not found on this Mac (" << missingSamples.size() << "):\n  " << list (missingSamples) << "\n";
        return s.trim();
    }
};

// FL stores sample paths with variables (%ILSharedData%...) and as they were on the machine that saved them.
// This finds the file on this Mac: the path itself, the variables expanded, then the same file name next to the
// project / in its folders / in FL's data folders.
struct SampleFinder
{
    explicit SampleFinder (const juce::File& projectFile) : flp (projectFile) {}

    juce::File find (const String& raw)
    {
        if (raw.isEmpty()) return {};
        auto it = cache.find (raw);
        if (it != cache.end()) return it->second;
        return cache[raw] = locate (raw);
    }

private:
    static juce::File home() { return juce::File::getSpecialLocation (juce::File::userHomeDirectory); }
    static StringArray flDataRoots()
    {
        StringArray r;
        auto docs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        for (auto& d : { docs.getChildFile ("Image-Line/FL Studio"), docs.getChildFile ("Image-Line/Data/FL Studio"), docs.getChildFile ("Image-Line") })
            if (d.isDirectory()) r.add (d.getFullPathName());
        return r;
    }
    juce::File locate (const String& raw)
    {
        String p = raw.replaceCharacter ('\\', '/');
        if (juce::File::isAbsolutePath (p) && juce::File (p).existsAsFile()) return juce::File (p);
        // variables
        if (p.containsChar ('%'))
        {
            const String rest = p.fromLastOccurrenceOf ("%", false, false).trimCharactersAtStart ("/");
            for (auto& root : flDataRoots())
            {
                auto f = juce::File (root).getChildFile (rest);
                if (f.existsAsFile()) return f;
            }
            for (auto& app : juce::File ("/Applications").findChildFiles (juce::File::findDirectories, false, "FL Studio*.app"))
            {
                auto f = app.getChildFile ("Contents/Resources/FL").getChildFile (rest);
                if (f.existsAsFile()) return f;
            }
        }
        // same file name somewhere sensible
        const String name = p.fromLastOccurrenceOf ("/", false, false);
        if (name.isEmpty()) return {};
        buildIndex();
        auto hit = byName.find (name.toLowerCase());
        if (hit != byName.end()) return hit->second;
        return {};
    }
    void buildIndex()
    {
        if (indexed) return;
        indexed = true;
        Array<juce::File> roots;
        if (flp.getParentDirectory().isDirectory()) roots.add (flp.getParentDirectory());
        for (auto& r : flDataRoots()) roots.add (juce::File (r).getChildFile ("Projects").getChildFile (flp.getFileNameWithoutExtension()));
        for (auto& r : flDataRoots()) roots.add (juce::File (r).getChildFile ("Projects"));
        roots.add (home().getChildFile ("Downloads")); roots.add (home().getChildFile ("Desktop")); roots.add (juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        int seen = 0;
        for (auto& r : roots)
        {
            if (! r.isDirectory()) continue;
            for (const auto& e : RangedDirectoryIterator (r, true, "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg;*.WAV", juce::File::findFiles))
            {
                if (++seen > 80000) return;
                auto key = e.getFile().getFileName().toLowerCase();
                if (byName.find (key) == byName.end()) byName[key] = e.getFile();
            }
        }
    }
    juce::File flp;
    std::map<String, juce::File> cache, byName;
    bool indexed = false;
};

// what to load for one FL plugin: an exact AU/VST3 (with settings), a Zone stand-in, or nothing
struct Resolved { PluginDescription desc; MemoryBlock state; bool ok = false, isZone = false, settingsLost = false; String label; };

// FL's Parametric EQ 2 settings (little-endian int32: version, then 7 each of gain, frequency, width, type, slope) -> Zone EQ 7
inline bool eq2State (const MemoryBlock& data, MemoryBlock& out)
{
    if (data.getSize() < 4 + 5 * 7 * 4) return false;
    const auto* d = static_cast<const uint8*> (data.getData());
    auto at = [d] (int group, int i) { return (int) (int32) ByteOrder::littleEndianInt (d + 4 + (group * 7 + i) * 4); };
    for (int i = 0; i < 7; ++i)
        if (std::abs (at (0, i)) > 1800 || ! isPositiveAndNotGreaterThan (at (1, i), 65536) || ! isPositiveAndNotGreaterThan (at (2, i), 65536)
            || ! isPositiveAndNotGreaterThan (at (3, i), 7) || std::abs (at (4, i)) > 3) return false;      // a layout we don't know: don't guess
    ZoneEQ7 eq;
    for (int i = 0; i < 7; ++i)
    {
        auto& b = eq.bands[(size_t) i];
        const double bw = jmax (0.05, 4.0 * at (2, i) / 65536.0);      // shortcut: FL's width scale isn't documented, compare with an FL render when one exists
        *b.gain = (float) at (0, i) / 100.0f;
        *b.freq = (float) (20.0 * std::pow (1000.0, at (1, i) / 65536.0));
        *b.q = (float) jlimit (0.1, 12.0, std::sqrt (std::exp2 (bw)) / (std::exp2 (bw) - 1.0));
        *b.type = at (3, i);
        *b.slope = at (4, i) < 0 ? -at (4, i) : at (4, i) > 0 ? ZoneEQ7::Steep48 + at (4, i) : 0;
    }
    eq.getStateInformation (out);
    return true;
}

// FL's left / right offset knobs (-512..512 = up to 500 ms). Measured from a real export: 248 -> 13.70 ms, 182 -> 5.33 ms
inline float flOffsetMs (int raw) { return (float) ((raw < 0 ? -1.0 : 1.0) * 500.0 * (std::pow (1000.0, std::abs (raw) / 512.0) - 1.0) / 999.0); }

// FL's own effects whose saved numbers are known: settings -> the Zone effect that stands in (false = it keeps its defaults)
inline bool nativeState (const String& n, const MemoryBlock& data, MemoryBlock& out)
{
    if (n.contains ("parametric eq 2")) return eq2State (data, out);
    const auto* d = static_cast<const uint8*> (data.getData());
    const int count = (int) data.getSize() / 4;
    auto v = [d] (int i) { return (int) (int32) ByteOrder::littleEndianInt (d + i * 4); };
    auto in = [&v] (int i, int lo, int hi) { return v (i) >= lo && v (i) <= hi; };      // anything outside FL's own ranges = not the layout we know
    if (n == "fruity compressor")
    {
        // version, threshold, ratio, gain, attack (all in tenths), release ms, type
        if (count < 7 || ! in (1, -600, 0) || ! in (2, 4, 300) || ! in (3, -300, 300) || ! in (4, 0, 4000) || ! in (5, 1, 4000) || ! in (6, 0, 7)) return false;
        ZoneComp2 c; *c.thresh = (float) v (1) / 10.0f; *c.ratio = (float) v (2) / 10.0f; *c.gain = (float) v (3) / 10.0f; *c.attack = (float) v (4) / 10.0f; *c.release = (float) v (5); *c.knee = v (6) % 4;
        c.getStateInformation (out); return true;
    }
    if (n == "fruity reeverb 2")
    {
        // version, low cut, high cut, predelay, room, diffusion, decay (tenths of a second), ..., 11 dry, 12 early, 13 wet.
        // shortcut: fitted to one short room (1.1 s) measured in FL; long reverbs keep the defaults until one is measured
        if (count < 15 || ! in (6, 1, 20) || v (11) != 128 || ! in (13, 0, 128)) return false;
        ZoneVerb c; *c.size = 0.277f * (float) v (6) / 11.0f; *c.mix = 0.73f * (float) v (13) / 128.0f; c.getStateInformation (out); return true;
    }
    if (n == "fruity flangus")
    {
        // version, depth, speed, delay, spread, cross, dry, wet. Measured from an FL export of a vocal with it on: dry stays in front, one very slow
        // sweep (144 s, 0-3.6 ms) on the left, a little crossfeed. shortcut: speed isn't decoded; when the dry is down it stays the chorus it was
        if (count < 8 || ! in (1, 0, 1024) || ! in (6, 64, 128) || ! in (7, -128, 128) || ! in (5, -128, 128)) return false;
        ZoneFlange c; *c.period = 144.0f; *c.sweep = (float) v (1) / 512.0f * 3.6f; *c.dry = (float) v (6) / 128.0f; *c.wet = -0.3f * (float) v (7) / 128.0f; *c.cross = (float) v (5) / 512.0f; *c.right = 0.0f;
        c.getStateInformation (out); return true;
    }
    if (n == "soundgoodizer")
    {
        // version, which of the four sounds, amount. shortcut: fitted by measurement to real vocals exported from FL (sounds B and C);
        // A and D use C's settings until there is an FL export of them to measure
        if (count < 3 || ! in (1, 0, 3) || ! in (2, 0, 1000)) return false;
        struct Fit { float lowX, highX, ratio, attack, release, g[3], t[3], p[3]; };
        static const Fit fitB { 140.0f, 3680.3f, 1.2f, 5.42f, 75.1f, { -0.92f, 5.78f, 4.98f }, { 0, -4.88f, -7.54f }, { 6.7f, 1.96f, 1.79f } };
        static const Fit fitC { 268.4f, 3790.0f, 2.15f, 18.8f, 21.6f, { 12.98f, 11.64f, 16.51f }, { -3.3f, 0, -0.2f }, { 12.0f, 11.79f, 11.44f } };
        const auto& f = v (1) == 1 ? fitB : fitC;
        ZoneMax c; *c.lowX = f.lowX; *c.highX = f.highX; *c.ratio = f.ratio; *c.attack = f.attack; *c.release = f.release;
        for (size_t k = 0; k < 3; ++k) { *c.gain[k] = f.g[k]; *c.th[k] = f.t[k]; *c.post[k] = f.p[k]; }
        *c.mix = (float) v (2) / 1000.0f; c.getStateInformation (out); return true;
    }
    if (n == "maximus")
    {
        // the two crossovers, then each band's level before and after its compressor (1000 = 0 dB). The drawn curves aren't read.
        if (count < 37 || ! in (1, 0, 65536) || ! in (3, 0, 65536)) return false;
        ZoneMax c; *c.lowX = (float) (20.0 * std::pow (1000.0, v (1) / 65536.0)); *c.highX = (float) (20.0 * std::pow (1000.0, v (3) / 65536.0));
        for (int k = 0; k < 3; ++k)
        {
            if (! in (9 + 13 * k, 0, 8000) || ! in (10 + 13 * k, 0, 8000)) return false;
            *c.post[(size_t) k] = jlimit (-18.0f, 18.0f, Decibels::gainToDecibels ((float) v (9 + 13 * k) / 1000.0f * (float) v (10 + 13 * k) / 1000.0f));
        }
        c.getStateInformation (out); return true;
    }
    if (n == "fruity delay 2")
    {
        // input pan, input level, dry, feedback, time (48 per step), stereo offset, mode, cutoff
        if (count < 8 || ! in (0, -128, 128) || ! in (1, 0, 160) || ! in (2, 0, 160) || ! in (3, 0, 160) || ! in (4, 1, 48 * 64) || ! in (5, -512, 512) || ! in (6, 0, 2) || ! in (7, 0, 128)) return false;
        ZoneDelay2 c; *c.pan = (float) v (0) / 128.0f; *c.in = jmin (1.25f, (float) v (1) / 128.0f); *c.dry = jmin (1.25f, (float) v (2) / 128.0f); *c.fb = jmin (0.98f, (float) v (3) / 128.0f);
        *c.steps = jlimit (0.25f, 16.0f, (float) v (4) / 48.0f); *c.offs = flOffsetMs (v (5)); *c.mode = v (6); *c.cut = (float) (20.0 * std::pow (1000.0, v (7) / 128.0));
        c.getStateInformation (out); return true;
    }
    if (n == "fruity stereo enhancer")
    {
        // pan, level (256 = 100%), separation (96 = mono), delay (512 = 500 ms, minus = left), delay place, invert
        if (count < 6 || ! in (0, -128, 128) || ! in (1, 0, 320) || ! in (2, -96, 96) || ! in (3, -512, 512) || ! in (4, 0, 1) || ! in (5, 0, 2)) return false;
        ZoneStereo c; *c.pan = (float) v (0) / 128.0f; *c.level = jmin (1.25f, (float) v (1) / 256.0f); *c.width = 1.0f - (float) v (2) / 96.0f; *c.offset = flOffsetMs (v (3)); *c.place = v (4); *c.inv = v (5);
        c.getStateInformation (out); return true;
    }
    return false;
}

// FL sometimes puts the maker in front of the name ("FabFilter Pro-Q 3"), the plugin itself doesn't ("Pro-Q 3")
inline bool findInstalled (AppState& st, PluginDescription& want, PluginDescription& found)
{
    if (st.findPlugin (want, found)) return true;
    const auto maker = want.manufacturerName.trim();
    if (maker.isEmpty() || ! want.name.startsWithIgnoreCase (maker + " ")) return false;
    auto shorter = want; shorter.name = want.name.substring (maker.length() + 1).trim();
    if (! st.findPlugin (shorter, found)) return false;
    want = shorter; return true;
}

inline Resolved resolve (AppState& st, const Plugin& p)
{
    Resolved r;
    r.label = p.shownName();
    if (p.isWrapper())
    {
        auto w = parseWrapper (p.data);
        auto want = describe (w, p.displayName);
        PluginDescription found;
        if (! findInstalled (st, want, found))
        {
            r.desc = want;
            return r;
        }
        r.desc = found; r.ok = true;
        if (found.name.isNotEmpty()) r.label = found.name;
        r.settingsLost = ! convertState (w, found, r.state);      // VST2 / CLAP, or a different format on this Mac
        return r;
    }
    auto id = zoneEffectFor (p.internalName);
    if (p.internalName.equalsIgnoreCase ("Fruity Flangus")) { MemoryBlock fl; if (nativeState ("fruity flangus", p.data, fl)) id = "flange"; }
    if (id.isNotEmpty()) { r.desc = zoneFXDescription (id); r.ok = r.desc.name.isNotEmpty(); r.isZone = true; nativeState (p.internalName.toLowerCase(), p.data, r.state); }
    return r;
}

// replaces the effects on mixer track t with an FL insert's effects
inline void applyInsert (AppState& st, int t, const Insert& in, bool withLevels, Report& rep)
{
    if (! isPositiveAndBelow (t, kNumMixerTracks)) return;
    for (int s = 0; s < kSlotsPerTrack; ++s) if (st.project.mixer[(size_t) t]->slots[(size_t) s] != nullptr) st.putPlugin (t, s, nullptr);
    st.edit ([&] (zs::Project& p)
    {
        auto& mt = *p.mixer[(size_t) t];
        if (in.name.isNotEmpty()) mt.name = in.name;
        if (in.hasColour) mt.colour = in.colour;
        if (withLevels && in.hasLevels) { mt.volume = jlimit (0.0f, 2.0f, in.vol); mt.pan = in.pan; mt.width = in.width; mt.eqGain = in.eqGain; mt.eqFreq = in.eqFreq; }
        for (auto& m : mt.slotMix) m = 1.0f;
        for (auto& b : mt.bypass) b = false;
    });
    int next = 0;
    for (auto& s : in.slots)
    {
        const int slot = jlimit (0, kSlotsPerTrack - 1, isPositiveAndBelow (s.index, kSlotsPerTrack) ? s.index : next);
        next = slot + 1;
        if (s.index >= kSlotsPerTrack) rep.notes.addIfNotAlreadyThere ("Some inserts had more than " + String (kSlotsPerTrack) + " effects - the extra ones were left out.");
        auto r = resolve (st, s.plugin);
        const String where = (t == 0 ? String ("Master") : "Insert " + String (t)) + ": ";
        if (! r.ok)
        {
            if (s.plugin.isWrapper()) rep.missing.addIfNotAlreadyThere (where + r.label + (r.desc.manufacturerName.isNotEmpty() ? " (" + r.desc.manufacturerName + ")" : String()));
            else rep.replaced.addIfNotAlreadyThere (where + s.plugin.internalName + "  ->  (no equivalent, left out)");
            continue;
        }
        if (r.isZone && r.state.getSize() > 0) rep.notes.addIfNotAlreadyThere (where + s.plugin.internalName + " -> " + r.desc.name + ", with your settings" + (r.desc.name == "Zone EQ 7" ? String (" (band widths are approximate)") : String()) + ".");
        else if (r.isZone) rep.replaced.addIfNotAlreadyThere (where + s.plugin.internalName + "  ->  " + r.desc.name);
        else if (r.settingsLost) rep.notes.addIfNotAlreadyThere (r.label + ": loaded, but its settings were saved for a different plugin format, so it starts from its default sound.");
        const bool byp = ! s.enabled; const float mix = s.mix; auto state = r.state;
        st.project.mixer[(size_t) t]->slotMix[(size_t) slot] = mix;
        st.createPlugin (r.desc, [&st, t, slot, byp, state] (std::unique_ptr<AudioPluginInstance> inst, const String&)
        {
            if (inst == nullptr) return;
            if (state.getSize() > 0) inst->setStateInformation (state.getData(), (int) state.getSize());
            st.putPlugin (t, slot, std::move (inst));
            const ScopedLock sl (st.project.lock);
            st.project.mixer[(size_t) t]->bypass[(size_t) slot] = byp;
        });
    }
}

// FL envelope times are 100..65536 on a curved knob; this maps them onto seconds (close to FL's knob, not exact)
inline float envSeconds (int32 raw, float maxSeconds)
{
    const float x = jlimit (0.0f, 1.0f, (float) (raw - 100) / (65536.0f - 100.0f));
    return jmin (maxSeconds, 20.0f * x * x * x);          // FL's knob is strongly curved: a small turn is a few ms
}
// FL sampler settings that decide how a sound plays: the volume envelope (on = stops at note end) and cut itself
inline void applySamplerSettings (const Channel& c, SamplerParams& sp)
{
    const auto& v = c.envs[1];                                 // the volume envelope
    if (v.valid && v.enabled)
    {
        sp.setFollowNoteLength (true);
        sp.volEnv.delay = envSeconds (v.predelay, 2); sp.volEnv.attack = envSeconds (v.attack, 5);
        sp.volEnv.hold = envSeconds (v.hold, 10); sp.volEnv.decay = envSeconds (v.decay, 10);
        sp.volEnv.sustain = jlimit (0.0f, 1.0f, (float) v.sustain / 128.0f); sp.volEnv.release = jmax (0.003f, envSeconds (v.release, 10));
        sp.volEnv.attackCurve = jlimit (-1.0f, 1.0f, (float) v.attackTension / 128.0f);
        sp.volEnv.decayCurve = jlimit (-1.0f, 1.0f, (float) v.decayTension / 128.0f);
        sp.volEnv.releaseCurve = jlimit (-1.0f, 1.0f, (float) v.releaseTension / 128.0f);
    }
    else if (v.valid) sp.setFollowNoteLength (false);
    sp.cutItself = c.cutSelf > 0 && c.cutSelf == c.cutBy;      // FL's own setting, never guessed from the file name
    sp.pitch = (float) (c.pitchCents / 100); sp.fine = (float) (c.pitchCents % 100);
    if (c.cutBy > 0) sp.chokeGroup = jlimit (0, 16, c.cutBy);      // channels FL cuts together share a choke group
}

// one FL channel -> a Zone channel (instrument plugins are loaded afterwards by loadChannelPlugins)
inline bool makeChannel (AppState& st, const Channel& c, zs::Channel& out, Report& rep, SampleFinder* finder = nullptr)
{
    if (c.type == 0)
    {
        juce::File f = finder != nullptr ? finder->find (c.sample) : (juce::File::isAbsolutePath (c.sample) ? juce::File (c.sample) : juce::File());
        out = AppState::makeSampler (f);
        if (f == juce::File())
        {
            out.samplePath = c.sample;
            out.name = c.sample.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false);
        }
        if (c.name.isNotEmpty()) out.name = c.name;
        if (c.sample.isNotEmpty() && ! f.existsAsFile()) rep.missingSamples.addIfNotAlreadyThere (out.name + "  (" + c.sample + ")");
        out.rootNote = c.rootNote;      // makeSampler guesses 36 for "808" file names, which is 2 octaves off in an FL project
        applySamplerSettings (c, out.sampler);
    }
    else if (c.type == 2)
    {
        if (c.plugin.isWrapper())
        {
            auto w = parseWrapper (c.plugin.data);
            auto want = describe (w, c.name);
            PluginDescription found;
            MemoryBlock state;
            if (findInstalled (st, want, found))
            {
                const bool lost = ! convertState (w, found, state);
                if (lost) rep.notes.addIfNotAlreadyThere (found.name + ": loaded, but its settings were saved for a different plugin format, so it starts from its default sound.");
                out = AppState::makePluginChannel (found, state);
            }
            else
            {
                rep.missing.addIfNotAlreadyThere (want.name + (want.manufacturerName.isNotEmpty() ? " (" + want.manufacturerName + ")" : String()));
                out = AppState::makePluginChannel (want, {});
            }
            if (c.name.isNotEmpty()) out.name = c.name;
        }
        else
        {
            out = AppState::makeSynth (zoneSynthFor (c.plugin.internalName + " " + c.name));
            rep.replaced.addIfNotAlreadyThere ("Channel \"" + c.name + "\": " + c.plugin.internalName + "  ->  Zone synth \"" + synthPresets()[(size_t) zoneSynthFor (c.plugin.internalName + " " + c.name)].name + "\"");
            if (c.name.isNotEmpty()) out.name = c.name;
        }
    }
    else return false;
    out.volume = c.vol; out.pan = c.pan;
    out.mixerTrack = isPositiveAndBelow (c.insert, kNumMixerTracks) ? c.insert : 0;
    if (c.insert >= kNumMixerTracks) rep.notes.addIfNotAlreadyThere ("Channels routed to inserts above " + String (kNumMixerTracks - 1) + " now go to the Master.");
    return true;
}

// a whole .flp -> the open project (replaces it)
inline bool importProject (AppState& st, const juce::File& file, Report& rep, String& error)
{
    MemoryBlock mb;
    if (! file.loadFileAsData (mb)) { error = "Couldn't read the file."; return false; }
    Project fp;
    if (! read (mb, fp, error)) return false;
    if (fp.format != 0) { error = "That's an FL Studio preset, not a project - double-click it in the Browser or load it on a mixer track."; return false; }

    const double tps = fp.ppq / 4.0;                 // FL ticks per 16th step
    std::map<int, int> chanIndex, assetIndex, patIndex, assetInsert; std::map<int, float> assetGain;
    std::vector<zs::Channel> channels;
    std::vector<std::shared_ptr<AudioAsset>> assets;
    AudioFormatManager fm; fm.registerBasicFormats();
    SampleFinder finder (file);
    int automation = 0, layers = 0;
    for (auto& c : fp.channels)
    {
        if (c.type == 4)
        {
            auto asset = std::make_shared<AudioAsset>();
            asset->name = c.name.isNotEmpty() ? c.name : File (c.sample).getFileNameWithoutExtension();
            asset->file = finder.find (c.sample);
            if (std::unique_ptr<AudioFormatReader> r { asset->file.existsAsFile() ? fm.createReaderFor (asset->file) : nullptr })
            {
                if (r->lengthInSamples > 0 && r->lengthInSamples < (int64) 48000 * 60 * 30)
                {
                    asset->sampleRate = r->sampleRate;
                    asset->buffer.setSize (2, (int) r->lengthInSamples);
                    r->read (&asset->buffer, 0, (int) r->lengthInSamples, 0, true, true);
                }
            }
            else rep.missingSamples.addIfNotAlreadyThere (asset->name + (c.sample.isNotEmpty() ? "  (" + c.sample + ")" : String()));
            assetIndex[c.iid] = (int) assets.size();
            assetGain[(int) assets.size()] = c.vol;
            assetInsert[(int) assets.size()] = isPositiveAndBelow (c.insert, kNumMixerTracks) ? c.insert : 0;
            assets.push_back (asset);
            continue;
        }
        if (c.type == 5) { ++automation; continue; }
        if (c.type == 3) { ++layers; continue; }
        zs::Channel zc;
        if (makeChannel (st, c, zc, rep, &finder)) { chanIndex[c.iid] = (int) channels.size(); channels.push_back (std::move (zc)); }
    }
    if (automation > 0) rep.notes.add (String (automation) + " automation clip" + (automation > 1 ? "s" : "") + " weren't imported (FL automation works differently) - add them again with ADD > Automation clip.");
    if (layers > 0) rep.notes.add (String (layers) + " layer channel" + (layers > 1 ? "s" : "") + " were skipped (the sounds inside them were imported).");

    std::vector<zs::Pattern> patterns;
    for (auto& [iid, pt] : fp.patterns)
    {
        zs::Pattern zp;
        zp.name = pt.name.isNotEmpty() ? pt.name : "Pattern " + String (iid);
        if (pt.hasColour) zp.colour = pt.colour;
        double end = 0;
        for (auto& nr : pt.notes)
        {
            auto it = chanIndex.find (nr.channel);
            if (it == chanIndex.end()) continue;
            Note n; n.pitch = jlimit (0, 127, nr.key); n.start = nr.pos / tps; n.length = jmax (0.05, nr.len / tps);
            n.velocity = jmax (0.02f, nr.vel); n.pan = nr.pan; n.fine = nr.fine; n.modX = nr.modX; n.modY = nr.modY; n.slide = n.slideFull = nr.slide;
            zp.forChannel (it->second).push_back (n);
            end = jmax (end, n.start + n.length);
        }
        // a slide bends the note already playing, so at the same start the normal note has to come first
        for (auto& ns : zp.notes) std::stable_sort (ns.begin(), ns.end(), [] (const Note& a, const Note& b) { return a.start < b.start || (a.start == b.start && ! a.slide && b.slide); });
        zp.lengthSteps = jlimit (kStepsPerBar, kStepsPerBar * 64, (int) std::ceil (jmax (1.0, end) / kStepsPerBar) * kStepsPerBar);
        patIndex[iid] = (int) patterns.size();
        patterns.push_back (std::move (zp));
    }
    if (patterns.empty()) patterns.push_back ({});
    // a pattern clip's playlist length decides how much of the pattern plays; keep patterns at least that long
    for (auto& it : fp.items)
        if (it.pattern >= 0) { auto pi = patIndex.find (it.pattern); if (pi != patIndex.end()) { auto& zp = patterns[(size_t) pi->second]; zp.lengthSteps = jmax (zp.lengthSteps, jmin (kStepsPerBar * 64, (int) std::ceil ((it.startTicks + (double) it.len) / tps / kStepsPerBar) * kStepsPerBar)); } }

    std::vector<Clip> clips;
    int dropped = 0, highTracks = 0;
    for (auto& it : fp.items)
    {
        Clip c;
        c.start = it.pos / tps; c.length = it.len / tps; c.muted = it.muted;
        c.track = it.track;
        if (c.track >= kNumPlaylistTracks) { ++highTracks; c.track = kNumPlaylistTracks - 1; }
        if (it.pattern >= 0)
        {
            auto pi = patIndex.find (it.pattern);
            if (pi == patIndex.end()) { ++dropped; continue; }
            c.kind = Clip::PatternClip; c.pattern = pi->second; c.offsetSec = it.startTicks / tps;      // steps, for pattern clips
        }
        else
        {
            auto ai = assetIndex.find (it.channel);
            if (ai == assetIndex.end()) { ++dropped; continue; }        // sampler channels placed straight in the playlist
            c.kind = Clip::AudioClip; c.asset = ai->second; c.name = assets[(size_t) ai->second]->name; c.gain = assetGain[ai->second];
            if (it.startMs > 0) c.offsetSec = it.startMs / 1000.0;
        }
        clips.push_back (c);
    }
    if (highTracks > 0) rep.notes.add ("Clips on playlist tracks above " + String (kNumPlaylistTracks) + " were put on track " + String (kNumPlaylistTracks) + ".");
    if (dropped > 0) rep.notes.add (String (dropped) + " playlist clip" + (dropped > 1 ? "s" : "") + " pointed at things that couldn't be imported and were left out.");

    st.engine.stop();
    for (int t = 0; t < kNumMixerTracks; ++t)
        for (int s = 0; s < kSlotsPerTrack; ++s)
            if (st.project.mixer[(size_t) t]->slots[(size_t) s] != nullptr) st.putPlugin (t, s, nullptr);
    st.edit ([&] (zs::Project& p)
    {
        p.resetMixerAndTracks();
        p.channels = channels; p.patterns = patterns; p.clips = clips; p.assets = assets;
        p.keyLabels.clear(); p.markers.clear(); p.midiLinks.clear(); p.swing = 0;
        p.info = {};
        p.info.title = fp.title; p.info.author = fp.author; p.info.genre = fp.genre; p.info.notes = fp.comments;
        p.info.description = "Imported from FL Studio " + fp.version + " (" + file.getFileName() + ")";
        if (fp.bpm >= 20 && fp.bpm <= 999) p.bpm = fp.bpm;
        p.name = file.getFileNameWithoutExtension(); p.file = juce::File();
        for (auto& [t, n] : fp.trackNames) if (isPositiveAndBelow (t, kNumPlaylistTracks) && n.isNotEmpty()) p.tracks[(size_t) t].name = n;
        // in FL an audio clip plays through its own channel's insert; here a playlist track has one insert:
        // use the insert most of the track's audio clips used (tracks with no audio go to the Master), the others keep their own
        for (int t = 0; t < kNumPlaylistTracks; ++t)
        {
            std::map<int, int> votes;
            for (auto& c : clips) if (c.track == t && c.kind == Clip::AudioClip) ++votes[assetInsert[c.asset]];
            int best = 0, bestN = 0;
            for (auto& [ins, nv] : votes) if (nv > bestN) { best = ins; bestN = nv; }
            p.tracks[(size_t) t].insert = best;
            for (auto& c : p.clips) if (c.track == t && c.kind == Clip::AudioClip && assetInsert[c.asset] != best) c.insert = assetInsert[c.asset];
            if (votes.size() > 1) rep.notes.addIfNotAlreadyThere ("Some playlist tracks mix audio clips from different FL inserts: every clip plays through its own insert. Choosing a new insert for a playlist track moves all its clips there.");
        }
        for (auto& in : fp.inserts)
        {
            if (! isPositiveAndBelow (in.index, kNumMixerTracks)) continue;
            auto& mt = *p.mixer[(size_t) in.index];
            if (! in.routes.empty() && in.index > 0)
            {
                mt.route = isPositiveAndBelow (in.routes[0], kNumMixerTracks) && in.routes[0] != in.index ? in.routes[0] : 0;
                for (size_t k = 1; k < in.routes.size() && k - 1 < (size_t) kMaxSends; ++k)
                    if (isPositiveAndBelow (in.routes[k], kNumMixerTracks) && in.routes[k] != in.index) mt.sends[k - 1] = { in.routes[k], 1.0f, false };      // FL sends at 100% unless the project says otherwise
            }
        }
    }, true);
    int highInserts = 0;
    for (auto& in : fp.inserts)
    {
        if (! isPositiveAndBelow (in.index, kNumMixerTracks)) { if (! in.slots.empty()) ++highInserts; continue; }
        applyInsert (st, in.index, in, true, rep);
    }
    if (highInserts > 0) rep.notes.add ("Effects on mixer inserts above " + String (kNumMixerTracks - 1) + " were left out (" + String (highInserts) + " insert" + (highInserts > 1 ? "s" : "") + ").");
    st.clearHistory();
    st.engine.currentPattern = 0;
    st.selectedChannel = 0;
    st.dirty = true;
    rep.notes.insert (0, "Imported " + String ((int) channels.size()) + " channels, " + String ((int) fp.patterns.size()) + " patterns, " + String ((int) clips.size()) + " playlist clips"
                         + (assets.empty() ? String() : ", " + String ((int) assets.size()) + " audio clips") + (fp.bpm > 0 ? " at " + String (fp.bpm, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM" : String()) + ".");
    st.sendChangeMessage();
    return true;
}

// ---- presets (.fst)
// an FL plugin preset onto a loaded plugin (must be the same plugin)
inline bool loadPluginPreset (AudioPluginInstance& pl, const juce::File& file, String& error)
{
    MemoryBlock mb;
    if (! file.loadFileAsData (mb)) { error = "Couldn't read the preset."; return false; }
    Project fp;
    if (! read (mb, fp, error)) return false;
    Plugin p = fp.loosePlugin;
    if (! p.present()) for (auto& in : fp.inserts) if (in.slots.size() == 1) p = in.slots[0].plugin;
    if (! p.present() && fp.channels.size() == 1) p = fp.channels[0].plugin;
    if (! p.present()) { error = "That FL preset holds a whole mixer insert - right-click the mixer track (or double-click the preset in the Browser) to load it."; return false; }
    if (! p.isWrapper()) { error = p.internalName + " is an FL Studio built-in plugin - its presets only work inside FL."; return false; }
    auto w = parseWrapper (p.data);
    PluginDescription have; pl.fillInPluginDescription (have);
    if (w.name.isNotEmpty() && ! w.name.startsWithIgnoreCase ("WaveShell") && ! have.name.equalsIgnoreCase (w.name)) { error = "That preset is for " + w.name + ", not " + have.name + "."; return false; }
    MemoryBlock state;
    if (! convertState (w, have, state))
    { error = "That preset was saved for the " + w.formatName() + " version of " + w.name + " - load the " + w.formatName() + " version, or re-save the preset from the VST3 in FL."; return false; }
    pl.setStateInformation (state.getData(), (int) state.getSize());
    return true;
}

// what kind of FL preset a file is: 0x20 channel, 0x30-0x32 plugin, 0x40 mixer insert
inline int presetKind (const juce::File& file)
{
    juce::FileInputStream in (file);
    if (! in.openedOk() || in.getTotalLength() < 14) return -1;
    char magic[4]; in.read (magic, 4);
    if (std::memcmp (magic, "FLhd", 4) != 0) return -1;
    in.readInt();
    return in.readShort();
}

// a mixer-insert .fst onto mixer track t
inline bool loadInsertPreset (AppState& st, int t, const juce::File& file, Report& rep, String& error)
{
    MemoryBlock mb;
    if (! file.loadFileAsData (mb)) { error = "Couldn't read the preset."; return false; }
    Project fp;
    if (! read (mb, fp, error)) return false;
    if (fp.inserts.empty()) { error = "That FL preset has no mixer effects in it."; return false; }
    auto in = fp.inserts[0];
    if (in.name.isEmpty()) in.name = st.project.mixer[(size_t) t]->name;
    else in.name = st.project.mixer[(size_t) t]->name;        // keep the track's own name
    applyInsert (st, t, in, false, rep);
    return true;
}

// a channel / generator .fst -> a new channel; plugin effects -> into the first free slot of track t
inline bool loadPresetAsNew (AppState& st, int t, const juce::File& file, Report& rep, String& error, bool& addedChannel)
{
    addedChannel = false;
    MemoryBlock mb;
    if (! file.loadFileAsData (mb)) { error = "Couldn't read the preset."; return false; }
    Project fp;
    if (! read (mb, fp, error)) return false;
    if (! fp.channels.empty())
    {
        zs::Channel zc;
        if (! makeChannel (st, fp.channels[0], zc, rep)) { error = "That kind of FL channel can't be imported."; return false; }
        if (zc.name.isEmpty() || zc.name == "Kick") zc.name = file.getFileNameWithoutExtension();
        st.addChannel (zc); addedChannel = true;
        return true;
    }
    Plugin p = fp.loosePlugin;
    if (! p.present() && ! fp.inserts.empty() && ! fp.inserts[0].slots.empty() && fp.inserts[0].slots.size() == 1) p = fp.inserts[0].slots[0].plugin;
    if (! p.present())
    {
        if (! fp.inserts.empty()) return loadInsertPreset (st, t, file, rep, error);
        error = "Nothing in that FL preset could be imported."; return false;
    }
    auto r = resolve (st, p);
    if (! r.ok) { error = (p.isWrapper() ? r.label + " isn't installed on this Mac." : p.internalName + " is an FL Studio built-in plugin."); return false; }
    if (r.settingsLost) rep.notes.add (r.label + ": loaded, but the preset was saved for a different plugin format, so it starts from its default sound.");
    if (r.desc.isInstrument)
    {
        auto zc = AppState::makePluginChannel (r.desc, r.state);
        zc.name = file.getFileNameWithoutExtension();
        st.addChannel (zc); addedChannel = true;
        return true;
    }
    const int slot = st.firstEmptySlot (t);
    if (slot < 0) { error = "That mixer track is full - pick a track with a free effect slot."; return false; }
    auto state = r.state;
    st.createPlugin (r.desc, [&st, t, slot, state] (std::unique_ptr<AudioPluginInstance> inst, const String&)
    {
        if (inst == nullptr) return;
        if (state.getSize() > 0) inst->setStateInformation (state.getData(), (int) state.getSize());
        st.putPlugin (t, slot, std::move (inst));
    });
    if (r.isZone && r.state.getSize() > 0) rep.notes.add (p.internalName + " -> " + r.desc.name + ", with your settings" + (r.desc.name == "Zone EQ 7" ? String (" (band widths are approximate)") : String()) + ".");
    else if (r.isZone) rep.replaced.add (p.internalName + "  ->  " + r.desc.name);
    return true;
}

} // namespace fl
} // namespace zs
