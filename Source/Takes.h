// Zone Studios - turns one continuous microphone recording into takes:
// loop recording (one take per pass through the loop region), punch in/out (keep only the punch range),
// and comping helpers (pick which take plays in each section).
#pragma once
#include "Model.h"

namespace zs
{

struct TakeSlice
{
    int64 sampleStart = 0, numSamples = 0;   // inside the recorded buffer
    double songStart = 0, lengthSteps = 0;   // where it lands in the playlist (steps)
    int pass = 0;                            // 0 = first pass
};

struct Takes
{
    // recorded: samples captured; latency: input + output latency in samples (the first `latency` samples
    // belong before the record start); loop region a..b (b <= a: no loop); punch region pa..pb (pb <= pa: no punch)
    static std::vector<TakeSlice> split (int64 recorded, double sampleRate, double bpm, double recordStart,
                                         double loopA, double loopB, double punchA, double punchB, int64 latency)
    {
        std::vector<TakeSlice> out;
        const double stepsPerSample = bpm / 60.0 * kStepsPerBeat / sampleRate;
        const int64 usable = recorded - latency;
        if (usable <= 0 || stepsPerSample <= 0) return out;
        const bool looping = loopB > loopA + 0.01 && recordStart >= loopA - 1e-6 && recordStart < loopB;
        const bool punching = punchB > punchA + 0.01;

        // walk the recording pass by pass (a pass ends where playback jumps back to the loop start)
        double pos = recordStart;          // song position (steps) of the current sample
        double s = 0;                      // sample index (from latency) where the current pass starts
        for (int pass = 0; s < (double) usable - 0.5; ++pass)
        {
            const double passEndPos = looping ? loopB : 1e12;
            const double passSamples = jmin ((double) usable - s, (passEndPos - pos) / stepsPerSample);
            double a = pos, b = pos + passSamples * stepsPerSample;      // song range covered by this pass
            if (punching) { a = jmax (a, punchA); b = jmin (b, punchB); }
            if (b - a > 0.05)
            {
                TakeSlice t;
                t.sampleStart = latency + (int64) std::llround (s + (a - pos) / stepsPerSample);
                t.numSamples = jmin ((int64) std::llround ((b - a) / stepsPerSample), recorded - t.sampleStart);
                t.songStart = a; t.lengthSteps = (double) t.numSamples * stepsPerSample; t.pass = pass;
                if (t.numSamples > 0) out.push_back (t);
            }
            s += passSamples;
            if (! looping) break;
            pos = loopA;
        }
        return out;
    }

    // clips of the same take group whose time range overlaps clip ci (on the same track)
    static std::vector<int> siblings (const Project& p, int ci)
    {
        std::vector<int> v;
        if (! isPositiveAndBelow (ci, (int) p.clips.size())) return v;
        const auto& c = p.clips[(size_t) ci];
        if (c.takeGroup <= 0) return v;
        for (int i = 0; i < (int) p.clips.size(); ++i)
        {
            const auto& o = p.clips[(size_t) i];
            if (o.takeGroup == c.takeGroup && o.track == c.track && o.start < c.start + c.length - 1e-6 && c.start < o.start + o.length - 1e-6) v.push_back (i);
        }
        return v;
    }
    // play take number `take` in the section of clip ci; every other take there is muted
    static void choose (Project& p, int ci, int take)
    {
        const auto& c = p.clips[(size_t) ci];
        const double a = c.start, b = c.start + c.length;
        const int group = c.takeGroup, track = c.track;
        bool found = false;
        for (auto& o : p.clips)
            if (o.takeGroup == group && o.track == track && o.start < b - 1e-6 && a < o.start + o.length - 1e-6)
            {
                o.muted = o.take != take;
                found = found || o.take == take;
            }
        ignoreUnused (found);
    }
    static int numTakes (const Project& p, int group)
    {
        int n = 0; for (auto& o : p.clips) if (o.takeGroup == group) n = jmax (n, o.take);
        return n;
    }
    static int newGroupId (const Project& p)
    {
        int g = 0; for (auto& o : p.clips) g = jmax (g, o.takeGroup);
        return g + 1;
    }
};

} // namespace zs
