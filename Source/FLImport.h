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
    if (w.isVST3()) vst3Ids (w.guid, d.uniqueId, d.deprecatedUid);
    return d;
}

// closest Zone effect for FL's built-in ones (empty = none)
inline String zoneEffectFor (const String& internalName)
{
    const auto n = internalName.toLowerCase();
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
    if (n.contains ("filter") || n.contains ("philter") || n.contains ("effector")) return "filter";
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
struct NoteRec { uint32 pos = 0, len = 0; int channel = 0, key = 60; float vel = 0.78f, pan = 0, fine = 0, modX = 0.5f, modY = 0; };
// FL channel envelope (event 218, five per channel: panning, volume, mod X, mod Y, pitch). Times are FL's raw 100..65536.
struct Envelope { bool valid = false, enabled = false; int32 predelay = 0, attack = 0, hold = 0, decay = 0, sustain = 128, release = 0, amount = 128, attackTension = 0, decayTension = 0, releaseTension = 0; };
struct Channel
{
    int iid = 0, type = 0, insert = 0; String name, sample; float vol = 0.78f, pan = 0; Plugin plugin;
    Envelope envs[5]; int envCount = 0;
    int cutSelf = 0, cutBy = 0;       // FL "cut" groups: equal and non-zero = cuts itself
};
struct Pattern { int iid = 0; String name; Colour colour; bool hasColour = false; std::vector<NoteRec> notes; };
struct Item { uint32 pos = 0, len = 0; int pattern = -1, channel = -1, track = 0; float startMs = -1, endMs = -1; bool muted = false; };
struct Slot { int index = 0; Plugin plugin; bool enabled = true; float mix = 1.0f; };
struct Insert
{
    int index = 0; String name; Colour colour; bool hasColour = false;
    std::vector<int> routes;
    float vol = 1.0f, pan = 0.0f; bool hasLevels = false;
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
            case 132: if (ctx == InChannel && ch) { ch->cutSelf = (int) (e.value & 0xffff); ch->cutBy = (int) ((e.value >> 16) & 0xffff); } break;
            case 219:
                if (ctx == InChannel && ch && n >= 8) { ch->pan = jlimit (-1.0f, 1.0f, ((float) u32 (d) - 6400.0f) / 6400.0f); ch->vol = jlimit (0.0f, 1.0f, (float) u32 (d + 4) / 12800.0f); }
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
                    nr.pos = u32 (r); nr.channel = (int) u16 (r + 6); nr.len = u32 (r + 8); nr.key = (int) u16 (r + 12);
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
                    if (idx > base) it.pattern = idx - base;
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

inline Resolved resolve (AppState& st, const Plugin& p)
{
    Resolved r;
    r.label = p.shownName();
    if (p.isWrapper())
    {
        auto w = parseWrapper (p.data);
        auto want = describe (w, p.displayName);
        PluginDescription found;
        if (! st.findPlugin (want, found))
        {
            r.desc = want;
            return r;
        }
        r.desc = found; r.ok = true;
        if (found.name.isNotEmpty()) r.label = found.name;
        r.settingsLost = ! convertState (w, found, r.state);      // VST2 / CLAP, or a different format on this Mac
        return r;
    }
    const auto id = zoneEffectFor (p.internalName);
    if (id.isNotEmpty()) { r.desc = zoneFXDescription (id); r.ok = r.desc.name.isNotEmpty(); r.isZone = true; }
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
        if (withLevels && in.hasLevels) { mt.volume = jlimit (0.0f, 1.25f, in.vol); mt.pan = in.pan; }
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
        if (r.isZone) rep.replaced.addIfNotAlreadyThere (where + s.plugin.internalName + "  ->  " + r.desc.name);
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
    if (c.cutSelf > 0 && c.cutSelf == c.cutBy) sp.cutItself = true;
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
            if (st.findPlugin (want, found))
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
    std::map<int, int> chanIndex, assetIndex, patIndex, assetInsert;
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
            n.velocity = jmax (0.02f, nr.vel); n.pan = nr.pan; n.fine = nr.fine; n.modX = nr.modX; n.modY = nr.modY;
            zp.forChannel (it->second).push_back (n);
            end = jmax (end, n.start + n.length);
        }
        zp.lengthSteps = jlimit (kStepsPerBar, kStepsPerBar * 64, (int) std::ceil (jmax (1.0, end) / kStepsPerBar) * kStepsPerBar);
        patIndex[iid] = (int) patterns.size();
        patterns.push_back (std::move (zp));
    }
    if (patterns.empty()) patterns.push_back ({});
    // a pattern clip's playlist length decides how much of the pattern plays; keep patterns at least that long
    for (auto& it : fp.items)
        if (it.pattern >= 0) { auto pi = patIndex.find (it.pattern); if (pi != patIndex.end()) { auto& zp = patterns[(size_t) pi->second]; zp.lengthSteps = jmax (zp.lengthSteps, jmin (kStepsPerBar * 64, (int) std::ceil (it.len / tps / kStepsPerBar) * kStepsPerBar)); } }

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
            c.kind = Clip::PatternClip; c.pattern = pi->second;
        }
        else
        {
            auto ai = assetIndex.find (it.channel);
            if (ai == assetIndex.end()) { ++dropped; continue; }        // sampler channels placed straight in the playlist
            c.kind = Clip::AudioClip; c.asset = ai->second; c.name = assets[(size_t) ai->second]->name;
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
        // use the insert most of the track's audio clips used (tracks with no audio go to the Master)
        for (int t = 0; t < kNumPlaylistTracks; ++t)
        {
            std::map<int, int> votes;
            for (auto& c : clips) if (c.track == t && c.kind == Clip::AudioClip) ++votes[assetInsert[c.asset]];
            int best = 0, bestN = 0;
            for (auto& [ins, nv] : votes) if (nv > bestN) { best = ins; bestN = nv; }
            p.tracks[(size_t) t].insert = best;
            if (votes.size() > 1) rep.notes.addIfNotAlreadyThere ("Some playlist tracks mixed audio clips from different FL inserts - each track now plays through the insert most of its clips used.");
        }
        for (auto& in : fp.inserts)
        {
            if (! isPositiveAndBelow (in.index, kNumMixerTracks)) continue;
            auto& mt = *p.mixer[(size_t) in.index];
            if (! in.routes.empty() && in.index > 0)
            {
                mt.route = isPositiveAndBelow (in.routes[0], kNumMixerTracks) && in.routes[0] != in.index ? in.routes[0] : 0;
                for (size_t k = 1; k < in.routes.size() && k - 1 < (size_t) kMaxSends; ++k)
                    if (isPositiveAndBelow (in.routes[k], kNumMixerTracks) && in.routes[k] != in.index) mt.sends[k - 1] = { in.routes[k], 0.8f, false };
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
    if (r.isZone) rep.replaced.add (p.internalName + "  ->  " + r.desc.name);
    return true;
}

} // namespace fl
} // namespace zs
