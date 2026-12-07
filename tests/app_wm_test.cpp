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
int main()
{
    auto home = File ("/tmp/zs_home_wm"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    auto proj = File ("/tmp/zs_wm_proj.zsp"); proj.deleteFile();
    {
        auto mc = std::make_unique<MainComponent>();
        mc->setSize (1600, 1000); pump (300);
        mc->start.setVisible (false);
        auto& wm = mc->workspace.wm;
        check (mc->browserPanel.isDocked() && mc->browserPanel.getDock() == DockSide::Left && mc->browserPanel.isVisible() && mc->browser.isShowing() == mc->browserPanel.isShowing(), "the browser is a window docked on the left");
        check (mc->playlist.getX() > mc->browserPanel.getRight(), "the Playlist sits next to it");
        check (wm.all().size() == 12, "12 windows are managed (" + String ((int) wm.all().size()) + ")");
        // the WINDOW menu and its commands
        check (mc->getMenuBarNames().contains ("WINDOW"), "WINDOW menu");
        int found = 0; for (auto& c : mc->allCommands()) if (c.name == "Next window" || c.name == "Production" || c.name == "Save current layout as a workspace..." || c.name.startsWith ("Mixer")) ++found;
        check (found >= 4, "window commands are in the command search (" + String (found) + ")");
        check (MainComponent::defaultMenuKey (1730) == KeyPress ('`', ModifierKeys::commandModifier, 0), "Cmd+` switches windows");
        // toggling windows from the menu
        mc->menuItemSelected (33, 0);
        check (mc->mixerPanel.isOpen() && mc->mixerPanel.isVisible(), "F9 opens the Mixer");
        mc->menuItemSelected (34, 0);
        check (! mc->browserPanel.isOpen() && mc->playlist.getX() < 20, "Alt+F8 closes the browser and the Playlist takes the space");
        mc->menuItemSelected (34, 0);
        check (mc->browserPanel.isOpen() && mc->browserPanel.isDocked(), "and brings it back docked");
        // workspaces
        mc->menuItemSelected (1501, 0);    // Beat Making
        check (mc->rackPanel.getDock() == DockSide::Top && mc->pianoPanel.getDock() == DockSide::Bottom && mc->padsPanel.isOpen() && mc->currentWorkspace == "Beat Making", "Beat Making workspace from the menu");
        mc->menuItemSelected (1740 + 2, 0);  // dock the front window right
        auto* f = mc->frontPanel();
        check (f != nullptr && f->getDock() == DockSide::Right, "dock the front window from the WINDOW menu (" + (f ? f->title : String ("none")) + ")");
        mc->saveCustomWorkspace ("My beats");
        check (mc->customWorkspaceNames().contains ("My beats"), "save a custom workspace");
        mc->menuItemSelected (1506, 0);    // Minimal
        check (! mc->rackPanel.isOpen() && ! mc->pianoPanel.isOpen(), "Minimal workspace");
        mc->applyWorkspace ("My beats");
        check (mc->rackPanel.getDock() == DockSide::Top && f != nullptr && f->getDock() == DockSide::Right, "custom workspace comes back exactly");
        // export / import
        auto wf = File ("/tmp/zs_ws_export.zsworkspace"); wf.deleteFile();
        mc->customWorkspace ("My beats")->writeTo (wf);
        check (mc->importWorkspace (wf) && mc->customWorkspaceNames().contains ("My beats 2"), "import a workspace file (name made unique)");
        check (! mc->importWorkspace (File ("/tmp/nope.zsworkspace")), "a bad file is refused");
        // ---- the sampler as a window

        {
            auto& st = mc->st;
            auto smp = File ("/tmp/zs_wm_808.wav");
            { AudioBuffer<float> b (1, 4800); b.clear(); WavAudioFormat w; smp.deleteFile(); std::unique_ptr<AudioFormatWriter> x (w.createWriterFor (new FileOutputStream (smp), 48000, 1, 16, {}, 0)); x->writeFromAudioSampleBuffer (b, 0, 4800); }
            st.addChannel (AppState::makeSampler (smp));
            const int c = (int) st.project.channels.size() - 1;
            mc->rack.openSettings (c);
            check (mc->samplerPanel.isOpen() && mc->samplerEditor != nullptr && mc->samplerPanel.subtitle == st.project.channels[(size_t) c].name, "clicking a sample channel opens the Sampler window");
            mc->workspace.wm.dock (mc->samplerPanel, DockSide::Right);
            check (mc->samplerPanel.isDocked() && mc->samplerEditor->isShowing() == mc->samplerPanel.isShowing(), "the Sampler can be docked");
            st.edit ([c] (Project& p) { p.channels.erase (p.channels.begin() + c); }, true);
            pump (500);
            check (! mc->samplerPanel.isOpen() && mc->samplerEditor == nullptr, "deleting the channel closes its Sampler window");
        }
        // ---- the window layout is saved with the project
        mc->applyWorkspace ("Sound Design");
        mc->pianoPanel.minimise();
        mc->st.project.file = proj;
        check (ProjectIO::save (mc->st, proj), "save project");
        check (proj.loadFileAsString().contains ("<Workspace"), "the project file holds its window layout");
        mc->applyWorkspace ("Minimal");
        mc->st.dirty = false;
        mc->openFile (proj); pump (300);
        check (mc->browserPanel.isDocked() && mc->pianoPanel.isMinimised() && mc->rackPanel.isOpen() && mc->keysPanel.isOpen(), "opening the project restores its windows");
        mc->st.projectLayouts = false;
        mc->applyWorkspace ("Minimal"); mc->st.dirty = false;
        mc->openFile (proj); pump (300);
        check (! mc->rackPanel.isOpen(), "unless that option is off");
        mc->st.projectLayouts = true;
        // ---- settings survive a restart
        mc->menuItemSelected (1750, 0);
        check (! WindowMotion::enabled && ! mc->st.windowAnimations, "window animations can be switched off");
        mc->menuItemSelected (1751, 0);
        check (tok::reducedMotion && ! Glide::enabled, "reduce motion turns off animations and smooth scrolling");
        mc->menuItemSelected (1751, 0); mc->menuItemSelected (1750, 0);
        mc->applyWorkspace ("Production");
        mc->rackPanel.setPinned (true);
    }
    {
        auto mc = std::make_unique<MainComponent>();
        mc->setSize (1600, 1000); pump (400);
        check (mc->mixerPanel.isDocked() && mc->mixerPanel.getDock() == DockSide::Bottom && mc->rackPanel.isPinned(), "windows come back where they were after restarting the app");
        check (mc->customWorkspaceNames().contains ("My beats"), "custom workspaces are kept");
        check (WindowMotion::enabled && ! tok::reducedMotion, "motion settings kept");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
