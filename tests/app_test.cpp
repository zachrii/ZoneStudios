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
        // ---- commands, search, shortcuts
        auto cmds = mc->allCommands();
        auto find = [&] (const String& name) { for (auto& c : cmds) if (c.name == name) return c; return CommandInfo(); };
        check (cmds.size() > 150, "command list covers every menu item (" + String ((int) cmds.size()) + ")");
        check (find ("Export song / stems...").id == "menu:4" && find ("Export song / stems...").defaultKey == KeyPress ('e', ModifierKeys::commandModifier, 0), "Export has Cmd/Ctrl+E");
        check (find ("Add Zone Vocoder to the selected mixer track").run != nullptr, "effects are commands too");
        mc->openPalette();
        check (mc->palette.isVisible(), "Cmd+/ opens the command search");
        mc->palette.input.setText ("metro", true); MessageManager::getInstance()->runDispatchLoopUntil (30);
        check (! mc->palette.shown.empty() && mc->palette.shown[0].name.containsIgnoreCase ("metronome"), "typing 'metro' finds the metronome (" + (mc->palette.shown.empty() ? String() : mc->palette.shown[0].name) + ")");
        mc->palette.input.setText ("exp stem", true); MessageManager::getInstance()->runDispatchLoopUntil (30);
        check (! mc->palette.shown.empty() && mc->palette.shown[0].id == "menu:4", "'exp stem' finds Export song / stems");
        mc->palette.input.setText ("act:fx:vocoder", true); MessageManager::getInstance()->runDispatchLoopUntil (30);
        mc->palette.input.setText ("vocoder", true); MessageManager::getInstance()->runDispatchLoopUntil (30);
        const bool metro0 = st.engine.metronome;
        mc->palette.input.setText ("metronome on", true); MessageManager::getInstance()->runDispatchLoopUntil (30);
        mc->palette.handleKey (KeyPress (KeyPress::returnKey));
        check (st.engine.metronome != metro0 && ! mc->palette.isVisible(), "Enter runs the command and closes the search");
        check (mc->runShortcut (KeyPress ('/', ModifierKeys::commandModifier, 0)) && mc->palette.isVisible(), "Cmd+/ shortcut opens it");
        mc->palette.handleKey (KeyPress (KeyPress::escapeKey));
        check (! mc->palette.isVisible(), "Esc closes it");
        // remap: Channel Rack to J
        mc->rackPanel.setVisible (false);
        mc->keymap.set ("menu:31", KeyPress ('j'));
        check (mc->runShortcut (KeyPress ('j')) && mc->rackPanel.isVisible(), "custom shortcut J opens the Channel Rack");
        mc->rackPanel.setVisible (false);
        check (! (mc->runShortcut (KeyPress (KeyPress::F6Key)) && mc->rackPanel.isVisible()), "the old F6 no longer does");
        // menus show the new key
        auto view = mc->getMenuForIndex (4, "VIEW"); String shown;
        for (PopupMenu::MenuItemIterator it (view); it.next();) if (it.getItem().itemID == 31) shown = it.getItem().shortcutKeyDescription;
        check (shown == KeyMap::describe (KeyPress ('j')), "the VIEW menu shows the new key (" + shown + ")");
        // conflict: give R (record) to the Mixer -> record loses it
        {
            ShortcutEditor se (mc->keymap, [&] { return mc->allCommands(); });
            se.assign ("menu:33", KeyPress ('r'));
            check (! mc->keymap.keyFor ("act:record", KeyPress ('r')).isValid() && se.conflict.contains ("Record"), "conflicts: the old owner loses the key (" + se.conflict + ")");
        }
        // saved for next time
        KeyMap again; 
        check (again.keyFor ("menu:31", {}) == KeyPress ('j') && again.keyFor ("menu:33", {}) == KeyPress ('r'), "shortcuts are saved");
        {
            st.selectedMixer = 5; const auto before = st.firstEmptySlot (5);
            mc->keymap.set ("act:fx:bitcrush", KeyPress ('b', ModifierKeys::altModifier, 0));
            check (mc->runShortcut (KeyPress ('b', ModifierKeys::altModifier, 0)) && st.firstEmptySlot (5) != before, "a shortcut given to an effect adds it");
        }
        mc->keymap.resetAll();
        check (mc->keymap.keyFor ("act:record", KeyPress ('r')) == KeyPress ('r'), "reset all restores defaults");
        // ---- smooth zoom anchored at the mouse
        {
            auto& pl = mc->playlist;
            pl.setZoom (6.0f);
            const float mx = pl.gridBounds().getX() + 400.0f;
            const double under = pl.xToStep (mx);
            MouseWheelDetails w {}; w.deltaY = 0.5f;
            auto src = Desktop::getInstance().getMainMouseSource();
            MouseEvent ev (src, { mx, 300.0f }, ModifierKeys (ModifierKeys::commandModifier), 1, 0,0,0,0, &pl, &pl, Time::getCurrentTime(), { mx, 300.0f }, Time::getCurrentTime(), 1, false);
            pl.mouseWheelMove (ev, w);
            MessageManager::getInstance()->runDispatchLoopUntil (25);
            const float mid = pl.pxPerStep;
            MessageManager::getInstance()->runDispatchLoopUntil (600);
            check (mid > 6.0f && mid < 7.19f, "zoom animates through in-between values (" + String (mid, 2) + ")");
            check (std::abs (pl.pxPerStep - 7.2f) < 0.01f, "...and lands on the target (" + String (pl.pxPerStep, 2) + ")");
            check (std::abs (pl.xToStep (mx) - under) < 0.05, "the bar under the mouse stays under the mouse (" + String (under, 2) + " -> " + String (pl.xToStep (mx), 2) + ")");
            Glide::enabled = false;
            pl.mouseWheelMove (ev, w);
            check (std::abs (pl.pxPerStep - 8.64f) < 0.01f, "smooth scrolling off: zoom is instant");
            Glide::enabled = true;
            // scrolling glides too
            const double x0 = pl.scrollX;
            MouseWheelDetails h {}; h.deltaX = -0.5f;
            MouseEvent ev2 (src, { mx, 300.0f }, ModifierKeys(), 1, 0,0,0,0, &pl, &pl, Time::getCurrentTime(), { mx, 300.0f }, Time::getCurrentTime(), 1, false);
            pl.mouseWheelMove (ev2, h);
            MessageManager::getInstance()->runDispatchLoopUntil (20);
            const double xm = pl.scrollX;
            MessageManager::getInstance()->runDispatchLoopUntil (600);
            check (xm > x0 && xm < pl.scrollX && std::abs (pl.scrollX - (x0 + 100.0 / pl.pxPerStep)) < 0.05, "horizontal scroll glides to the right place");
        }
        auto img = mc->createComponentSnapshot (mc->getLocalBounds());
        mc->openPalette(); mc->palette.input.setText ("add", true); MessageManager::getInstance()->runDispatchLoopUntil (30);
        auto pimg = mc->createComponentSnapshot (mc->palette.getBounds());
        { File pf ("/tmp/palette.png"); pf.deleteFile(); FileOutputStream po (pf); PNGImageFormat().writeImageToStream (pimg, po); }
        { ShortcutEditor se (mc->keymap, [&] { return mc->allCommands(); }); se.setBounds (0, 0, 720, 560); auto si = se.createComponentSnapshot (se.getLocalBounds()); File sf ("/tmp/shortcuts.png"); sf.deleteFile(); FileOutputStream so (sf); PNGImageFormat().writeImageToStream (si, so); }
        File f ("/tmp/app.png"); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (img, o);
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
