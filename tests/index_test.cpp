#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include "SoundIndex.h"
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
int main()
{
    ScopedJuceInitialiser_GUI init;
    struct T { const char* text; SoundTag tag; };
    T tags[] = { { "Kick 01", SoundTag::Kick }, { "BD_hard", SoundTag::Kick }, { "kick_808_long", SoundTag::Bass808 }, { "Snare Rimshot", SoundTag::Snare },
                 { "SD 3", SoundTag::Snare }, { "Clap_layer", SoundTag::Clap }, { "OH 2", SoundTag::OpenHat }, { "Open Hat - Wavy", SoundTag::OpenHat },
                 { "HiHat closed", SoundTag::HiHat }, { "hh_03", SoundTag::HiHat }, { "Hi-Hat 9", SoundTag::HiHat }, { "Perc Shaker", SoundTag::Perc },
                 { "Rim 4", SoundTag::Rim }, { "Crash big", SoundTag::Cymbal }, { "Tom 2", SoundTag::Tom }, { "Tomorrow melody", SoundTag::Melody },
                 { "Vox Chop", SoundTag::Vocal }, { "Riser 8 bars", SoundTag::FX }, { "Drum Loop", SoundTag::Loop }, { "Sub Bass", SoundTag::Bass },
                 { "Dark Piano", SoundTag::Melody }, { "weird thing", SoundTag::Other }, { "Snap 1", SoundTag::Perc } };
    for (auto& t : tags) { auto got = SoundIndex::tagFromText (t.text); check (got == t.tag, String ("tag \"") + t.text + "\" -> " + tagName (got)); }
    struct K { const char* n; const char* key; };
    K keys[] = { { "Dark Piano 140 Cmin", "Cm" }, { "melody_C#m_140bpm", "C#m" }, { "F# Minor - Pluck", "F#m" }, { "Bb maj keys", "Bb" },
                 { "Guitar Ebm 90", "Ebm" }, { "Kick A", "" }, { "808 - F", "F" }, { "a drum loop", "" }, { "bass G sharp minor", "G#m" }, { "Snare 5", "" }, { "Loop_Am_150", "Am" } };
    for (auto& k : keys) { auto got = SoundIndex::keyFromName (k.n); check (got == k.key, String ("key \"") + k.n + "\" -> \"" + got + "\""); }
    struct B { const char* n; int bpm; };
    B bpms[] = { { "Loop 140bpm", 140 }, { "Melody_150_Cmin", 150 }, { "BPM 92 groove", 92 }, { "808 Long", 0 }, { "Kick 01", 0 }, { "Drum Loop (128)", 128 }, { "TR-909 hat", 0 } };
    for (auto& b : bpms) { auto got = SoundIndex::bpmFromName (b.n); check (got == b.bpm, String ("bpm \"") + b.n + "\" -> " + String (got)); }

    // build a fake kit on disk + zip it
    auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("zs_kit_test"); tmp.deleteRecursively(); tmp.createDirectory();
    auto src = tmp.getChildFile ("Src").getChildFile ("Wavy Kit Vol 1");
    auto wr = [] (const File& f, double secs) { f.getParentDirectory().createDirectory(); AudioBuffer<float> b (1, (int) (44100 * secs)); b.clear(); b.setSample (0, 10, 0.5f);
        WavAudioFormat w; std::unique_ptr<AudioFormatWriter> x (w.createWriterFor (new FileOutputStream (f), 44100, 1, 16, {}, 0)); x->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); };
    wr (src.getChildFile ("Kicks/Hard One.wav"), 0.3); wr (src.getChildFile ("Kicks/Punch.wav"), 0.3);
    wr (src.getChildFile ("808s/Glide Long F.wav"), 2.0); wr (src.getChildFile ("Hats/Tick.wav"), 0.1);
    wr (src.getChildFile ("Loops/Bounce 140bpm Cmin.wav"), 3.5); wr (src.getChildFile ("Misc/Thing.wav"), 5.0);
    src.getChildFile ("readme.txt").replaceWithText ("hi");
    String err;
    auto packs = tmp.getChildFile ("Packs"); packs.createDirectory();
    check (SoundIndex::importKit (src, err, packs) == src, "importing a folder links it in place");
    auto zf = tmp.getChildFile ("Wavy Kit Vol 1.zip");
    { ZipFile::Builder zb; for (auto& f : src.getParentDirectory().findChildFiles (File::findFiles, true)) zb.addFile (f, 5, f.getRelativePathFrom (src.getParentDirectory()));
      zb.addEntry (new MemoryInputStream ("x", 1, false), 0, "__MACOSX/._junk.wav", Time::getCurrentTime());
      FileOutputStream o (zf); zb.writeToStream (o, nullptr); }
    auto kitDir = SoundIndex::importKit (zf, err, packs);
    check (kitDir.getFileName() == "Wavy Kit Vol 1" && kitDir.getChildFile ("808s/Glide Long F.wav").existsAsFile(), "zip import extracts into Packs/<kit> (" + kitDir.getFullPathName() + ") " + err);
    check (! packs.getChildFile ("__MACOSX").exists(), "mac junk skipped");
    String e2; check (SoundIndex::importKit (tmp.getChildFile ("Src/Wavy Kit Vol 1/readme.txt"), e2, packs) == File() && e2.isNotEmpty(), "rejects a non-kit file");
    // scan
    SoundIndex idx;
    auto all = idx.scan ({ packs }, nullptr);
    check (all.size() == 6, "scan found 6 sounds (" + String ((int) all.size()) + ")");
    auto find = [&] (const String& n) { for (auto& s : all) if (s.name == n) return s; return SoundInfo(); };
    check (find ("Hard One").tag == SoundTag::Kick && find ("Hard One").kit == "Wavy Kit Vol 1", "folder name tags 'Hard One' as a kick in kit Wavy Kit Vol 1");
    check (find ("Glide Long F").tag == SoundTag::Bass808 && find ("Glide Long F").key == "F", "808 with key F");
    check (find ("Bounce 140bpm Cmin").tag == SoundTag::Loop && find ("Bounce 140bpm Cmin").bpm == 140 && find ("Bounce 140bpm Cmin").key == "Cm", "loop: 140 bpm C minor");
    check (find ("Thing").tag == SoundTag::Loop, "long untagged sound counts as a loop");
    check (std::abs (find ("Tick").seconds - 0.1f) < 0.01f, "length read");
    // query
    auto count = [&] (const String& q, SoundTag t = SoundTag::Any) { auto Q = SoundIndex::Query::parse (q, t); int n = 0; for (auto& s : all) if (Q.matches (s)) ++n; return n; };
    check (count ("", SoundTag::Kick) == 2, "Kick filter: 2");
    check (count ("wavy punch") == 1, "multi-word search");
    check (count ("key:cm") == 1 && count ("bpm:130-150") == 1 && count ("bpm:90") == 0, "key: and bpm: filters");
    check (count ("oneshot") == 4, "oneshot filter excludes loops (" + String (count ("oneshot")) + ")");
    check (count ("808") == 1, "search by tag word");
    // cache
    auto cf = tmp.getChildFile ("cache.tsv"); idx.saveCache (cf);
    SoundIndex idx2; idx2.loadCache (cf);
    check (idx2.lengthCache.size() == 6, "length cache saved/loaded");
    tmp.deleteRecursively();
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
