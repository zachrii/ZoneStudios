// Zone Studios - window management: floating / docked / tabbed / minimised / popped-out windows, snapping,
// workspace presets. Everything here runs on the message thread and never touches the audio lock.
#pragma once
#include "Art.h"

namespace zs
{

enum class DockSide { None = 0, Left, Right, Top, Bottom };
inline String dockName (DockSide s) { const char* n[] = { "float", "left", "right", "top", "bottom" }; return n[(int) s]; }
inline DockSide dockFromName (const String& s) { for (int i = 1; i <= 4; ++i) if (s == dockName ((DockSide) i)) return (DockSide) i; return DockSide::None; }

// window open / close / minimise / maximise animations. They are cosmetic only: a window's state (open, bounds,
// docked...) changes immediately, the animation just draws the way there. Off = everything snaps instantly.
struct WindowMotion
{
    static inline bool enabled = true;
    static bool active (const Component& c) { return enabled && tok::motionAllowed() && c.isShowing(); }
    static void moveTo (Component& c, Rectangle<int> r)
    {
        if (active (c) && c.getBounds() != r) Desktop::getInstance().getAnimator().animateComponent (&c, r, 1.0f, tok::motionNormal, false, 1.0, 0.0);
        else { Desktop::getInstance().getAnimator().cancelAnimation (&c, false); c.setBounds (r); }
    }
    static void appear (Component& c)
    {
        const bool anim = enabled && tok::motionAllowed() && c.getParentComponent() != nullptr && c.getParentComponent()->isShowing();
        c.setVisible (true);
        if (anim) { c.setAlpha (0.0f); Desktop::getInstance().getAnimator().animateComponent (&c, c.getBounds(), 1.0f, tok::motionFast, false, 1.0, 0.0); }
        else c.setAlpha (1.0f);
    }
    static void disappear (Component& c)
    {
        if (active (c)) Desktop::getInstance().getAnimator().fadeOut (&c, tok::motionFast);   // hides it now, fades a snapshot
        else c.setVisible (false);
    }
};

class WindowManager;

// a window that lives inside the main window: drag it, resize it from any edge, dock it, tab it, pop it out
class FloatingPanel : public Component
{
public:
    FloatingPanel (const String& titleText, int iconId) : title (titleText), icon (iconId)
    {
        for (auto* b : { &pinB, &minB, &maxB, &closeB }) addAndMakeVisible (b);
        closeB.onClick = [this] { requestClose(); };
        maxB.onClick = [this] { toggleMaximise(); };
        minB.onClick = [this] { minimise(); };
        pinB.onClick = [this] { setPinned (! pinned); };
        setHelp (closeB, "Close this window (it remembers where it was)"); setHelp (maxB, "Maximise / restore (or double-click the title bar)");
        setHelp (minB, "Minimise - it waits in the tray at the bottom of the workspace"); setHelp (pinB, "Always on top: keep this window above the others");
        constrainer.setMinimumSize (minW, minH);
        constrainer.setMinimumOnscreenAmounts (titleH, 80, 40, 80);
        border = std::make_unique<ResizableBorderComponent> (this, &constrainer);
        border->setBorderThickness (BorderSize<int> (5));
        addAndMakeVisible (*border);
        setOpaque (true);
        addMouseListener (this, true);     // any click inside brings the window forward
        setWantsKeyboardFocus (false);
    }
    ~FloatingPanel() override;

    void setContent (Component* c)
    {
        if (content != nullptr && content != c)
        {
            if (popout != nullptr) popout->setContentNonOwned (nullptr, false);
            else removeChildComponent (content);
        }
        content = c;
        if (c != nullptr) { if (popout != nullptr) popout->setContentNonOwned (c, true); else addAndMakeVisible (c); }
        resized();
    }
    Component* getContent() const { return content; }
    std::function<void()> onClose;
    // return a message to ask "close anyway?" first (e.g. something isn't kept yet); empty = close straight away
    std::function<String()> closeWarning;
    String title, subtitle, id;
    int icon;

    // ---- state
    bool isOpen() const { return open; }
    bool isDocked() const { return dock != DockSide::None; }
    DockSide getDock() const { return dock; }
    bool isPinned() const { return pinned; }
    bool isMinimised() const { return minimised; }
    bool isMaximised() const { return maximised; }
    bool isPoppedOut() const { return popout != nullptr; }
    Rectangle<int> floatingBounds() const { return isDocked() || maximised ? restoreBounds : getBounds(); }

    // ---- the calls the rest of the app uses
    void showAt (Rectangle<int> r);
    void place (Rectangle<int> r, bool visible);
    void toggleVisible (Rectangle<int> r) { if (open && ! minimised && isFrontPanel()) requestClose(); else showAt (r); }
    void requestClose();
    void closeNow();
    void minimise();
    void restore();
    void toggleMaximise();
    void setPinned (bool p);
    void raise();
    void popOut();
    void popIn();

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (tok::surface1); g.fillRect (r);
        auto bar = r.removeFromTop ((float) titleH);
        const bool front = isFrontPanel();
        if (tok::anaconda)
        {
            ColourGradient gr (front ? Colour (0xff4a0a14) : Colour (0xff3a0810), 0, 0, Colour (0xff160406), 0, (float) titleH, false);
            g.setGradientFill (gr); g.fillRect (bar);
            g.saveState(); g.reduceClipRegion (bar.toNearestInt()); art::tiledFill (g, 2, 0.18f); g.fillRect (bar); g.restoreState();
        }
        else if (tok::coil)
        {
            // the title is a tab that tapers off like a tail, not a bar across the window
            g.setColour (tok::surface0); g.fillRect (bar);
            const float tw = jmin (bar.getWidth() - 110.0f, GlyphArrangement::getStringWidth (tok::font (tok::fsTitle, true), title) + (subtitle.isNotEmpty() ? GlyphArrangement::getStringWidth (tok::font (tok::fsSmall), subtitle) + 10 : 0) + titleH + 22.0f), by = bar.getBottom(), ty = bar.getY() + 3;
            Path tab; tab.startNewSubPath (0, by); tab.lineTo (0, ty + 8); tab.quadraticTo (0, ty, 8, ty); tab.lineTo (tw, ty); tab.cubicTo (tw + 26, ty, tw + 22, by, tw + 74, by); tab.closeSubPath();
            g.setColour (front ? tok::surface3 : tok::surface2); g.fillPath (tab);
            if (front) { Path edge; edge.startNewSubPath (0, ty + 8); edge.quadraticTo (0, ty, 8, ty); edge.lineTo (tw, ty); edge.cubicTo (tw + 26, ty, tw + 22, by, tw + 74, by); ColourGradient eg (col::accent, 0, 0, col::accent.withAlpha (0.0f), tw + 74, 0, false); g.setGradientFill (eg); g.strokePath (edge, PathStrokeType (1.6f)); }
        }
        else { g.setColour (front ? tok::surface3 : tok::surface2); g.fillRect (bar); }
        g.setColour (front && ! tok::coil ? tok::accent : tok::border); g.fillRect (bar.removeFromBottom (1.0f).withTrimmedLeft (isDocked() ? 0.0f : 0.0f));
        auto ic = bar.removeFromLeft ((float) titleH).reduced (6);
        art::drawIcon (g, icon, ic, front ? tok::accent : tok::textMuted);
        g.setColour (front ? tok::text : tok::textMuted); g.setFont (tok::font (tok::fsTitle, true));
        const int buttons = (isDocked() ? 3 : 4) * (titleH - 4) + 8;
        g.drawText (title, bar.withTrimmedRight ((float) buttons).toNearestInt(), Justification::centredLeft, true);
        if (subtitle.isNotEmpty())
        {
            const float tw = GlyphArrangement::getStringWidth (tok::font (tok::fsTitle, true), title);
            g.setColour (tok::textFaint); g.setFont (tok::font (tok::fsSmall));
            g.drawText (subtitle, bar.withTrimmedLeft (tw + 10).withTrimmedRight ((float) buttons).toNearestInt(), Justification::centredLeft, true);
        }
        if (pinned) { g.setColour (tok::accent); g.fillEllipse (pinB.getBounds().toFloat().getCentreX() - 2.0f, 3.0f, 4.0f, 4.0f); }
    }
    void paintOverChildren (Graphics& g) override
    {
        g.setColour (isFrontPanel() && ! isDocked() ? tok::borderStrong : tok::border);
        g.drawRect (getLocalBounds(), 1);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop (titleH);
        const int bw = titleH - 4;
        closeB.setBounds (bar.removeFromRight (bw).reduced (3)); bar.removeFromRight (1);
        maxB.setBounds (bar.removeFromRight (bw).reduced (3)); bar.removeFromRight (1);
        minB.setBounds (bar.removeFromRight (bw).reduced (3)); bar.removeFromRight (1);
        pinB.setVisible (! isDocked());
        if (! isDocked()) pinB.setBounds (bar.removeFromRight (bw).reduced (3));
        if (content != nullptr && popout == nullptr) content->setBounds (r.reduced (1, 0).withTrimmedBottom (1));
        border->setBounds (getLocalBounds());
        border->setVisible (! isDocked() && ! maximised);
        border->toFront (false);
        for (auto* b : { &pinB, &minB, &maxB, &closeB }) b->toFront (false);
    }
    void mouseDown (const MouseEvent& e) override;
    void mouseDrag (const MouseEvent& e) override;
    void mouseUp (const MouseEvent& e) override;
    void mouseDoubleClick (const MouseEvent& e) override { if (e.eventComponent == this && e.y < titleH) toggleMaximise(); }
    bool isFrontPanel() const;
    void showMenu();
    void beginDragFrom (const MouseEvent& e);

    static constexpr int titleH = 28, minW = 320, minH = 160;

private:
    friend class WindowManager;
    void setOpen (bool o, bool animate);
    void setFloatBounds (Rectangle<int> r) { if (isDocked() || maximised) restoreBounds = r; else setBounds (r); }

    struct TitleButton : public Button
    {
        enum Kind { Close, Max, Min, Pin };
        explicit TitleButton (Kind k) : Button ({}), kind (k) { setMouseCursor (MouseCursor::PointingHandCursor); }
        Kind kind; bool* flag = nullptr;
        void paintButton (Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat();
            if (over || down) { g.setColour (kind == Close ? tok::danger.withAlpha (down ? 0.9f : 0.75f) : tok::surface4); g.fillRoundedRectangle (r, tok::radiusSm); }
            const Colour ink = over ? tok::text : tok::textMuted;
            g.setColour (ink);
            const float gs = jmin (r.getWidth(), r.getHeight()) * 0.42f;      // glyphs are square whatever the button's shape
            auto c = r.withSizeKeepingCentre (gs, gs);
            switch (kind)
            {
                case Close: g.drawLine (c.getX(), c.getY(), c.getRight(), c.getBottom(), 1.4f); g.drawLine (c.getRight(), c.getY(), c.getX(), c.getBottom(), 1.4f); break;
                case Max:   g.drawRoundedRectangle (c, 1.0f, 1.3f); break;
                case Min:   g.drawLine (c.getX(), c.getCentreY() + 2, c.getRight(), c.getCentreY() + 2, 1.4f); break;
                case Pin:
                {
                    const bool on = flag != nullptr && *flag;
                    Path p; p.addTriangle (c.getCentreX() - c.getWidth() * 0.4f, c.getY() + c.getHeight() * 0.25f, c.getCentreX() + c.getWidth() * 0.4f, c.getY() + c.getHeight() * 0.25f, c.getCentreX(), c.getY() + c.getHeight() * 0.7f);
                    g.setColour (on ? tok::accent : ink);
                    if (on) g.fillPath (p); else g.strokePath (p, PathStrokeType (1.2f));
                    g.drawLine (c.getCentreX(), c.getY() + c.getHeight() * 0.7f, c.getCentreX(), c.getBottom(), 1.2f);
                    break;
                }
            }
        }
    };
    TitleButton closeB { TitleButton::Close }, maxB { TitleButton::Max }, minB { TitleButton::Min }, pinB { TitleButton::Pin };
    Component* content = nullptr;
    ComponentBoundsConstrainer constrainer;
    std::unique_ptr<ResizableBorderComponent> border;
    WindowManager* wm = nullptr;
    DockSide dock = DockSide::None, dockBeforeMax = DockSide::None;
    bool open = false, pinned = false, minimised = false, maximised = false, wasPlaced = false;
    bool dragging = false, dragMoved = false;
    Rectangle<int> restoreBounds, dragStartBounds;
    Point<int> dragStartMouse;
    std::unique_ptr<DocumentWindow> popout;
    Rectangle<int> popoutBounds;    // screen coords, remembered
};

// ------------------------------------------------------------------------------------------------ the manager
class WindowManager
{
public:
    explicit WindowManager (Component& area) : ws (area)
    {
        preview.setInterceptsMouseClicks (false, false);
        ws.addChildComponent (preview);
        ws.addChildComponent (tray);
        for (int s = 1; s <= 4; ++s)
        {
            auto& sd = sides[s];
            sd.side = (DockSide) s;
            sd.divider.owner = this; sd.divider.side = (DockSide) s;
            sd.tabs.owner = this; sd.tabs.side = (DockSide) s;
            ws.addChildComponent (sd.divider); ws.addChildComponent (sd.tabs);
        }
        tray.owner = this;
    }

    Component* centre = nullptr;          // the Playlist: fills whatever the docked windows leave
    std::function<void()> onChanged;      // something about the windows changed (menus, saving)
    std::function<void (const String&)> notify;

    void add (FloatingPanel& p, const String& panelId)
    {
        p.id = panelId; p.wm = this;
        p.pinB.flag = &p.pinned;
        panels.push_back (&p);
        if (p.getParentComponent() != &ws) ws.addChildComponent (p);
    }
    const std::vector<FloatingPanel*>& all() const { return panels; }
    FloatingPanel* find (const String& panelId) const { for (auto* p : panels) if (p->id == panelId) return p; return nullptr; }

    // ---------------------------------------------------------------- docking
    struct Divider : public Component
    {
        WindowManager* owner = nullptr; DockSide side = DockSide::None; int startSize = 0;
        Divider() { setRepaintsOnMouseActivity (true); }
        void paint (Graphics& g) override
        {
            g.setColour (isMouseOverOrDragging() ? tok::accent.withAlpha (0.7f) : tok::border);
            auto r = getLocalBounds().toFloat();
            if (side == DockSide::Left || side == DockSide::Right) g.fillRect (r.withSizeKeepingCentre (isMouseOverOrDragging() ? 2.0f : 1.0f, r.getHeight()));
            else g.fillRect (r.withSizeKeepingCentre (r.getWidth(), isMouseOverOrDragging() ? 2.0f : 1.0f));
        }
        void mouseDown (const MouseEvent&) override { startSize = owner->sides[(int) side].size; }
        void mouseDrag (const MouseEvent& e) override
        {
            const auto d = e.getOffsetFromDragStart();
            int delta = 0;
            switch (side) { case DockSide::Left: delta = d.x; break; case DockSide::Right: delta = -d.x; break; case DockSide::Top: delta = d.y; break; case DockSide::Bottom: delta = -d.y; break; default: break; }
            owner->setDockSize (side, startSize + delta);
        }
        void mouseUp (const MouseEvent&) override { if (owner->onChanged) owner->onChanged(); }
        void mouseDoubleClick (const MouseEvent&) override { owner->setDockSize (side, owner->defaultDockSize (side)); }
    };
    struct Tabs : public Component
    {
        WindowManager* owner = nullptr; DockSide side = DockSide::None;
        std::vector<std::pair<FloatingPanel*, Rectangle<int>>> hits;
        FloatingPanel* dragTab = nullptr;
        Tabs() { setRepaintsOnMouseActivity (true); }
        void paint (Graphics& g) override
        {
            g.setColour (tok::surface0); g.fillRect (getLocalBounds());
            hits.clear();
            auto r = getLocalBounds().reduced (4, 3);
            auto& sd = owner->sides[(int) side];
            for (auto* p : sd.panels)
            {
                if (! p->isOpen() || p->isMinimised()) continue;
                const int w = jmin (180, (int) GlyphArrangement::getStringWidth (tok::font (tok::fsBody, true), p->title) + 34);
                auto t = r.removeFromLeft (w); r.removeFromLeft (2);
                const bool active = sd.active == p, over = isMouseOver() && t.contains (getMouseXYRelative());
                g.setColour (active ? tok::surface3 : (over ? tok::surface2 : tok::surface1)); g.fillRoundedRectangle (t.toFloat(), tok::radiusSm);
                if (active) { g.setColour (tok::accent); g.fillRect (t.getX() + 6, t.getBottom() - 2, t.getWidth() - 12, 2); }
                art::drawIcon (g, p->icon, t.removeFromLeft (22).reduced (4).toFloat(), active ? tok::accent : tok::textFaint);
                g.setColour (active ? tok::text : tok::textMuted); g.setFont (tok::font (tok::fsBody, active));
                g.drawText (p->title, t.withTrimmedRight (6), Justification::centredLeft, true);
                hits.push_back ({ p, t.withLeft (t.getX() - 22) });
            }
        }
        FloatingPanel* at (Point<int> pt) const { for (auto& h : hits) if (h.second.contains (pt)) return h.first; return nullptr; }
        void mouseDown (const MouseEvent& e) override { dragTab = at (e.getPosition()); if (dragTab != nullptr) owner->activate (dragTab); }
        void mouseDrag (const MouseEvent& e) override
        {
            // drag a tab out of the dock -> it floats under the mouse
            if (dragTab == nullptr || e.getDistanceFromDragStart() < 14) return;
            auto* p = dragTab; dragTab = nullptr;
            owner->undockUnderMouse (*p, e.getEventRelativeTo (&owner->ws).getPosition(), e);
        }
        void mouseUp (const MouseEvent& e) override { if (e.mods.isPopupMenu()) if (auto* p = at (e.getPosition())) p->showMenu(); }
    };
    struct Side
    {
        DockSide side = DockSide::None;
        int size = 0;                                // px; 0 = default
        std::vector<FloatingPanel*> panels;          // in tab order
        FloatingPanel* active = nullptr;
        Divider divider; Tabs tabs;
        Rectangle<int> region;
        int openCount() const { int n = 0; for (auto* p : panels) n += p->isOpen() && ! p->isMinimised(); return n; }
    };

    int defaultDockSize (DockSide s) const
    {
        auto a = ws.getLocalBounds();
        return (s == DockSide::Left || s == DockSide::Right) ? jlimit (220, 520, a.getWidth() / 4) : jlimit (180, 520, a.getHeight() * 2 / 5);
    }
    int dockSize (DockSide s) const { return sides[(int) s].size > 0 ? sides[(int) s].size : defaultDockSize (s); }
    void setDockSize (DockSide s, int px)
    {
        auto a = ws.getLocalBounds();
        const bool horiz = s == DockSide::Left || s == DockSide::Right;
        const int full = horiz ? a.getWidth() : a.getHeight();
        sides[(int) s].size = full > 0 ? jlimit (120, jmax (140, (int) (full * 0.75f)), px) : jmax (120, px);
        layout();
    }

    void dock (FloatingPanel& p, DockSide s, int index = -1)
    {
        if (s == DockSide::None) { floatPanel (p, p.restoreBounds.isEmpty() ? defaultFloat (p) : p.restoreBounds); return; }
        if (p.popout != nullptr) p.popIn();
        if (! p.isDocked() && ! p.maximised) p.restoreBounds = p.getBounds();
        removeFromSide (p);
        p.maximised = false;
        p.dock = s;
        auto& v = sides[(int) s].panels;
        v.insert (index < 0 || index > (int) v.size() ? v.end() : v.begin() + index, &p);
        sides[(int) s].active = &p;
        p.open = true; p.minimised = false;
        layout();
        changed();
    }
    void floatPanel (FloatingPanel& p, Rectangle<int> r)
    {
        removeFromSide (p);
        p.dock = DockSide::None; p.maximised = false;
        p.setBounds (keepOnScreen (r));
        p.wasPlaced = true;
        layout();
        if (p.open && ! p.minimised) { p.setVisible (true); p.raise(); }
        changed();
    }
    void undockUnderMouse (FloatingPanel& p, Point<int> mouseInWs, const MouseEvent& e)
    {
        auto r = p.restoreBounds.isEmpty() ? defaultFloat (p) : p.restoreBounds;
        r.setPosition (mouseInWs.x - jmin (r.getWidth() / 3, 140), mouseInWs.y - FloatingPanel::titleH / 2);
        floatPanel (p, r);
        p.beginDragFrom (e);
    }
    void activate (FloatingPanel* p)
    {
        if (p == nullptr || ! p->isDocked()) return;
        sides[(int) p->dock].active = p;
        layout();
        changed();
    }

    // ---------------------------------------------------------------- layout
    void layout()
    {
        auto a = ws.getLocalBounds();
        for (int s = 1; s <= 4; ++s)
        {
            auto& sd = sides[s];
            if (sd.active == nullptr || ! sd.active->isOpen() || sd.active->isMinimised())
            { sd.active = nullptr; for (auto* p : sd.panels) if (p->isOpen() && ! p->isMinimised()) { sd.active = p; break; } }
        }
        auto take = [&] (DockSide s)
        {
            auto& sd = sides[(int) s];
            sd.region = {};
            if (sd.openCount() == 0) { sd.divider.setVisible (false); sd.tabs.setVisible (false); return; }
            const int size = jmin (dockSize (s), (s == DockSide::Left || s == DockSide::Right) ? a.getWidth() - 200 : a.getHeight() - 120);
            Rectangle<int> div;
            switch (s)
            {
                case DockSide::Top:    sd.region = a.removeFromTop (size);    div = a.removeFromTop (divW); break;
                case DockSide::Bottom: sd.region = a.removeFromBottom (size); div = a.removeFromBottom (divW); break;
                case DockSide::Left:   sd.region = a.removeFromLeft (size);   div = a.removeFromLeft (divW); break;
                case DockSide::Right:  sd.region = a.removeFromRight (size);  div = a.removeFromRight (divW); break;
                default: break;
            }
            sd.divider.setBounds (div); sd.divider.setVisible (true); sd.divider.toBack();      // never over a floating window
            auto reg = sd.region;
            const bool tabbed = sd.openCount() > 1;
            sd.tabs.setVisible (tabbed);
            if (tabbed) { sd.tabs.setBounds (reg.removeFromTop (tabH)); sd.tabs.repaint(); }
            for (auto* p : sd.panels)
            {
                const bool show = p == sd.active && p->isOpen() && ! p->isMinimised() && p->popout == nullptr;
                if (show) { p->setBounds (reg); p->setVisible (true); }
                else p->setVisible (false);
            }
        };
        take (DockSide::Top); take (DockSide::Bottom); take (DockSide::Left); take (DockSide::Right);
        centreArea = a;
        if (centre != nullptr) centre->setBounds (a.reduced (4));
        for (auto* p : panels)
        {
            if (p->isDocked()) continue;
            if (p->maximised) p->setBounds (ws.getLocalBounds());
            else if (p->wasPlaced && p->isVisible()) { auto k = keepOnScreen (p->getBounds()); if (k != p->getBounds()) p->setBounds (k); }
        }
        layoutTray();
        restack();
    }
    Rectangle<int> centreBounds() const { return centreArea; }
    Rectangle<int> dockRegion (DockSide s) const { return sides[(int) s].region; }

    // at least the title bar stays reachable inside the workspace
    Rectangle<int> keepOnScreen (Rectangle<int> r) const
    {
        auto a = ws.getLocalBounds();
        if (a.isEmpty()) return r;
        r.setSize (jlimit (FloatingPanel::minW, jmax (FloatingPanel::minW, a.getWidth()), r.getWidth()), jlimit (FloatingPanel::minH, jmax (FloatingPanel::minH, a.getHeight()), r.getHeight()));
        r.setX (jlimit (a.getX() - r.getWidth() + 120, a.getRight() - 120, r.getX()));
        r.setY (jlimit (a.getY(), a.getBottom() - FloatingPanel::titleH, r.getY()));
        return r;
    }
    Rectangle<int> defaultFloat (const FloatingPanel& p) const
    {
        if (defaultRectFor) return defaultRectFor (p.id);
        auto a = ws.getLocalBounds(); return a.withSizeKeepingCentre (jmin (900, a.getWidth() - 80), jmin (520, a.getHeight() - 80));
    }
    std::function<Rectangle<int> (const String&)> defaultRectFor;

    // ---------------------------------------------------------------- snapping (edges of the workspace + other windows)
    Rectangle<int> snap (const FloatingPanel& moving, Rectangle<int> r) const
    {
        std::vector<int> xs, ys;
        auto a = centreArea.isEmpty() ? ws.getLocalBounds() : centreArea;
        xs = { a.getX(), a.getRight() }; ys = { a.getY(), a.getBottom() };
        for (auto* p : panels)
            if (p != &moving && p->isVisible() && ! p->isDocked() && ! p->maximised)
            { auto b = p->getBounds(); xs.push_back (b.getX()); xs.push_back (b.getRight()); ys.push_back (b.getY()); ys.push_back (b.getBottom()); }
        auto best = [] (int v, const std::vector<int>& to, int& out) { int d = snapPx + 1; for (int t : to) if (std::abs (t - v) < d) { d = std::abs (t - v); out = t; } return d <= snapPx; };
        int t = 0, dx = 0, dy = 0;
        if (best (r.getX(), xs, t)) dx = t - r.getX(); else if (best (r.getRight(), xs, t)) dx = t - r.getRight();
        if (best (r.getY(), ys, t)) dy = t - r.getY(); else if (best (r.getBottom(), ys, t)) dy = t - r.getBottom();
        lastSnapped = dx != 0 || dy != 0;
        return r.translated (dx, dy);
    }
    mutable bool lastSnapped = false;

    // ---------------------------------------------------------------- dock preview while dragging a window
    struct Preview : public Component
    {
        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2);
            g.setColour (tok::accent.withAlpha (0.14f)); g.fillRoundedRectangle (r, tok::radiusMd);
            g.setColour (tok::accent.withAlpha (0.8f)); g.drawRoundedRectangle (r, tok::radiusMd, 1.5f);
            g.setColour (tok::text); g.setFont (tok::font (tok::fsBody, true));
            g.drawText (label, getLocalBounds(), Justification::centred);
        }
        String label;
    };
    // which side a window dropped at this point would dock to (None = keeps floating)
    DockSide dockTargetAt (Point<int> pt, const FloatingPanel& moving, Rectangle<int>* previewOut = nullptr) const
    {
        auto a = ws.getLocalBounds();
        if (! a.contains (pt)) return DockSide::None;
        // over an existing dock: join it as a tab
        for (int s = 1; s <= 4; ++s)
        {
            auto& sd = sides[s];
            if (sd.region.isEmpty() || (sd.openCount() == 1 && sd.active == &moving)) continue;
            if (sd.region.withHeight (jmin (sd.region.getHeight(), 44)).contains (pt)) { if (previewOut) *previewOut = sd.region; return (DockSide) s; }
        }
        const int edge = 30;
        auto c = centreArea.isEmpty() ? a : centreArea;
        DockSide s = DockSide::None;
        if (pt.x < c.getX() + edge) s = DockSide::Left;
        else if (pt.x > c.getRight() - edge) s = DockSide::Right;
        else if (pt.y < c.getY() + edge) s = DockSide::Top;
        else if (pt.y > c.getBottom() - edge) s = DockSide::Bottom;
        if (s != DockSide::None && previewOut != nullptr)
        {
            const int size = sides[(int) s].openCount() > 0 ? dockSize (s) : defaultDockSize (s);
            switch (s)
            {
                case DockSide::Left:   *previewOut = c.withWidth (jmin (size, c.getWidth() / 2)); break;
                case DockSide::Right:  *previewOut = c.withLeft (c.getRight() - jmin (size, c.getWidth() / 2)); break;
                case DockSide::Top:    *previewOut = c.withHeight (jmin (size, c.getHeight() / 2)); break;
                case DockSide::Bottom: *previewOut = c.withTop (c.getBottom() - jmin (size, c.getHeight() / 2)); break;
                default: break;
            }
            if (sides[(int) s].openCount() > 0) *previewOut = sides[(int) s].region;
        }
        return s;
    }
    void showPreview (DockSide s, Rectangle<int> r)
    {
        if (s == DockSide::None) { preview.setVisible (false); return; }
        preview.label = sides[(int) s].openCount() > 0 ? "Drop to add as a tab" : "Drop to dock " + dockName (s);
        preview.setBounds (r); preview.setVisible (true); preview.toFront (false); preview.repaint();
    }
    void hidePreview() { preview.setVisible (false); }
    bool previewShowing() const { return preview.isVisible(); }

    // ---------------------------------------------------------------- z-order: pinned windows stay above the rest
    void restack()
    {
        for (auto* p : panels) if (p->pinned && p->isVisible() && ! p->isDocked()) p->toFront (false);
        tray.toFront (false);
        if (preview.isVisible()) preview.toFront (false);
    }
    FloatingPanel* frontmost() const
    {
        for (int i = ws.getNumChildComponents(); --i >= 0;)
            if (auto* p = dynamic_cast<FloatingPanel*> (ws.getChildComponent (i))) if (p->isVisible() && ! p->isDocked()) return p;
        return nullptr;
    }

    // ---------------------------------------------------------------- minimised windows wait in a tray
    struct Tray : public Component
    {
        WindowManager* owner = nullptr;
        std::vector<std::pair<FloatingPanel*, Rectangle<int>>> chips;
        Tray() { setRepaintsOnMouseActivity (true); }
        void paint (Graphics& g) override
        {
            for (auto& c : chips)
            {
                const bool over = isMouseOver() && c.second.contains (getMouseXYRelative());
                g.setColour (over ? tok::surface4 : tok::surface3); g.fillRoundedRectangle (c.second.toFloat(), tok::radiusSm);
                g.setColour (tok::border); g.drawRoundedRectangle (c.second.toFloat().reduced (0.5f), tok::radiusSm, 1.0f);
                auto r = c.second.reduced (6, 0);
                art::drawIcon (g, c.first->icon, r.removeFromLeft (16).withSizeKeepingCentre (14, 14).toFloat(), tok::accent);
                g.setColour (tok::text); g.setFont (tok::font (tok::fsSmall, true)); g.drawText (c.first->title, r.withTrimmedLeft (5), Justification::centredLeft, true);
            }
        }
        void mouseUp (const MouseEvent& e) override { for (auto& c : chips) if (c.second.contains (e.getPosition())) { c.first->restore(); return; } }
    };
    void layoutTray()
    {
        tray.chips.clear();
        int x = 0;
        for (auto* p : panels) if (p->open && p->minimised)
        {
            const int w = jmin (170, (int) GlyphArrangement::getStringWidth (tok::font (tok::fsSmall, true), p->title) + 34);
            tray.chips.push_back ({ p, { x, 0, w, 24 } }); x += w + 4;
        }
        tray.setVisible (x > 0);
        if (x > 0) { auto c = centreArea.isEmpty() ? ws.getLocalBounds() : centreArea; tray.setBounds (c.getX() + 8, c.getBottom() - 32, x, 24); tray.repaint(); tray.toFront (false); }
    }
    bool trayShowing() const { return tray.isVisible(); }

    // ---------------------------------------------------------------- switching
    std::vector<FloatingPanel*> openPanels() const { std::vector<FloatingPanel*> v; for (auto* p : panels) if (p->open) v.push_back (p); return v; }
    void cycle (int dir)
    {
        auto v = openPanels();
        if (v.empty()) return;
        auto* cur = current != nullptr && current->open ? current : frontmost();
        int i = 0; for (int k = 0; k < (int) v.size(); ++k) if (v[(size_t) k] == cur) i = k;
        auto* next = v[(size_t) ((i + dir + (int) v.size() * 4) % (int) v.size())];
        if (next == cur && v.size() > 1) next = v[(size_t) ((i + 2 * dir + (int) v.size() * 4) % (int) v.size())];
        next->showAt (defaultFloat (*next));
        current = next;
        if (notify) notify ("Window: " + next->title);
    }
    FloatingPanel* current = nullptr;

    // ---------------------------------------------------------------- saving / loading (positions, sizes, docking, tabs...)
    std::unique_ptr<XmlElement> toXml (const String& tag = "Workspace") const
    {
        auto x = std::make_unique<XmlElement> (tag);
        x->setAttribute ("v", 2);
        for (int s = 1; s <= 4; ++s)
        {
            auto* d = x->createNewChildElement ("Dock");
            d->setAttribute ("side", dockName ((DockSide) s)); d->setAttribute ("size", sides[s].size);
            if (sides[s].active != nullptr) d->setAttribute ("active", sides[s].active->id);
            StringArray order; for (auto* p : sides[s].panels) order.add (p->id);
            d->setAttribute ("order", order.joinIntoString (","));
        }
        for (auto* p : panels)
        {
            auto* e = x->createNewChildElement ("P");
            e->setAttribute ("id", p->id); e->setAttribute ("name", p->title);
            e->setAttribute ("bounds", p->floatingBounds().toString());
            e->setAttribute ("visible", p->open); e->setAttribute ("dock", dockName (p->dock));
            if (p->pinned) e->setAttribute ("pinned", true);
            if (p->minimised) e->setAttribute ("min", true);
            if (p->maximised) e->setAttribute ("max", true);
            if (p->popout != nullptr) e->setAttribute ("popout", p->popout->getBounds().toString());
            else if (! p->popoutBounds.isEmpty()) e->setAttribute ("popoutAt", p->popoutBounds.toString());
        }
        return x;
    }
    // also reads the layouts saved by Zone Studios 2.x (bounds + visible per window title)
    void fromXml (const XmlElement& x, bool applyVisibility = true)
    {
        for (auto* p : panels) if (p->popout != nullptr) p->popIn();
        for (int s = 1; s <= 4; ++s) { sides[s].panels.clear(); sides[s].active = nullptr; sides[s].size = 0; }
        std::map<String, String> activeOf;
        std::map<String, StringArray> orderOf;
        for (auto* d : x.getChildWithTagNameIterator ("Dock"))
        {
            const auto s = dockFromName (d->getStringAttribute ("side"));
            if (s == DockSide::None) continue;
            sides[(int) s].size = d->getIntAttribute ("size", 0);
            activeOf[dockName (s)] = d->getStringAttribute ("active");
            orderOf[dockName (s)] = StringArray::fromTokens (d->getStringAttribute ("order"), ",", {});
        }
        for (auto* p : panels) { p->dock = DockSide::None; p->maximised = false; p->minimised = false; }
        for (auto* e : x.getChildWithTagNameIterator ("P"))
        {
            FloatingPanel* p = find (e->getStringAttribute ("id"));
            if (p == nullptr) for (auto* q : panels) if (q->title == e->getStringAttribute ("name")) p = q;
            if (p == nullptr) continue;
            auto r = Rectangle<int>::fromString (e->getStringAttribute ("bounds"));
            if (r.getWidth() > 50 && r.getHeight() > 30) { p->setBounds (keepOnScreen (r)); p->restoreBounds = p->getBounds(); p->wasPlaced = true; }
            p->pinned = e->getBoolAttribute ("pinned");
            p->dock = dockFromName (e->getStringAttribute ("dock"));
            if (applyVisibility) p->open = e->getBoolAttribute ("visible");
            p->minimised = p->open && e->getBoolAttribute ("min");
            p->maximised = p->open && ! p->isDocked() && e->getBoolAttribute ("max");
            if (p->maximised) p->restoreBounds = p->getBounds();
            if (p->isDocked()) p->setVisible (false); else p->setVisible (p->open && ! p->minimised);
            p->setAlpha (1.0f);
            const auto po = e->getStringAttribute ("popout"), at = e->getStringAttribute ("popoutAt");
            if (at.isNotEmpty()) p->popoutBounds = Rectangle<int>::fromString (at);
            if (po.isNotEmpty()) { p->popoutBounds = Rectangle<int>::fromString (po); if (p->open) pendingPopouts.add (p->id); }
            p->resized();
        }
        // dock lists in their saved tab order (then any docked window the order didn't mention)
        for (int s = 1; s <= 4; ++s)
        {
            auto& sd = sides[s];
            for (auto& idStr : orderOf[dockName ((DockSide) s)]) if (auto* p = find (idStr)) if (p->dock == (DockSide) s) sd.panels.push_back (p);
            for (auto* p : panels) if (p->dock == (DockSide) s && std::find (sd.panels.begin(), sd.panels.end(), p) == sd.panels.end()) sd.panels.push_back (p);
            sd.active = find (activeOf[dockName ((DockSide) s)]);
        }
        layout();
        for (auto& idStr : pendingPopouts) if (auto* p = find (idStr)) p->popOut();
        pendingPopouts.clear();
        changed();
    }

    // ---------------------------------------------------------------- workspace presets
    struct PresetEntry { const char* id; bool open; DockSide dock; float size; float x, y, w, h; };
    static StringArray builtInPresets() { return { "Production", "Beat Making", "Recording", "Vocal Mixing", "Sound Design", "Mastering", "Minimal" }; }
    static String presetBlurb (const String& n)
    {
        if (n == "Production") return "Browser on the left, Mixer docked at the bottom, Channel Rack floating.";
        if (n == "Beat Making") return "Channel Rack on top, Piano Roll below, drum pads floating.";
        if (n == "Recording") return "Big Playlist, Mixer at the bottom, keyboard ready.";
        if (n == "Vocal Mixing") return "Mixer docked large, audio editor floating, browser for presets.";
        if (n == "Sound Design") return "Piano Roll docked, Channel Rack and keyboard floating.";
        if (n == "Mastering") return "Mixer docked, everything else out of the way.";
        if (n == "Minimal") return "Just the Playlist.";
        return {};
    }
    // a built-in preset as layout XML for the current workspace size
    std::unique_ptr<XmlElement> presetXml (const String& name) const
    {
        std::vector<PresetEntry> e;
        const auto L = DockSide::Left, B = DockSide::Bottom, T = DockSide::Top, F = DockSide::None;
        if (name == "Production")   e = { { "browser", true, L, 240, 0,0,0,0 }, { "mixer", true, B, 0.36f, 0,0,0,0 }, { "rack", true, F, 0, 0.04f, 0.05f, 0.62f, 0.46f } };
        if (name == "Beat Making")  e = { { "browser", true, L, 240, 0,0,0,0 }, { "rack", true, T, 0.40f, 0,0,0,0 }, { "piano", true, B, 0.38f, 0,0,0,0 }, { "pads", true, F, 0, 0.58f, 0.08f, 0.38f, 0.55f } };
        if (name == "Recording")    e = { { "mixer", true, B, 0.34f, 0,0,0,0 }, { "keys", true, F, 0, 0.05f, 0.42f, 0.7f, 0.2f } };
        if (name == "Vocal Mixing") e = { { "browser", true, L, 240, 0,0,0,0 }, { "mixer", true, B, 0.5f, 0,0,0,0 }, { "edit", false, F, 0, 0.05f, 0.05f, 0.8f, 0.4f } };
        if (name == "Sound Design") e = { { "browser", true, L, 240, 0,0,0,0 }, { "piano", true, B, 0.45f, 0,0,0,0 }, { "rack", true, F, 0, 0.05f, 0.05f, 0.6f, 0.4f }, { "keys", true, F, 0, 0.3f, 0.25f, 0.6f, 0.18f } };
        if (name == "Mastering")    e = { { "mixer", true, B, 0.5f, 0,0,0,0 } };
        if (name == "Minimal")      e = {};
        if (e.empty() && name != "Minimal") return nullptr;
        auto a = ws.getLocalBounds();
        auto x = std::make_unique<XmlElement> ("Workspace");
        std::map<int, String> activeOf;
        for (auto& p : e)
            if (p.dock != F)
            {
                auto* d = x->createNewChildElement ("Dock"); d->setAttribute ("side", dockName (p.dock));
                const bool horiz = p.dock == L || p.dock == DockSide::Right;
                d->setAttribute ("size", p.size > 1.0f ? (int) p.size : (int) ((horiz ? a.getWidth() : a.getHeight()) * p.size));
                d->setAttribute ("active", p.id); d->setAttribute ("order", p.id);
            }
        for (auto* pn : panels)
        {
            auto* el = x->createNewChildElement ("P");
            el->setAttribute ("id", pn->id);
            const PresetEntry* m = nullptr; for (auto& p : e) if (pn->id == p.id) m = &p;
            el->setAttribute ("visible", m != nullptr && m->open);
            el->setAttribute ("dock", m != nullptr ? dockName (m->dock) : String ("float"));
            Rectangle<int> r = pn->floatingBounds().isEmpty() ? defaultFloat (*pn) : pn->floatingBounds();
            if (m != nullptr && m->dock == F) r = { a.getX() + (int) (a.getWidth() * m->x), a.getY() + (int) (a.getHeight() * m->y), (int) (a.getWidth() * m->w), (int) (a.getHeight() * m->h) };
            el->setAttribute ("bounds", r.toString());
        }
        return x;
    }
    bool applyPreset (const String& name)
    {
        auto x = presetXml (name);
        if (x == nullptr) return false;
        fromXml (*x);
        return true;
    }

    Component& ws;
private:
    void removeFromSide (FloatingPanel& p)
    {
        for (int s = 1; s <= 4; ++s)
        {
            auto& v = sides[s].panels;
            v.erase (std::remove (v.begin(), v.end(), &p), v.end());
            if (sides[s].active == &p) sides[s].active = nullptr;
        }
    }
    void changed() { if (onChanged) onChanged(); }
    friend class FloatingPanel;
    static constexpr int divW = 5, tabH = 30, snapPx = 10;
    std::vector<FloatingPanel*> panels;
    Side sides[5];
    Rectangle<int> centreArea;
    Preview preview;
    Tray tray;
    StringArray pendingPopouts;
};

// ------------------------------------------------------------------------------------------------ FloatingPanel bodies
inline FloatingPanel::~FloatingPanel() { if (popout != nullptr) { popout->clearContentComponent(); popout.reset(); } }

inline bool FloatingPanel::isFrontPanel() const
{
    if (isDocked()) return wm == nullptr || wm->sides[(int) dock].active == this;
    auto* p = getParentComponent();
    if (p == nullptr) return false;
    for (int i = p->getIndexOfChildComponent (this) + 1; i < p->getNumChildComponents(); ++i)
        if (auto* o = dynamic_cast<const FloatingPanel*> (p->getChildComponent (i)))
            if (o->isVisible() && ! o->isDocked() && o->getBounds().intersects (getBounds())) return false;
    return true;
}
inline void FloatingPanel::raise()
{
    if (! isDocked()) toFront (false);
    if (wm != nullptr) { wm->current = this; wm->restack(); }
    if (auto* p = getParentComponent()) p->repaint();
}
inline void FloatingPanel::setOpen (bool o, bool animate)
{
    open = o;
    if (! o) minimised = false;
    if (popout != nullptr) { if (! o) popIn(); return; }
    if (isDocked()) { if (wm != nullptr) { if (o) wm->sides[(int) dock].active = this; wm->layout(); } }
    else if (o && ! minimised) { if (animate) WindowMotion::appear (*this); else { setAlpha (1.0f); setVisible (true); } }
    else { if (animate) WindowMotion::disappear (*this); else setVisible (false); }
    if (wm != nullptr) { wm->layoutTray(); wm->changed(); }
}
inline void FloatingPanel::place (Rectangle<int> r, bool visible)
{
    setFloatBounds (wm != nullptr ? wm->keepOnScreen (r) : r);
    wasPlaced = true;
    setOpen (visible, false);
}
inline void FloatingPanel::showAt (Rectangle<int> r)
{
    if (popout != nullptr) { popout->toFront (true); return; }
    if (minimised) { restore(); return; }
    if (! isDocked() && ! wasPlaced) { setBounds (wm != nullptr ? wm->keepOnScreen (r) : r); wasPlaced = true; }
    const bool wasOpen = open && isVisible();
    if (! wasOpen) setOpen (true, true);
    else if (isDocked() && wm != nullptr) wm->activate (this);
    raise();
}
inline void FloatingPanel::requestClose()
{
    const String w = closeWarning ? closeWarning() : String();
    if (w.isEmpty()) { closeNow(); return; }
    auto sp = SafePointer<FloatingPanel> (this);
    AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Close " + title + "?", w, "Close", "Keep it open", nullptr,
                                  ModalCallbackFunction::create ([sp] (int r) { if (r == 1 && sp != nullptr) sp->closeNow(); }));
}
inline void FloatingPanel::closeNow()
{
    if (maximised && ! isDocked()) { maximised = false; setBounds (restoreBounds); resized(); }
    setOpen (false, true);
    if (onClose) onClose();
}
inline void FloatingPanel::minimise()
{
    if (! open || minimised) return;
    if (popout != nullptr) { popout->setMinimised (true); return; }
    minimised = true;
    if (isDocked()) { if (wm != nullptr) wm->layout(); }
    else WindowMotion::disappear (*this);
    if (wm != nullptr) { wm->layoutTray(); wm->changed(); }
}
inline void FloatingPanel::restore()
{
    if (! minimised) { showAt (getBounds()); return; }
    minimised = false;
    if (isDocked()) { if (wm != nullptr) { wm->sides[(int) dock].active = this; wm->layout(); } }
    else WindowMotion::appear (*this);
    if (wm != nullptr) { wm->layoutTray(); wm->changed(); }
    raise();
}
inline void FloatingPanel::toggleMaximise()
{
    auto* p = getParentComponent();
    if (p == nullptr || popout != nullptr) return;
    if (! maximised)
    {
        if (isDocked() && wm != nullptr)
        {
            // a docked window maximises over the workspace and goes back to its dock when restored
            dockBeforeMax = dock;
            auto r = getBounds();
            wm->removeFromSide (*this); dock = DockSide::None;
            setBounds (r);
            wm->layout();
            if (! wasPlaced) restoreBounds = wm->defaultFloat (*this);
        }
        else { restoreBounds = getBounds(); dockBeforeMax = DockSide::None; }
        maximised = true;
        setVisible (true);
        WindowMotion::moveTo (*this, p->getLocalBounds());
    }
    else
    {
        maximised = false;
        if (dockBeforeMax != DockSide::None && wm != nullptr) { const auto d = dockBeforeMax; dockBeforeMax = DockSide::None; wm->dock (*this, d); }
        else WindowMotion::moveTo (*this, restoreBounds);
    }
    resized();
    raise();
    if (wm != nullptr) wm->changed();
}
inline void FloatingPanel::setPinned (bool p)
{
    pinned = p; pinB.repaint(); repaint();
    if (popout != nullptr) popout->setAlwaysOnTop (p);
    raise();
    if (wm != nullptr) wm->changed();
}
inline void FloatingPanel::mouseDown (const MouseEvent& e)
{
    if (! isFrontPanel()) raise();
    else if (wm != nullptr) wm->current = this;
    if (e.eventComponent != this || e.y >= titleH) return;
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    beginDragFrom (e);
}
inline void FloatingPanel::beginDragFrom (const MouseEvent& e)
{
    dragging = true; dragMoved = false;
    dragStartBounds = getBounds();
    dragStartMouse = e.getScreenPosition();
}
inline void FloatingPanel::mouseDrag (const MouseEvent& e)
{
    if (! dragging) return;
    const auto delta = e.getScreenPosition() - dragStartMouse;
    if (! dragMoved && delta.getDistanceFromOrigin() < 4) return;
    if (isDocked() && wm != nullptr)
    {
        if (delta.getDistanceFromOrigin() < 14) return;
        wm->undockUnderMouse (*this, e.getEventRelativeTo (&wm->ws).getPosition(), e);
        dragging = true; dragStartBounds = getBounds(); dragStartMouse = e.getScreenPosition();
        return;
    }
    if (maximised)
    {
        // dragging a maximised window restores it under the mouse, like the OS does
        maximised = false;
        auto r = restoreBounds;
        const float fx = (float) e.getEventRelativeTo (this).x / jmax (1, getWidth());
        r.setPosition (e.getEventRelativeTo (getParentComponent()).x - (int) (r.getWidth() * fx), getY());
        setBounds (r); resized();
        dragStartBounds = r; dragStartMouse = e.getScreenPosition();
        return;
    }
    dragMoved = true;
    auto r = dragStartBounds + (e.getScreenPosition() - dragStartMouse);
    if (wm != nullptr)
    {
        if (! e.mods.isAltDown()) r = wm->snap (*this, r);        // hold Alt (Option) to move freely
        r = wm->keepOnScreen (r);
        Rectangle<int> pv;
        const auto target = wm->dockTargetAt (e.getEventRelativeTo (&wm->ws).getPosition(), *this, &pv);
        wm->showPreview (target, pv);
    }
    setBounds (r);
}
inline void FloatingPanel::mouseUp (const MouseEvent& e)
{
    if (! dragging) return;
    dragging = false;
    if (wm == nullptr) return;
    Rectangle<int> pv;
    const auto target = dragMoved && wm->previewShowing() ? wm->dockTargetAt (e.getEventRelativeTo (&wm->ws).getPosition(), *this, &pv) : DockSide::None;
    wm->hidePreview();
    if (target != DockSide::None) { restoreBounds = dragStartBounds; wm->dock (*this, target); }
    else if (dragMoved) wm->changed();
}
inline void FloatingPanel::showMenu()
{
    PopupMenu m;
    m.addSectionHeader (title);
    PopupMenu d;
    d.addItem (1, "Left", true, dock == DockSide::Left); d.addItem (2, "Right", true, dock == DockSide::Right);
    d.addItem (3, "Top", true, dock == DockSide::Top); d.addItem (4, "Bottom", true, dock == DockSide::Bottom);
    m.addSubMenu ("Dock", d);
    m.addItem (5, "Float (undock)", isDocked());
    m.addSeparator();
    m.addItem (6, "Always on top", ! isDocked(), pinned);
    m.addItem (7, "Minimise"); m.addItem (8, maximised ? "Restore size" : "Maximise");
    m.addItem (9, isPoppedOut() ? "Put back in the main window" : "Pop out to its own window (other screens)", Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr);
    m.addSeparator(); m.addItem (10, "Close");
    auto sp = SafePointer<FloatingPanel> (this);
    m.showMenuAsync (PopupMenu::Options(), [sp] (int r)
    {
        if (sp == nullptr || r == 0) return;
        auto& p = *sp;
        if (r >= 1 && r <= 4 && p.wm != nullptr) p.wm->dock (p, (DockSide) r);
        else if (r == 5 && p.wm != nullptr) p.wm->floatPanel (p, p.restoreBounds.isEmpty() ? p.wm->defaultFloat (p) : p.restoreBounds);
        else if (r == 6) p.setPinned (! p.pinned);
        else if (r == 7) p.minimise();
        else if (r == 8) p.toggleMaximise();
        else if (r == 9) { if (p.isPoppedOut()) p.popIn(); else p.popOut(); }
        else if (r == 10) p.requestClose();
    });
}

// a window torn out of the main window into a real OS window (move it to another screen)
struct PopOutWindow : public DocumentWindow
{
    PopOutWindow (FloatingPanel& p) : DocumentWindow (p.title, tok::surface1, DocumentWindow::allButtons), panel (p)
    {
        setUsingNativeTitleBar (true);
        setResizable (true, false);
    }
    void closeButtonPressed() override { auto sp = SafePointer<FloatingPanel> (&panel); MessageManager::callAsync ([sp] { if (sp != nullptr) sp->popIn(); }); }
    FloatingPanel& panel;
};
inline void FloatingPanel::popOut()
{
    if (popout != nullptr || content == nullptr) return;
    const auto& displays = Desktop::getInstance().getDisplays();
    if (displays.getPrimaryDisplay() == nullptr) return;
    auto w = std::make_unique<PopOutWindow> (*this);
    removeChildComponent (content);
    w->setContentNonOwned (content, false);
    // last place it was popped out to, if that screen is still connected; else next to the main window
    Rectangle<int> r = popoutBounds;
    bool onAScreen = false;
    for (auto& d : displays.displays) if (d.userArea.intersects (r) && r.getWidth() > 100) onAScreen = true;
    if (! onAScreen) { auto sb = getScreenBounds(); r = sb.isEmpty() ? displays.getPrimaryDisplay()->userArea.withSizeKeepingCentre (900, 560) : sb; }
    w->setBounds (r);
    w->setVisible (true);
    w->setAlwaysOnTop (pinned);
    popout = std::move (w);
    open = true;
    if (isDocked() && wm != nullptr) wm->layout(); else setVisible (false);
    if (wm != nullptr) wm->changed();
}
inline void FloatingPanel::popIn()
{
    if (popout == nullptr) return;
    popoutBounds = popout->getBounds();
    popout->setContentNonOwned (nullptr, false);
    popout.reset();
    if (content != nullptr) { addAndMakeVisible (content); resized(); }
    if (isDocked() && wm != nullptr) wm->layout(); else if (open) setVisible (true);
    raise();
    if (wm != nullptr) wm->changed();
}

} // namespace zs
