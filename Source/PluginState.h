// Zone Studios - plugin settings: putting a saved state back into the right plugin, the right way.
//
// Rules (they are what keeps a Serum 2 patch exactly as it was saved):
//  * a state is only ever handed to the SAME plugin format it came from (an Audio Unit's settings given to the
//    VST3 version makes most plugins fall back to their init patch);
//  * when the project was saved with the Audio Unit but only the VST3 is installed, plugins that keep VST3-style
//    "Processor State" / "Controller State" inside their AU settings (Serum 2 and other VST3-based plugins) are
//    converted exactly; anything else opens with its defaults and the original settings are KEPT in the project
//    so nothing is lost;
//  * the preset name is stored next to the state so the load report can say what came back.
#pragma once
#include "Model.h"

namespace zs::pstate
{

// ---------------------------------------------------------------------------------------------- tiny binary plist reader
// Enough of Apple's bplist00 format to read an Audio Unit's settings on any platform: dictionaries, strings, data,
// integers. Everything is bounds-checked; anything unexpected just returns "not found".
struct BPlist
{
    const uint8* d = nullptr; size_t n = 0;
    int offSize = 0, refSize = 0; uint64 numObjects = 0, top = 0, tableOff = 0;
    bool ok = false;

    explicit BPlist (const MemoryBlock& mb) : d (static_cast<const uint8*> (mb.getData())), n (mb.getSize())
    {
        if (n < 40 || std::memcmp (d, "bplist00", 8) != 0) return;
        const uint8* t = d + n - 32;
        offSize = t[6]; refSize = t[7];
        numObjects = be (t + 8, 8); top = be (t + 16, 8); tableOff = be (t + 24, 8);
        ok = offSize >= 1 && offSize <= 8 && refSize >= 1 && refSize <= 8 && tableOff < n && tableOff + numObjects * (uint64) offSize <= n - 32 && top < numObjects;
    }
    static uint64 be (const uint8* p, int bytes) { uint64 v = 0; for (int i = 0; i < bytes; ++i) v = (v << 8) | p[i]; return v; }
    size_t objectOffset (uint64 ref) const { return ref < numObjects ? (size_t) be (d + tableOff + ref * (uint64) offSize, offSize) : n; }
    // length that follows a marker byte (0xF = an int object follows)
    bool lengthAt (size_t& p, uint8 marker, uint64& len) const
    {
        len = marker & 0x0f;
        if (len != 0x0f) return true;
        if (p >= n || (d[p] & 0xf0) != 0x10) return false;
        const int bytes = 1 << (d[p] & 0x0f);
        if (bytes > 8 || p + 1 + (size_t) bytes > n) return false;
        len = be (d + p + 1, bytes); p += 1 + (size_t) bytes;
        return true;
    }
    // the value of key in the top-level dictionary: type 'd' data, 's' string, 'i' int
    bool get (const String& key, MemoryBlock* data, String* str) const
    {
        if (! ok) return false;
        size_t p = objectOffset (top);
        if (p >= n || (d[p] & 0xf0) != 0xd0) return false;
        const uint8 m = d[p++]; uint64 count = 0;
        if (! lengthAt (p, m, count) || p + count * 2 * (uint64) refSize > n) return false;
        for (uint64 i = 0; i < count; ++i)
        {
            String k;
            if (! readString (objectOffset (be (d + p + i * (uint64) refSize, refSize)), k) || k != key) continue;
            const size_t v = objectOffset (be (d + p + (count + i) * (uint64) refSize, refSize));
            if (v >= n) return false;
            if (data != nullptr && (d[v] & 0xf0) == 0x40)
            {
                size_t q = v + 1; uint64 len = 0;
                if (! lengthAt (q, d[v], len) || q + len > n) return false;
                data->replaceAll (d + q, (size_t) len); return true;
            }
            if (str != nullptr) return readString (v, *str);
            return false;
        }
        return false;
    }
    bool readString (size_t v, String& out) const
    {
        if (v >= n) return false;
        const uint8 type = d[v] & 0xf0;
        size_t q = v + 1; uint64 len = 0;
        if (! lengthAt (q, d[v], len)) return false;
        if (type == 0x50 && q + len <= n) { out = String (CharPointer_ASCII ((const char*) d + q), (size_t) len); return true; }   // ASCII
        if (type == 0x60 && q + len * 2 <= n)                                                                                       // UTF-16 BE
        {
            String s; for (uint64 i = 0; i < len; ++i) s << (juce_wchar) ((d[q + i * 2] << 8) | d[q + i * 2 + 1]);
            out = s; return true;
        }
        return false;
    }
};

inline bool isAU (const PluginDescription& d)   { return d.pluginFormatName == "AudioUnit"; }
inline bool isVST3 (const PluginDescription& d) { return d.pluginFormatName == "VST3"; }

// the preset name an Audio Unit stored in its settings ("pluck - yuki"); empty when it isn't known
inline String auPresetName (const MemoryBlock& auState)
{
    String s; BPlist (auState).get ("name", nullptr, &s);
    return s;
}

// JUCE's VST3 state: <VST3PluginState><IComponent>base64</IComponent><IEditController>...</IEditController>
inline void makeJuceVst3State (const MemoryBlock& component, const MemoryBlock& controller, MemoryBlock& out)
{
    XmlElement state ("VST3PluginState");
    state.createNewChildElement ("IComponent")->addTextElement (component.toBase64Encoding());
    if (controller.getSize() > 0) state.createNewChildElement ("IEditController")->addTextElement (controller.toBase64Encoding());
    out.reset();
    AudioProcessor::copyXmlToBinary (state, out);
}

// Audio Unit settings -> the same plugin's VST3 settings, for plugins whose AU keeps the VST3 states inside
// (Serum 2 and other plugins built on the VST3 SDK's AU wrapper). False = this plugin can't be converted.
inline bool auToVst3 (const MemoryBlock& auState, MemoryBlock& out)
{
    BPlist pl (auState);
    MemoryBlock comp, ctrl;
    if (! pl.get ("Processor State", &comp, nullptr) || comp.getSize() == 0) return false;
    pl.get ("Controller State", &ctrl, nullptr);
    makeJuceVst3State (comp, ctrl, out);
    return true;
}

enum class Applied { Exact, Converted, Defaults, Nothing };
struct Result { Applied how = Applied::Nothing; String note; };

// put saved settings into a freshly created (and prepared) plugin, following the rules at the top of this file
inline Result apply (AudioPluginInstance& inst, const PluginDescription& saved, const PluginDescription& loaded, const MemoryBlock& state)
{
    Result r;
    if (state.getSize() == 0) { r.how = Applied::Nothing; return r; }
    const bool sameFormat = saved.pluginFormatName.isEmpty() || saved.pluginFormatName == loaded.pluginFormatName;
    if (sameFormat)
    {
        inst.setStateInformation (state.getData(), (int) state.getSize());
        r.how = Applied::Exact;
        return r;
    }
    MemoryBlock converted;
    if (isAU (saved) && isVST3 (loaded) && auToVst3 (state, converted))
    {
        inst.setStateInformation (converted.getData(), (int) converted.getSize());
        r.how = Applied::Converted;
        r.note = "saved as the Audio Unit, opened as VST3 - its sound was carried over";
        return r;
    }
    r.how = Applied::Defaults;
    r.note = "saved as " + (isAU (saved) ? String ("the Audio Unit") : saved.pluginFormatName) + " but only " + loaded.pluginFormatName
           + " is installed here, so it opened with its default sound. The original settings are kept in the project.";
    return r;
}

// the name of the sound / preset a plugin is on right now, as well as we can tell
inline String presetName (AudioPluginInstance& p)
{
    PluginDescription d; p.fillInPluginDescription (d);
    if (isAU (d)) { MemoryBlock mb; p.getStateInformation (mb); if (auto n = auPresetName (mb); n.isNotEmpty()) return n; }
    if (p.getNumPrograms() > 0)
    {
        const auto n = p.getProgramName (p.getCurrentProgram()).trim();
        if (n.isNotEmpty() && ! n.equalsIgnoreCase ("default")) return n;
    }
    return {};
}

} // namespace zs::pstate
