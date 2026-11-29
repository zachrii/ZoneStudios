#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#include "AppState.h"
#include "PianoRoll.h"
#include "ProjectIO.h"
#include "Collab.h"
#undef private
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static AudioBuffer<float> runEngine (AppState& st, int blocks, int n = 512)
{
    AudioBuffer<float> all (2, blocks * n); all.clear(); AudioBuffer<float> out (2, n);
    for (int b = 0; b < blocks; ++b) { out.clear(); float* const o[] = { out.getWritePointer (0), out.getWritePointer (1) }; st.engine.audioDeviceIOCallbackWithContext (nullptr, 0, o, 2, n, {}); all.copyFrom (0, b * n, out, 0, 0, n); all.copyFrom (1, b * n, out, 1, 0, n); }
    return all;
}
static void silence (AppState& st) { const ScopedLock sl (st.project.lock); for (auto& i : st.engine.instruments) i->allOff(); st.engine.pendingOffs.clear(); }
static double freqOf (const AudioBuffer<float>& b, int a, int e)
{
    int z = 0, first = -1, last = -1;
    for (int i = a + 1; i < e; ++i) if (b.getSample (0, i - 1) < 0 && b.getSample (0, i) >= 0) { if (first < 0) first = i; last = i; ++z; }
    return z > 1 ? (z - 1) * 48000.0 / (last - first) : 0;
}
static void drag (Component& c, std::vector<Point<float>> pts, bool right = false)
{
    auto src = Desktop::getInstance().getMainMouseSource(); auto t = Time::getCurrentTime();
    auto mods = right ? ModifierKeys (ModifierKeys::rightButtonModifier) : ModifierKeys (ModifierKeys::leftButtonModifier);
    c.mouseDown (MouseEvent (src, pts[0], mods, 1, 0,0,0,0, &c, &c, t, pts[0], t, 1, false));
    for (size_t i = 1; i < pts.size(); ++i) c.mouseDrag (MouseEvent (src, pts[i], mods, 1, 0,0,0,0, &c, &c, t, pts[0], t, 1, false));
    c.mouseUp (MouseEvent (src, pts.back(), ModifierKeys(), 1, 0,0,0,0, &c, &c, t, pts[0], t, 1, false));
}
int main()
{
    auto home = File ("/tmp/zs_home3"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    auto f = File ("/tmp/zs_lanes_220.wav");
    { AudioBuffer<float> b (1, 48000 * 4); for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.3f * (float) std::sin (2 * MathConstants<double>::pi * 220 * i / 48000.0));
      f.deleteFile(); WavAudioFormat w; std::unique_ptr<AudioFormatWriter> x (w.createWriterFor (new FileOutputStream (f), 48000, 1, 24, {}, 0)); x->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
    auto* st = new AppState();
    st->engine.sampleRate = 48000; st->engine.blockSize = 512;
    st->project.channels.clear();
    st->addChannel (AppState::makeSampler (f));
    st->selectChannel (0);
    st->edit ([] (Project& p) { p.bpm = 120; p.patterns[0].lengthSteps = 16; p.patterns[0].forChannel (0).push_back (mkNote (60, 0, 16, 1.0f)); }, true);
    st->engine.prepareAll();
    {
        PianoRollView pr (*st);
        pr.setBounds (0, 0, 1100, 640);
        pr.changeListenerCallback (nullptr);
        check (pr.laneBox.getNumItems() >= 8, "lane menu lists note lanes + controllers (" + String (pr.laneBox.getNumItems()) + ")");
        // per-note: pan lane sets the note's pan
        pr.laneBox.setSelectedId (2, sendNotificationSync);
        const auto plot = pr.lanePlot();
        const float nx = pr.stepToX (0);
        drag (pr, { { nx, plot.getY() + 2 }, { nx, plot.getY() + 1 } });
        check (st->project.patterns[0].notes[0][0].pan > 0.9f, "Pan lane: drag to top = hard right (" + String (st->project.patterns[0].notes[0][0].pan) + ")");
        drag (pr, { { nx, plot.getCentreY() }, { nx, plot.getCentreY() } }, true);
        check (st->project.patterns[0].notes[0][0].pan == 0.0f, "right-click resets");
        // pitch bend lane: draw flat at top from step 4 to step 16
        pr.laneBox.setSelectedId (102, sendNotificationSync);
        check (pr.laneIsCC() && pr.laneKind() == CCLane::PitchBend, "pitch bend lane selected");
        drag (pr, { { pr.stepToX (0), plot.getCentreY() }, { pr.stepToX (3.9), plot.getCentreY() } });
        drag (pr, { { pr.stepToX (4), plot.getY() }, { pr.stepToX (15.9), plot.getY() } });
        auto* lane = st->project.patterns[0].lane (0, CCLane::PitchBend, 0, false);
        check (lane != nullptr && lane->points.size() > 40, "drawing creates points (" + String (lane ? (int) lane->points.size() : 0) + ")");
        check (lane && std::abs (lane->valueAt (2) - 0.5f) < 0.02f && lane->valueAt (8) > 0.98f, "values: centre before step 4, full up after");
        check (pr.laneBox.getText().endsWith ("*"), "lane marked as used in the menu");
        // play: before step 4 = 220 Hz, after = +2 semitones (bend range 2)
        silence (*st); st->engine.rewind(); st->engine.playing = true;
        auto a = runEngine (*st, 94);     // 16 steps at 120 bpm = 2 s = 187 blocks; take first half
        const double fBefore = freqOf (a, 2000, 20000), fAfter = freqOf (a, 30000, 47000);
        check (std::abs (fBefore - 220) < 2 && std::abs (fAfter - 220 * std::pow (2.0, 2.0 / 12.0)) < 3, "pitch bend lane bends the note (" + String (fBefore, 1) + " -> " + String (fAfter, 1) + " Hz)");
        st->engine.playing = false; runEngine (*st, 2);
        check (st->engine.laneState[0].bendOn == false, "stopping releases the bend");
        // right-drag erases part of the lane
        drag (pr, { { pr.stepToX (4), plot.getY() }, { pr.stepToX (15.9), plot.getY() } }, true);
        lane = st->project.patterns[0].lane (0, CCLane::PitchBend, 0, false);
        check (lane != nullptr && lane->valueAt (10) < 0.55f, "right-drag erases");
        pr.laneClearB.onClick();
        check (st->project.patterns[0].lane (0, CCLane::PitchBend, 0, false) == nullptr, "CLEAR removes the lane");
        // expression at 25% halves... quarter volume
        pr.laneBox.setSelectedId (103, sendNotificationSync);
        const float y25 = plot.getBottom() - 0.25f * plot.getHeight();
        drag (pr, { { pr.stepToX (0), y25 }, { pr.stepToX (15.9), y25 } });
        silence (*st); st->engine.rewind(); st->engine.playing = true; auto ex = runEngine (*st, 40); st->engine.playing = false; runEngine (*st, 2);
        st->edit ([] (Project& p) { p.patterns[0].lanes.clear(); });
        silence (*st); st->engine.rewind(); st->engine.playing = true; auto full = runEngine (*st, 40); st->engine.playing = false; runEngine (*st, 2);
        const float rEx = ex.getRMSLevel (0, 5000, 20000), rFull = full.getRMSLevel (0, 5000, 20000);
        check (std::abs (rEx / rFull - 0.25f) < 0.03f, "expression lane at 25% = quarter level (" + String (rEx / rFull, 3) + ")");
        // mod wheel on a sampler = vibrato: pitch wobbles
        pr.laneBox.setSelectedId (101, sendNotificationSync);
        drag (pr, { { pr.stepToX (0), plot.getY() }, { pr.stepToX (15.9), plot.getY() } });
        silence (*st); st->engine.rewind(); st->engine.playing = true; auto vib = runEngine (*st, 60); st->engine.playing = false; runEngine (*st, 2);
        double lo = 1e9, hi = 0; for (int w = 0; w < 20; ++w) { const double fr = freqOf (vib, 4000 + w * 1200, 4000 + w * 1200 + 1200); if (fr > 0) { lo = jmin (lo, fr); hi = jmax (hi, fr); } }
        check (hi - lo > 6, "mod wheel lane adds vibrato on a sampler (" + String (lo, 1) + " .. " + String (hi, 1) + " Hz)");
        // save / load + live-session text
        File pf ("/tmp/zs_lanes.zsp"); ProjectIO::save (*st, pf);
        AppState st2; ProjectIO::load (st2, pf, nullptr);
        check (st2.project.patterns[0].lanes.size() == 1 && st2.project.patterns[0].lanes[0] == st->project.patterns[0].lanes[0], "lanes survive save / load");
        auto enc = CCLane::encode (st->project.patterns[0].lanes);
        check (CCLane::decode (enc)[0] == st->project.patterns[0].lanes[0], "lane text round-trips (live sessions)");
        // an old version reading the pattern XML sees no extra children
        auto xml = XmlDocument::parse (pf.loadFileAsString());
        bool onlyNotes = true; for (auto* pe : xml->getChildByName ("Patterns")->getChildIterator()) for (auto* c : pe->getChildIterator()) if (! c->hasTagName ("N")) onlyNotes = false;
        check (onlyNotes, "pattern XML keeps only notes as children (older versions don't misread lanes)");
        auto img = pr.createComponentSnapshot (pr.getLocalBounds());
        File png ("/tmp/lanes.png"); png.deleteFile(); FileOutputStream o (png); PNGImageFormat().writeImageToStream (img, o);
    }
    delete st;
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
