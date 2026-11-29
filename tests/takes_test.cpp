#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#include "AppState.h"
#include "Playlist.h"
#undef private
#include "Takes.h"
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
int main()
{
    const double sr = 48000, bpm = 120;          // 120 bpm: 1 step = 0.125 s = 6000 samples
    // plain: 10 s recorded from bar 2 (step 16), latency 480
    auto a = Takes::split ((int64) (10 * sr), sr, bpm, 16, 0, 0, 0, 0, 480);
    check (a.size() == 1 && a[0].sampleStart == 480 && a[0].songStart == 16 && std::abs (a[0].lengthSteps - (10 * sr - 480) / 6000.0) < 1e-6, "plain take");
    // loop 16..48 (32 steps = 4 s), started at 16, recorded 10 s -> passes 4 s, 4 s, 2 s
    auto b = Takes::split ((int64) (10 * sr), sr, bpm, 16, 16, 48, 0, 0, 0);
    check (b.size() == 3 && b[0].numSamples == 192000 && b[1].sampleStart == 192000 && b[1].songStart == 16 && b[2].numSamples == 96000 && b[2].pass == 2, "loop recording: one take per pass (" + String ((int) b.size()) + ")");
    // loop started mid-loop at step 32 -> first pass 2 s, then full
    auto c = Takes::split ((int64) (6 * sr), sr, bpm, 32, 16, 48, 0, 0, 0);
    check (c.size() == 2 && c[0].songStart == 32 && c[0].numSamples == 96000 && c[1].songStart == 16 && c[1].numSamples == 192000, "loop started mid-way");
    // punch 24..40 inside loop 16..48: each pass keeps 2 s from step 24
    auto d = Takes::split ((int64) (8 * sr), sr, bpm, 16, 16, 48, 24, 40, 0);
    check (d.size() == 2 && d[0].songStart == 24 && d[0].numSamples == 96000 && d[0].sampleStart == 48000 && d[1].sampleStart == 192000 + 48000, "punch in/out crops every pass");
    // punch without loop
    auto e = Takes::split ((int64) (8 * sr), sr, bpm, 0, 0, 0, 8, 16, 0);
    check (e.size() == 1 && e[0].songStart == 8 && e[0].sampleStart == 48000 && e[0].numSamples == 48000, "punch on a straight recording");
    // recording ended before the punch-in: nothing
    auto f = Takes::split ((int64) (0.5 * sr), sr, bpm, 0, 0, 0, 8, 16, 0);
    check (f.empty(), "nothing recorded inside the punch range -> no take");
    // latency shifts the take earlier in the buffer, same song position
    auto g = Takes::split ((int64) (5 * sr), sr, bpm, 16, 16, 48, 0, 0, 1000);
    check (g.size() == 2 && g[0].sampleStart == 1000 && g[1].sampleStart == 1000 + 192000, "latency compensation");
    // comping
    Project p; p.clips.clear();
    for (int t = 1; t <= 3; ++t) { Clip cl; cl.kind = Clip::AudioClip; cl.track = 2; cl.start = 16; cl.length = 32; cl.takeGroup = 1; cl.take = t; cl.muted = t != 3; p.clips.push_back (cl); }
    check (Takes::numTakes (p, 1) == 3 && Takes::siblings (p, 0).size() == 3 && Takes::newGroupId (p) == 2, "take group helpers");
    Takes::choose (p, 2, 1);
    check (! p.clips[0].muted && p.clips[1].muted && p.clips[2].muted, "choose take 1");
    // ---- comping in the Playlist
    {
        auto home = File ("/tmp/zs_home4"); home.deleteRecursively(); home.createDirectory();
        setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
        ScopedJuceInitialiser_GUI init;
        auto* st = new AppState();
        st->project.clips.clear();
        st->edit ([] (Project& pr)
        {
            pr.bpm = 120;
            for (int t = 1; t <= 3; ++t)
            {
                auto a = std::make_shared<AudioAsset>(); a->name = "take " + String (t); a->buffer.setSize (2, 48000 * 4); a->buffer.clear(); pr.assets.push_back (a);
                Clip cl; cl.kind = Clip::AudioClip; cl.track = 2; cl.start = 16; cl.length = 32; cl.asset = (int) pr.assets.size() - 1; cl.takeGroup = 1; cl.take = t; cl.muted = t != 3; pr.clips.push_back (cl);
            }
        });
        {
        PlaylistView pl (*st);
        pl.setBounds (0, 0, 1200, 600);
        check (pl.hiddenTake (0) && pl.hiddenTake (1) && ! pl.hiddenTake (2), "only the playing take is shown");
        // slice the group at step 32 -> 6 clips, two sections
        pl.sliceClip (2, 32);
        check (st->project.clips.size() == 6, "slicing a take cuts every take (" + String ((int) st->project.clips.size()) + " clips)");
        int secondHalfOfTake3 = -1; for (int i = 0; i < 6; ++i) if (st->project.clips[(size_t) i].take == 3 && st->project.clips[(size_t) i].start >= 32) secondHalfOfTake3 = i;
        // pick take 1 for the second section only
        pl.clipMenuResult (secondHalfOfTake3, 801);
        auto playing = [&] (double at) { for (auto& c : st->project.clips) if (! c.muted && c.start <= at && at < c.start + c.length) return c.take; return 0; };
        check (playing (20) == 3 && playing (40) == 1, "comp: take 3 then take 1 (" + String (playing (20)) + ", " + String (playing (40)) + ")");
        // audio offset of the sliced half is correct (16 steps at 120 bpm = 2 s)
        for (auto& c : st->project.clips) if (c.take == 1 && c.start >= 32) check (std::abs (c.offsetSec - 2.0) < 1e-6, "sliced take keeps its audio offset");
        // keep only this take
        int first = -1; for (int i = 0; i < (int) st->project.clips.size(); ++i) if (! st->project.clips[(size_t) i].muted && st->project.clips[(size_t) i].start < 32) first = i;
        pl.clipMenuResult (first, 14);
        int inFirst = 0; for (auto& c : st->project.clips) if (c.start < 32) ++inFirst;
        check (inFirst == 1 && st->project.clips.size() == 4, "keep only this take deletes the others in that section");
        }
        delete st;
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
