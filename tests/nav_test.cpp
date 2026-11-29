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
static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static MouseEvent mev (Component& c, Point<float> p, ModifierKeys m, int clicks = 1)
{
    return MouseEvent (Desktop::getInstance().getMainMouseSource(), p, m, 1.0f, 0, 0, 0, 0, &c, &c, Time::getCurrentTime(), p, Time::getCurrentTime(), clicks, false);
}
int main()
{
    auto home = File ("/tmp/zs_home_nav"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    Glide::enabled = false;     // scroll jumps (no animation) so the test can read positions straight away
    auto mc = std::make_unique<MainComponent>();
    mc->setSize (1500, 950); pump (300); mc->start.setVisible (false);
    auto& st = mc->st;
    // a long song: a pattern clip out at bar 60, and a 4-bar pattern with notes reaching bar 4
    st.edit ([] (Project& p)
    {
        p.patterns[0].lengthSteps = 64;
        auto& v = p.patterns[0].forChannel (0); v.clear();
        v.push_back (mkNote (40, 0, 4, 0.8f)); v.push_back (mkNote (84, 60, 4, 0.8f));
        Clip c; c.kind = Clip::PatternClip; c.pattern = 0; c.track = 0; c.start = 0; c.length = 64; p.clips.push_back (c);
        Clip d = c; d.start = 16 * 60; p.clips.push_back (d);
    }, true);
    st.selectChannel (0);
    // ---------------------------------------------------------------- Playlist
    auto& pl = mc->playlist;
    check (pl.hbar.isVisible() && pl.vbar.isVisible() && pl.hbar.getWidth() > 300 && pl.vbar.getHeight() > 100, "Playlist has visible horizontal and vertical scrollbars");
    pl.updateScrollbars();
    check (pl.hbar.getMaximumRangeLimit() >= st.project.songLengthSteps(), "the scrollbar covers the whole song (" + String (pl.hbar.getMaximumRangeLimit(), 0) + " steps)");
    pl.hbar.setCurrentRangeStart (500, sendNotificationSync);
    check (std::abs (pl.scrollX - 500) < 1, "dragging the scrollbar moves the view (" + String (pl.scrollX, 1) + ")");
    pl.scrollX = 0; pl.updateScrollbars();
    // Shift + wheel scrolls sideways
    const double sx0 = pl.scrollX;
    pl.mouseWheelMove (mev (pl, { 600, 300 }, ModifierKeys::shiftModifier), MouseWheelDetails { 0, -0.5f, false, false, false });
    pump (50);
    check (pl.scrollX > sx0, "Shift + mouse wheel scrolls sideways (" + String (pl.scrollX, 1) + ")");
    // middle-button drag pans
    pl.scrollX = 100; pl.updateScrollbars();
    const auto nClips = st.project.clips.size();
    pl.mouseDown (mev (pl, { 700, 300 }, ModifierKeys::middleButtonModifier));
    pl.mouseDrag (mev (pl, { 600, 300 }, ModifierKeys::middleButtonModifier));
    pl.mouseUp (mev (pl, { 600, 300 }, {}));
    check (pl.scrollX > 100 && ! pl.panning && st.project.clips.size() == nClips, "middle-button drag pans the view and edits nothing (" + String (pl.scrollX, 1) + " clips " + String ((int) st.project.clips.size()) + " pan " + String ((int) pl.panning) + ")");
    // zoom keeps the spot under the mouse
    {
        const float mx = 800; const double under = pl.xToStep (mx);
        pl.zoomAt (2.0f, mx); pump (50);
        check (std::abs (pl.xToStep (mx) - under) < 1.0, "zooming keeps the bar under the mouse in place");
    }
    // fit the whole song
    mc->menuItemSelected (1781, 0);
    check (pl.scrollX == 0 && pl.stepToX (st.project.songLengthSteps()) <= pl.gridBounds().getRight(), "Fit song shows the whole arrangement");
    // follow playback
    st.followPlayback = true;
    pl.pxPerStep = 20; pl.scrollX = 0; pl.updateScrollbars();
    st.engine.songMode = true; st.engine.playing = true; st.engine.position = 900;
    pl.timerCallback();
    check (pl.scrollX > 800, "follow playback: the view pages along with the playhead");
    st.followPlayback = false; pl.scrollX = 0; st.engine.position = 1200; pl.timerCallback();
    check (pl.scrollX == 0, "follow can be turned off");
    st.engine.playing = false;
    mc->menuItemSelected (1782, 0);
    check (pl.scrollX > 1000, "Jump to playhead (Home)");
    // ---------------------------------------------------------------- Piano Roll
    mc->pianoPanel.showAt (mc->defaultRect (1)); pump (50);
    auto& pr = mc->piano;
    check (pr.hbar.isVisible() && pr.vbar.isVisible() && pr.hbar.getWidth() > 200 && pr.vbar.getHeight() > 100, "Piano Roll has visible horizontal and vertical scrollbars");
    pr.updateScrollbars();
    check (pr.hbar.getMaximumRangeLimit() >= 64 && std::abs (pr.vbar.getMaximumRangeLimit() - 128) < 0.1, "they cover the pattern and all 128 notes");
    pr.vbar.setCurrentRangeStart (127 - 100, sendNotificationSync);
    check (pr.topPitch == 100, "dragging the vertical scrollbar moves up/down the keys");
    pr.hbar.setCurrentRangeStart (32, sendNotificationSync);
    check (std::abs (pr.scrollX - 32) < 0.01, "dragging the horizontal scrollbar moves through the pattern");
    pr.scrollX = 0;
    pr.mouseWheelMove (mev (pr, { 500, 300 }, ModifierKeys::shiftModifier), MouseWheelDetails { 0, -0.5f, false, false, false }); pump (50);
    check (pr.scrollX > 0, "Shift + wheel scrolls the Piano Roll sideways");
    const int top0 = pr.topPitch;
    pr.mouseWheelMove (mev (pr, { 500, 300 }, {}), MouseWheelDetails { 0, -0.5f, false, false, false });
    check (pr.topPitch < top0, "the wheel scrolls up and down the keys");
    const auto nNotes = pr.notes().size();
    pr.mouseDown (mev (pr, { 600, 300 }, ModifierKeys::middleButtonModifier));
    pr.mouseDrag (mev (pr, { 500, 340 }, ModifierKeys::middleButtonModifier));
    pr.mouseUp (mev (pr, { 500, 340 }, {}));
    check (pr.notes().size() == nNotes && ! pr.panning, "middle-button drag pans the Piano Roll without drawing notes");
    mc->menuItemSelected (1783, 0);
    check (pr.stepToX (64) <= pr.gridArea().getRight() + 1 && pr.pitchToY (84) >= pr.gridArea().getY() - 1 && pr.pitchToY (40) <= pr.gridArea().getBottom(), "Fit notes shows every note (lowest 40, highest 84) " + String (pr.stepToX (64)) + " " + pr.gridArea().toString() + " y84=" + String (pr.pitchToY (84)) + " y40=" + String (pr.pitchToY (40)) + " row=" + String (pr.rowH) + " top=" + String (pr.topPitch));
    // zoom around the mouse
    {
        const float mx = 600; const double under = pr.xToStep (mx);
        pr.mouseWheelMove (mev (pr, { mx, 300 }, ModifierKeys::commandModifier), MouseWheelDetails { 0, 0.5f, false, false, false }); pump (100);
        check (std::abs (pr.xToStep (mx) - under) < 0.5, "Cmd + wheel zooms around the mouse");
    }
    // ---------------------------------------------------------------- Channel Rack: long patterns get a step scrollbar
    mc->rackPanel.showAt (mc->defaultRect (0)); mc->rackPanel.setSize (700, 400); pump (50);
    auto& rack = mc->rack;
    st.edit ([] (Project& p) { p.patterns[0].lengthSteps = 128; }, false);
    rack.resized(); rack.syncScrollbars();
    check (rack.stepBar.isVisible(), "a long pattern shows a step scrollbar in the Channel Rack");
    rack.stepBar.setCurrentRangeStart (64, sendNotificationSync);
    check (rack.firstStep == 64, "dragging it shows the later steps (" + String (rack.firstStep) + ")");
    st.edit ([] (Project& p) { p.patterns[0].lengthSteps = 16; }, false);
    rack.resized(); rack.syncScrollbars();
    check (! rack.stepBar.isVisible(), "no scrollbar when everything fits");
    // ---------------------------------------------------------------- Mixer
    check (mc->mixer.viewport.isHorizontalScrollBarShown(), "the Mixer scrolls sideways with a scrollbar");
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
