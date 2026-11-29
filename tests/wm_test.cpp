#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#define private public
#include "Windows.h"
#undef private
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static String R (Rectangle<int> r) { return r.toString(); }
struct Area : public Component { WindowManager wm { *this }; void resized() override { wm.layout(); } };
int main()
{
    ScopedJuceInitialiser_GUI init;
    Area area; Component centre; area.addAndMakeVisible (centre);
    area.wm.centre = &centre;
    Component ca, cb, cc, cd;
    FloatingPanel a ("Browser", 0), b ("Mixer", 0), c ("Channel Rack", 0), d ("Piano Roll", 0);
    a.setContent (&ca); b.setContent (&cb); c.setContent (&cc); d.setContent (&cd);
    for (auto* p : { &a, &b, &c, &d }) area.wm.add (*p, p == &a ? "browser" : p == &b ? "mixer" : p == &c ? "rack" : "piano");
    int changes = 0; area.wm.onChanged = [&] { ++changes; };
    area.setBounds (0, 0, 1400, 900);
    check (centre.getBounds() == Rectangle<int> (4, 4, 1392, 892), "nothing docked: the Playlist fills the workspace " + R (centre.getBounds()));

    // ---- floating windows
    c.showAt ({ 100, 100, 600, 400 });
    check (c.isOpen() && c.isVisible() && c.getBounds() == Rectangle<int> (100, 100, 600, 400), "showAt opens a floating window where asked");
    c.showAt ({ 0, 0, 10, 10 });
    check (c.getBounds() == Rectangle<int> (100, 100, 600, 400), "and it remembers its place after that");
    c.place ({ 5000, 5000, 600, 400 }, true);
    check (area.getLocalBounds().intersects (c.getBounds()) && c.getY() <= 900 - FloatingPanel::titleH, "a window put off-screen is pulled back so its title bar can be grabbed " + R (c.getBounds()));
    c.place ({ 100, 100, 600, 400 }, true);
    check (c.border->isVisible() && c.border->getBorderThickness().getLeft() == 5, "resizable from every edge and corner (5px border)");

    // ---- docking
    area.wm.dock (a, DockSide::Left); area.wm.setDockSize (DockSide::Left, 260);
    check (a.isDocked() && a.isVisible() && a.getBounds() == Rectangle<int> (0, 0, 260, 900), "dock left " + R (a.getBounds()));
    check (centre.getX() >= 265 && centre.getRight() <= 1400, "Playlist shrinks to the space left " + R (centre.getBounds()));
    area.wm.dock (b, DockSide::Bottom);
    check (b.getBottom() == 900 && b.getX() == 0 && b.getWidth() == 1400 && centre.getBottom() < b.getY(), "dock bottom spans the width " + R (b.getBounds()));
    check (a.getBottom() <= b.getY(), "left dock sits above the bottom dock");
    area.wm.dock (d, DockSide::Left);
    auto& L = area.wm.sides[(int) DockSide::Left];
    check (L.tabs.isVisible() && L.active == &d && d.isVisible() && ! a.isVisible() && a.isOpen(), "a second window on the same side becomes a tab");
    area.wm.activate (&a);
    check (a.isVisible() && ! d.isVisible() && a.getY() == WindowManager::tabH, "clicking a tab switches to it");
    area.wm.setDockSize (DockSide::Left, 400);
    check (a.getWidth() == 400 && centre.getX() >= 405, "dragging the divider resizes the dock " + R (a.getBounds()));
    area.wm.setDockSize (DockSide::Left, 5000);
    check (a.getWidth() <= 1400 * 3 / 4, "dock can't swallow the Playlist");
    area.wm.setDockSize (DockSide::Left, 260);
    a.closeNow();
    check (! a.isOpen() && d.isVisible() && L.active == &d && ! L.tabs.isVisible(), "closing a tab shows the other one");
    a.showAt ({});
    check (a.isOpen() && a.isVisible() && L.active == &a, "reopening a docked window brings its tab back");
    area.wm.floatPanel (d, { 300, 200, 500, 300 });
    check (! d.isDocked() && d.getBounds() == Rectangle<int> (300, 200, 500, 300) && d.isVisible(), "undock: floats again");

    // ---- dock targets (what the drop preview shows while dragging)
    Rectangle<int> pv;
    const auto cb0 = area.wm.centreBounds();
    check (area.wm.dockTargetAt ({ cb0.getRight() - 10, cb0.getCentreY() }, c, &pv) == DockSide::Right && ! pv.isEmpty(), "dragging to the right edge offers to dock right");
    check (area.wm.dockTargetAt (cb0.getCentre(), c, &pv) == DockSide::None, "in the middle it just floats");
    check (area.wm.dockTargetAt ({ 100, 10 }, c, &pv) == DockSide::Left && pv == L.region, "over a dock's top it offers to join as a tab");
    area.wm.showPreview (DockSide::Right, { 10, 10, 100, 100 });
    check (area.wm.previewShowing(), "the dock preview is drawn");
    area.wm.hidePreview();

    // ---- snapping
    auto s1 = area.wm.snap (c, { cb0.getX() + 6, 300, 400, 300 });
    check (s1.getX() == cb0.getX(), "snaps to the workspace edge within 10px");
    auto s2 = area.wm.snap (c, { 300 + 500 + 7, 205, 400, 300 });
    check (s2.getX() == 800 && s2.getY() == 200, "snaps to another window's edge " + R (s2));
    auto s3 = area.wm.snap (c, { 650, 450, 400, 300 });
    check (s3 == Rectangle<int> (650, 450, 400, 300), "no snapping when far from edges");

    // ---- z-order, always on top
    c.setPinned (true);
    d.raise();
    check (area.getIndexOfChildComponent (&c) > area.getIndexOfChildComponent (&d), "an always-on-top window stays above a window brought to front");
    check (! d.isFrontPanel() || ! d.getBounds().intersects (c.getBounds()), "front-window detection respects pinned windows");
    c.setPinned (false);

    // ---- minimise / maximise
    d.minimise();
    check (d.isMinimised() && ! d.isVisible() && area.wm.trayShowing(), "minimise hides it into the tray");
    d.restore();
    check (! d.isMinimised() && d.isVisible() && ! area.wm.trayShowing(), "restore from the tray");
    d.toggleMaximise();
    check (d.isMaximised() && d.getBounds() == area.getLocalBounds() && ! d.border->isVisible(), "maximise fills the workspace (no resize border)");
    d.toggleMaximise();
    check (! d.isMaximised() && d.getBounds() == Rectangle<int> (300, 200, 500, 300), "restore goes back to the same place");
    b.toggleMaximise();
    check (b.isMaximised() && ! b.isDocked() && b.getBounds() == area.getLocalBounds(), "a docked window can be maximised");
    b.toggleMaximise();
    check (b.isDocked() && b.getDock() == DockSide::Bottom && ! b.isMaximised(), "and restored back into its dock");

    // ---- save / restore
    c.setPinned (true); d.minimise();
    auto x = area.wm.toXml();
    const auto aB = a.getBounds(), cB = c.getBounds();
    area.wm.applyPreset ("Minimal");
    check (! a.isOpen() && ! b.isOpen() && ! c.isOpen() && ! d.isOpen(), "Minimal workspace: only the Playlist");
    area.wm.fromXml (*x);
    check (a.isDocked() && a.getDock() == DockSide::Left && a.getBounds() == aB && b.getDock() == DockSide::Bottom, "layout restores docks and sizes");
    check (c.isOpen() && c.isPinned() && c.getBounds() == cB && d.isMinimised() && area.wm.trayShowing(), "and floating positions, always-on-top, minimised");
    // 2.x layouts (title + bounds + visible)
    XmlElement old ("auto"); old.setAttribute ("browser", true);
    auto* e = old.createNewChildElement ("P"); e->setAttribute ("name", "Channel Rack"); e->setAttribute ("bounds", "40 40 700 380"); e->setAttribute ("visible", true);
    area.wm.fromXml (old);
    check (c.isOpen() && ! c.isDocked() && c.getBounds() == Rectangle<int> (40, 40, 700, 380), "reads the window layouts saved by 2.x");

    // ---- presets
    check (area.wm.applyPreset ("Beat Making"), "Beat Making preset");
    check (a.getDock() == DockSide::Left && c.getDock() == DockSide::Top && d.getDock() == DockSide::Bottom && ! b.isOpen(), "Beat Making: browser left, rack on top, piano roll below");
    check (area.wm.applyPreset ("Production") && b.getDock() == DockSide::Bottom && c.isOpen() && ! c.isDocked() && ! d.isOpen(), "Production: mixer docked, rack floating");
    for (auto& n : WindowManager::builtInPresets()) check (area.wm.presetXml (n) != nullptr && WindowManager::presetBlurb (n).isNotEmpty(), "preset exists: " + n);

    // ---- switching
    area.wm.current = nullptr;
    StringArray seen;
    for (int i = 0; i < 4; ++i) { area.wm.cycle (1); seen.addIfNotAlreadyThere (area.wm.current->id); }
    check (seen.size() == (int) area.wm.openPanels().size(), "next-window goes through every open window (" + seen.joinIntoString (",") + ")");

    // ---- resizing the main window keeps everything reachable
    c.place ({ 1100, 700, 280, 180 }, true);
    area.setBounds (0, 0, 800, 600);
    check (area.getLocalBounds().intersects (c.getBounds()) && c.getY() <= 600 - FloatingPanel::titleH, "shrinking the main window pulls windows back in " + R (c.getBounds()));

    // ---- speed: layout is cheap (runs on every resize / divider drag)
    const double t0 = Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 200; ++i) { area.wm.setDockSize (DockSide::Bottom, 200 + i); }
    const double per = (Time::getMillisecondCounterHiRes() - t0) / 200.0;
    check (per < 2.0, "relayout while dragging a divider: " + String (per, 3) + " ms");

    // ---- close warning hook
    c.closeWarning = [] { return String(); };
    c.requestClose();
    check (! c.isOpen(), "close with no warning closes straight away");
    check (changes > 10, "the app is told whenever windows change (" + String (changes) + ")");
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
