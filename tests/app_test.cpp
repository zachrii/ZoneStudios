#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#define protected public
#include "MainComponent.h"
#undef private
#undef protected
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
int main()
{
    auto home = File ("/tmp/zs_home5"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    {
        auto mc = std::make_unique<MainComponent>();
        mc->setSize (1600, 1000);
        MessageManager::getInstance()->runDispatchLoopUntil (200);
        auto& st = mc->st;
        check (true, "main window builds headless");
        // ---- loop recording: 3 passes over a 2-bar loop at 120 bpm (2 bars = 32 steps = 4 s)
        const double sr = st.engine.getSampleRate() > 0 ? st.engine.getSampleRate() : 44100.0;
        st.edit ([] (Project& p) { p.bpm = 120; });
        st.engine.loopStart = 16; st.engine.loopEnd = 48; st.engine.punchIn = 0; st.engine.punchOut = 0;
        mc->recLoopA = 16; mc->recLoopB = 48; st.engine.recordStartSteps = 16;
        mc->take.assign ((size_t) (sr * 11.0), 0.1f);
        const auto clipsBefore = st.project.clips.size();
        mc->commitTake (2);
        std::vector<Clip> takes; for (size_t i = clipsBefore; i < st.project.clips.size(); ++i) takes.push_back (st.project.clips[i]);
        check (takes.size() == 3 && takes[0].takeGroup > 0 && takes[2].take == 3 && ! takes[2].muted && takes[0].muted && takes[1].muted, "loop recording made 3 takes, newest plays (" + String ((int) takes.size()) + ")");
        check (takes.size() == 3 && std::abs (takes[0].start - 16) < 1e-6 && std::abs (takes[0].length - 32) < 0.05, "takes line up with the loop");
        // ---- punch
        st.engine.loopStart = 0; st.engine.loopEnd = 0; mc->recLoopA = 0; mc->recLoopB = 0;
        st.engine.punchIn = 32; st.engine.punchOut = 48; st.engine.recordStartSteps = 16;
        mc->take.assign ((size_t) (sr * 8.0), 0.1f);
        const auto c2 = st.project.clips.size();
        mc->commitTake (2);
        check (st.project.clips.size() == c2 + 1 && std::abs (st.project.clips.back().start - 32) < 1e-6 && std::abs (st.project.clips.back().length - 16) < 0.05, "punch keeps only bars 3-4");
        // ---- pads panel opens with F2
        mc->keyPressed (KeyPress (KeyPress::F2Key), mc.get());
        check (mc->padsPanel.isVisible(), "F2 opens the drum pads");
        auto img = mc->createComponentSnapshot (mc->getLocalBounds());
        File f ("/tmp/app.png"); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (img, o);
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
