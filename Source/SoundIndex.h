// Zone Studios - the sound library: indexes every sound you own, tags it (kick, snare, 808...), reads key / BPM
// from file names, remembers lengths in a cache so re-scans are instant, and imports drum kits (folders or .zip).
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <set>
#include <map>
#include <regex>

namespace zs
{
using namespace juce;
}
namespace zs
{

enum class SoundTag { Any = 0, Kick, Snare, Clap, HiHat, OpenHat, Bass808, Perc, Rim, Cymbal, Tom, FX, Vocal, Loop, Melody, Bass, Other, NumTags };

inline const char* tagName (SoundTag t)
{
    static const char* n[] = { "All", "Kick", "Snare", "Clap", "Hi-hat", "Open hat", "808", "Perc", "Rim", "Cymbal", "Tom", "FX", "Vocal", "Loop", "Melody", "Bass", "Other" };
    return n[jlimit (0, (int) SoundTag::NumTags - 1, (int) t)];
}

inline const char* tagPlural (SoundTag t)
{
    static const char* n[] = { "All sounds", "Kicks", "Snares", "Claps", "Hi-hats", "Open hats", "808s", "Percussion", "Rims", "Cymbals", "Toms", "FX", "Vocals", "Loops", "Melodies", "Bass", "Other" };
    return n[jlimit (0, (int) SoundTag::NumTags - 1, (int) t)];
}

struct SoundInfo
{
    File file;
    String name;           // file name without extension
    String kit;            // the kit / pack it belongs to (top folder under the library root)
    SoundTag tag = SoundTag::Other;
    String key;            // "C#m", "F", "" if unknown
    int bpm = 0;           // 0 = unknown
    float seconds = -1;    // -1 = unknown
    String haystack;       // lower-case text searched
};

struct SoundIndex
{
    // ---------------------------------------------------------------- name analysis (pure, unit tested)
    static StringArray tokens (const String& s)
    {
        StringArray t;
        String cur;
        auto flush = [&] { if (cur.isNotEmpty()) t.add (cur); cur.clear(); };
        const auto lower = s.toLowerCase();
        for (auto p = lower.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const juce_wchar c = *p;
            if (CharacterFunctions::isLetterOrDigit (c) || c == '#')
            {
                // split letters from digits: "kick01" -> kick, 01 ; but keep "808"
                if (cur.isNotEmpty() && CharacterFunctions::isDigit (c) != CharacterFunctions::isDigit (cur.getLastCharacter()) && cur.getLastCharacter() != '#') flush();
                cur += c;
            }
            else flush();
        }
        flush();
        return t;
    }

    static SoundTag tagFromText (const String& text)
    {
        const auto t = tokens (text);
        const auto lower = text.toLowerCase();
        auto has = [&] (std::initializer_list<const char*> words, bool prefix)
        {
            for (auto& tok : t)
                for (auto* w : words)
                    if (prefix ? tok.startsWith (w) : tok == w) return true;
            return false;
        };
        if (lower.contains ("808")) return SoundTag::Bass808;
        if (has ({ "open", "ohat", "ohh" }, true) && has ({ "hat", "hh", "hihat", "hi" }, true)) return SoundTag::OpenHat;
        if (has ({ "oh", "ohh", "openhat" }, false) || lower.contains ("open hat") || lower.contains ("open-hat") || lower.contains ("openhat")) return SoundTag::OpenHat;
        if (has ({ "kick", "kik", "kck" }, true) || has ({ "bd", "bassdrum" }, false)) return SoundTag::Kick;
        if (has ({ "snare", "snr" }, true) || has ({ "sd", "sn" }, false)) return SoundTag::Snare;
        if (has ({ "clap", "clp" }, true) || has ({ "cp" }, false)) return SoundTag::Clap;
        if (has ({ "hihat", "hat", "hats", "chh", "closedhat" }, true) || has ({ "hh", "ch" }, false) || lower.contains ("hi hat") || lower.contains ("hi-hat")) return SoundTag::HiHat;
        if (has ({ "rim", "stick" }, true)) return SoundTag::Rim;
        if (has ({ "crash", "ride", "cymbal", "splash", "china" }, true)) return SoundTag::Cymbal;
        if (has ({ "tom", "toms", "floortom", "hitom", "lotom", "midtom" }, false)) return SoundTag::Tom;
        if (has ({ "perc", "shaker", "conga", "bongo", "tamb", "cowbell", "block", "clave", "snap", "triangle", "guiro", "agogo" }, true)) return SoundTag::Perc;
        if (has ({ "vox", "vocal", "vocals", "chant", "adlib", "voice", "acapella" }, true)) return SoundTag::Vocal;
        if (has ({ "fx", "sfx", "riser", "impact", "sweep", "transition", "uplifter", "downlifter", "noise", "whoosh", "rev", "reverse" }, true)) return SoundTag::FX;
        if (has ({ "loop", "loops", "break", "breaks", "groove" }, true)) return SoundTag::Loop;
        if (has ({ "sub", "bass", "reese" }, true)) return SoundTag::Bass;
        if (has ({ "melody", "melodies", "keys", "piano", "synth", "pluck", "guitar", "pad", "bell", "lead", "chord", "chords", "arp", "strings", "flute", "choir", "sample" }, true)) return SoundTag::Melody;
        return SoundTag::Other;
    }

    static String keyFromName (const String& name)
    {
        // "Cmin", "C#m", "F# Minor", "Bb maj", "key of A", "_Am_", "Ebm"
        static const std::regex re (R"((?:^|[^a-z0-9#])([a-g])(#|b|\s*sharp|\s*flat)?\s*(maj(?:or)?|min(?:or)?|m)?(?=$|[^a-z0-9#]))", std::regex::icase);
        const std::string s = name.toStdString();
        std::string best; bool bestHasQuality = false;
        for (std::sregex_iterator it (s.begin(), s.end(), re), end; it != end; ++it)
        {
            std::string note = (*it)[1].str(), acc = (*it)[2].str(), q = (*it)[3].str();
            const bool hasQ = ! q.empty() || ! acc.empty();
            // a lone letter like "a" / "b" in a name is too ambiguous; need an accidental or a quality,
            // or be an upper-case letter on its own ("Kick A 140")
            const bool upper = std::isupper ((unsigned char) note[0]);
            if (! hasQ && ! upper) continue;
            if (! hasQ && (note == "A" || note == "B")) continue;     // "Kick A", "Snare B" are variations, not keys
            String n = String (note).toUpperCase();
            String a = String (acc).toLowerCase().trim();
            if (a == "sharp") a = "#"; else if (a == "flat") a = "b";
            n += a;
            const String ql = String (q).toLowerCase();
            const bool minor = ql == "m" || ql.startsWith ("min");
            const String key = n + (minor ? "m" : "");
            if (best.empty() || (hasQ && ! bestHasQuality)) { best = key.toStdString(); bestHasQuality = hasQ; }
        }
        return String (best);
    }

    static int bpmFromName (const String& name)
    {
        // "140bpm", "140 BPM", "bpm140", "_140_" (60..220)
        static const std::regex withBpm (R"((\d{2,3})\s*bpm|bpm\s*(\d{2,3}))", std::regex::icase);
        const std::string s = name.toStdString();
        std::smatch m;
        if (std::regex_search (s, m, withBpm))
        {
            const int v = std::stoi (m[1].matched ? m[1].str() : m[2].str());
            if (v >= 50 && v <= 250) return v;
        }
        static const std::regex bare (R"((?:^|[ _\-\(\[])(\d{2,3})(?=$|[ _\-\)\]]))");
        for (std::sregex_iterator it (s.begin(), s.end(), bare), end; it != end; ++it)
        {
            const int v = std::stoi ((*it)[1].str());
            if (v >= 60 && v <= 220 && v != 808 && v != 909 && v != 101) return v;
        }
        return 0;
    }

    static SoundInfo analyse (const File& f, const File& libraryRoot)
    {
        SoundInfo s;
        s.file = f;
        s.name = f.getFileNameWithoutExtension();
        auto rel = f.getRelativePathFrom (libraryRoot).replaceCharacter ('\\', '/');
        s.kit = rel.contains ("/") && ! rel.startsWith ("..") ? rel.upToFirstOccurrenceOf ("/", false, false) : f.getParentDirectory().getFileName();
        const String folders = f.getParentDirectory().getRelativePathFrom (libraryRoot).replaceCharacter ('\\', ' ').replaceCharacter ('/', ' ');
        s.tag = tagFromText (s.name);
        if (s.tag == SoundTag::Other) s.tag = tagFromText (f.getParentDirectory().getFileName());
        if (s.tag == SoundTag::Other) s.tag = tagFromText (folders);
        s.key = keyFromName (s.name);
        s.bpm = bpmFromName (s.name);
        if (s.tag == SoundTag::Other && s.bpm > 0) s.tag = SoundTag::Loop;
        s.haystack = (s.name + " " + folders + " " + tagName (s.tag) + " " + s.key).toLowerCase();
        return s;
    }

    // ---------------------------------------------------------------- query
    struct Query
    {
        StringArray words; SoundTag tag = SoundTag::Any; String key; int bpmLo = 0, bpmHi = 0; bool oneShotsOnly = false, loopsOnly = false;
        static Query parse (const String& text, SoundTag tag = SoundTag::Any)
        {
            Query q; q.tag = tag;
            for (auto w : StringArray::fromTokens (text.toLowerCase(), " ", "\""))
            {
                w = w.trim(); if (w.isEmpty()) continue;
                if (w.startsWith ("key:")) { q.key = w.fromFirstOccurrenceOf (":", false, false); continue; }
                if (w.startsWith ("bpm:"))
                {
                    auto v = w.fromFirstOccurrenceOf (":", false, false);
                    q.bpmLo = v.upToFirstOccurrenceOf ("-", false, false).getIntValue();
                    q.bpmHi = v.contains ("-") ? v.fromFirstOccurrenceOf ("-", false, false).getIntValue() : q.bpmLo;
                    continue;
                }
                if (w == "oneshot" || w == "one-shot" || w == "oneshots") { q.oneShotsOnly = true; continue; }
                q.words.add (w);
            }
            return q;
        }
        bool matches (const SoundInfo& s) const
        {
            if (tag != SoundTag::Any && s.tag != tag) return false;
            if (key.isNotEmpty() && ! s.key.equalsIgnoreCase (key)) return false;
            if (bpmLo > 0 && (s.bpm < bpmLo || s.bpm > bpmHi)) return false;
            if (oneShotsOnly && (s.tag == SoundTag::Loop || s.bpm > 0 || s.seconds > 4.0f)) return false;
            for (auto& w : words) if (! s.haystack.contains (w)) return false;
            return true;
        }
    };

    // ---------------------------------------------------------------- the library itself
    static File kitsDir()
    {
        auto d = File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Zone Studios").getChildFile ("Packs");
        d.createDirectory();
        return d;
    }
    static bool isAudio (const File& f) { return f.hasFileExtension ("wav;aif;aiff;mp3;flac;ogg;m4a"); }

    // Import a drum kit: a folder is linked where it is (nothing copied), a .zip is extracted into Packs.
    // Returns the folder that now holds the kit, or {} with an error message.
    static File importKit (const File& source, String& error, const File& packsRoot = kitsDir())
    {
        if (source.isDirectory())
        {
            int n = 0;
            for (const auto& e : RangedDirectoryIterator (source, true, "*", File::findFiles)) if (isAudio (e.getFile()) && ++n > 0) break;
            if (n == 0) { error = "That folder has no sounds in it (WAV, AIFF, FLAC, MP3, OGG)."; return {}; }
            return source;
        }
        if (source.hasFileExtension ("zip"))
        {
            ZipFile zip (source);
            int audio = 0;
            for (int i = 0; i < zip.getNumEntries(); ++i) if (auto* en = zip.getEntry (i)) if (isAudio (File::getCurrentWorkingDirectory().getChildFile (en->filename))) ++audio;
            if (audio == 0) { error = "That zip has no sounds in it."; return {}; }
            auto dest = packsRoot.getNonexistentChildFile (".unpacking " + source.getFileNameWithoutExtension(), {}, false);
            dest.createDirectory();
            for (int i = 0; i < zip.getNumEntries(); ++i)
            {
                auto* en = zip.getEntry (i);
                if (en == nullptr || en->filename.startsWith ("__MACOSX") || en->filename.contains ("/._")) continue;
                if (en->filename.contains ("..")) continue;                       // never write outside the kit folder
                if (! zip.uncompressEntry (i, dest, false).wasOk()) { error = "Couldn't unpack " + en->filename; }
            }
            // a zip that contains one top folder: use that folder
            auto kids = dest.findChildFiles (File::findFilesAndDirectories, false);
            if (kids.size() == 1 && kids[0].isDirectory())
            {
                auto inner = packsRoot.getNonexistentChildFile (kids[0].getFileName(), {}, false);
                if (kids[0].moveFileTo (inner)) { dest.deleteRecursively(); dest = inner; }
            }
            else
            {
                auto named = packsRoot.getNonexistentChildFile (source.getFileNameWithoutExtension(), {}, false);
                if (dest.moveFileTo (named)) dest = named;
            }
            return dest;
        }
        error = "Choose a folder of sounds or a .zip file.";
        return {};
    }

    // cache of slow facts (length) keyed by path + modified time, so re-scans don't open every file again
    static File cacheFile();
    std::map<String, std::pair<int64, float>> lengthCache;

    void loadCache (const File& f)
    {
        lengthCache.clear();
        FileInputStream in (f);
        if (! in.openedOk()) return;
        while (! in.isExhausted())
        {
            const auto line = in.readNextLine();
            const auto a = StringArray::fromTokens (line, "\t", {});
            if (a.size() == 3) lengthCache[a[0]] = { a[1].getLargeIntValue(), a[2].getFloatValue() };
        }
    }
    void saveCache (const File& f) const
    {
        f.deleteFile();
        FileOutputStream out (f);
        if (! out.openedOk()) return;
        for (auto& [path, v] : lengthCache) out << path << "\t" << String (v.first) << "\t" << String (v.second, 3) << "\n";
    }
    float lengthOf (const File& f, AudioFormatManager& fm)
    {
        const auto mt = f.getLastModificationTime().toMilliseconds();
        auto it = lengthCache.find (f.getFullPathName());
        if (it != lengthCache.end() && it->second.first == mt) return it->second.second;
        float secs = -1;
        if (std::unique_ptr<AudioFormatReader> r { fm.createReaderFor (f) })
            if (r->sampleRate > 0) secs = (float) (r->lengthInSamples / r->sampleRate);
        lengthCache[f.getFullPathName()] = { mt, secs };
        return secs;
    }

    // scan the roots (call from a background thread); shouldStop lets the caller abort
    std::vector<SoundInfo> scan (const Array<File>& roots, std::function<bool()> shouldStop, int limit = 80000, bool readLengths = true)
    {
        std::vector<SoundInfo> out;
        AudioFormatManager fm; fm.registerBasicFormats();
        std::set<String> seen;
        for (auto& r : roots)
        {
            if (! r.isDirectory()) continue;
            for (const auto& e : RangedDirectoryIterator (r, true, "*", File::findFiles))
            {
                if ((shouldStop && shouldStop()) || (int) out.size() >= limit) return out;
                const auto f = e.getFile();
                if (! isAudio (f) || f.getFileName().startsWith ("._") || f.getRelativePathFrom (r).contains ("/.") || f.getRelativePathFrom (r).startsWith (".")) continue;
                if (! seen.insert (f.getFullPathName()).second) continue;
                auto s = analyse (f, r);
                if (readLengths)
                {
                    s.seconds = lengthOf (f, fm);
                    if (s.tag == SoundTag::Other && s.seconds > 3.0f) s.tag = SoundTag::Loop;
                }
                out.push_back (std::move (s));
            }
        }
        return out;
    }
};

inline File SoundIndex::cacheFile()
{
    auto d = File::getSpecialLocation (File::userApplicationDataDirectory);
   #if JUCE_MAC
    d = d.getChildFile ("Application Support");
   #endif
    d = d.getChildFile ("Zone Studios"); d.createDirectory();
    return d.getChildFile ("sound-index.tsv");
}

} // namespace zs
