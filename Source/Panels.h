// Zone Studios - floating, draggable, resizable panel windows (Channel Rack, Piano Roll, Mixer, ...)
#pragma once
#include "Art.h"

namespace zs
{

class FloatingPanel : public Component
{
public:
    FloatingPanel (const String& titleText, int iconId) : title (titleText), icon (iconId)
    {
        addAndMakeVisible (closeB); addAndMakeVisible (maxB);
        closeB.onClick = [this] { setVisible (false); if (onClose) onClose(); };
        maxB.onClick = [this] { toggleMaximise(); };
        setHelp (closeB, "Close this window"); setHelp (maxB, "Maximise / restore");
        constrainer.setMinimumSize (320, 160);
        constrainer.setMinimumOnscreenAmounts (28, 80, 28, 80);
        resizer = std::make_unique<ResizableCornerComponent> (this, &constrainer);
        addAndMakeVisible (*resizer);
        setOpaque (true);
        addMouseListener (this, true);     // any click inside brings the window forward
    }

    void setContent (Component* c) { content = c; addAndMakeVisible (c); resized(); }
    std::function<void()> onClose;
    String title, subtitle;
    int icon;

    void showAt (Rectangle<int> r) { if (! wasPlaced) { setBounds (r); wasPlaced = true; } setVisible (true); toFront (true); }
    void place (Rectangle<int> r, bool visible) { setBounds (r); wasPlaced = true; setVisible (visible); }
    void toggleVisible (Rectangle<int> r) { if (isVisible() && ! isBehindOthers()) { setVisible (false); if (onClose) onClose(); } else showAt (r); }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Colour (0xff0b0304)); g.fillRect (r);
        auto bar = r.removeFromTop ((float) titleH);
        ColourGradient gr (Colour (0xff3a0810), 0, 0, Colour (0xff160406), 0, (float) titleH, false);
        g.setGradientFill (gr); g.fillRect (bar);
        g.saveState(); g.reduceClipRegion (bar.toNearestInt()); g.setTiledImageFill (art::tile (2), 0, 0, 0.18f); g.fillRect (bar); g.restoreState();
        art::drawIcon (g, icon, bar.removeFromLeft ((float) titleH).reduced (3), col::accent);
        g.setColour (col::text); g.setFont (zfont (13.0f, true));
        g.drawText (title, bar.removeFromLeft (bar.getWidth() - 60).toNearestInt(), Justification::centredLeft);
        if (subtitle.isNotEmpty())
        {
            g.setColour (col::dim); g.setFont (zfont (12.0f));
            g.drawText (">  " + subtitle, (int) (8 + titleH + GlyphArrangement::getStringWidth (zfont (13.0f, true), title) + 8), 0, 300, titleH, Justification::centredLeft);
        }
    }
    void paintOverChildren (Graphics& g) override
    {
        g.setColour (hasFocusRing() ? col::accent.withAlpha (0.8f) : Colour (0xff4a1018));
        g.drawRect (getLocalBounds(), 1);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop (titleH);
        closeB.setBounds (bar.removeFromRight (titleH).reduced (4));
        maxB.setBounds (bar.removeFromRight (titleH).reduced (4));
        if (content) content->setBounds (r.reduced (1, 0).withTrimmedBottom (1));
        resizer->setBounds (getWidth() - 14, getHeight() - 14, 14, 14);
        resizer->toFront (false);
    }
    void mouseDown (const MouseEvent& e) override
    {
        if (! isFrontPanel()) toFront (false);
        if (e.eventComponent == this && e.y < titleH) { dragger.startDraggingComponent (this, e); dragging = true; }
    }
    void mouseDrag (const MouseEvent& e) override { if (dragging && e.eventComponent == this) dragger.dragComponent (this, e, &constrainer); }
    void mouseUp (const MouseEvent&) override { dragging = false; }
    void mouseDoubleClick (const MouseEvent& e) override { if (e.eventComponent == this && e.y < titleH) toggleMaximise(); }
    bool isFrontPanel() const { return hasFocusRing(); }

    static constexpr int titleH = 26;

private:
    bool hasFocusRing() const { return getParentComponent() != nullptr && getParentComponent()->getIndexOfChildComponent (this) == getParentComponent()->getNumChildComponents() - 1; }
    bool isBehindOthers() const
    {
        auto* p = getParentComponent();
        if (p == nullptr) return false;
        for (int i = p->getIndexOfChildComponent (this) + 1; i < p->getNumChildComponents(); ++i)
            if (auto* o = dynamic_cast<FloatingPanel*> (p->getChildComponent (i))) if (o->isVisible() && o->getBounds().intersects (getBounds())) return true;
        return false;
    }
    void toggleMaximise()
    {
        if (auto* p = getParentComponent())
        {
            if (! maximised) { restoreBounds = getBounds(); setBounds (p->getLocalBounds()); }
            else setBounds (restoreBounds);
            maximised = ! maximised;
        }
    }
    struct TitleButton : public Button
    {
        explicit TitleButton (bool isClose) : Button ({}), close (isClose) {}
        bool close;
        void paintButton (Graphics& g, bool over, bool) override
        {
            auto r = getLocalBounds().toFloat().reduced (3);
            g.setColour (over ? col::accent : col::dim);
            if (close) { g.drawLine (r.getX(), r.getY(), r.getRight(), r.getBottom(), 1.6f); g.drawLine (r.getRight(), r.getY(), r.getX(), r.getBottom(), 1.6f); }
            else g.drawRect (r, 1.4f);
        }
    };
    TitleButton closeB { true }, maxB { false };
    Component* content = nullptr;
    ComponentDragger dragger;
    ComponentBoundsConstrainer constrainer;
    std::unique_ptr<ResizableCornerComponent> resizer;
    bool dragging = false, maximised = false, wasPlaced = false;
    Rectangle<int> restoreBounds;
};

} // namespace zs
