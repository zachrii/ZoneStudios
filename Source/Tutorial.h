// Zone Studios - interactive tutorials: highlights the next thing to click and advances when you do it
#pragma once
#include "AppState.h"

namespace zs
{

struct TutorialStep
{
    String title, text;
    String targetId;                       // component ID to highlight ("" = none)
    std::function<bool()> done;            // null = user presses Next
    std::function<void()> onEnter;         // e.g. switch to the right tab
};

struct Lesson
{
    String name, blurb;
    std::vector<TutorialStep> steps;
};

inline Component* findById (Component* root, const String& id)
{
    if (root == nullptr || id.isEmpty()) return nullptr;
    if (root->getComponentID() == id && root->isShowing()) return root;
    for (auto* c : root->getChildren())
        if (auto* f = findById (c, id)) return f;
    return nullptr;
}

class TutorialOverlay : public Component, private Timer
{
public:
    explicit TutorialOverlay (Component& rootComp) : root (rootComp)
    {
        setInterceptsMouseClicks (true, true);
        addAndMakeVisible (back); addAndMakeVisible (next); addAndMakeVisible (close);
        back.setButtonText ("BACK"); next.setButtonText ("NEXT"); close.setButtonText ("X");
        back.onClick = [this] { go (index - 1); };
        next.onClick = [this] { go (index + 1); };
        close.onClick = [this] { stop(); };
    }

    std::function<void()> onFinished;

    void start (const Lesson& l)
    {
        lesson = l; index = -1;
        setVisible (true); toFront (false);
        go (0);
        startTimerHz (12);
    }
    void stop() { stopTimer(); setVisible (false); if (onFinished) onFinished(); }
    bool isRunning() const { return isVisible(); }

    // the overlay only catches clicks on its own card; everything else goes to the app underneath
    bool hitTest (int x, int y) override { return card.contains (x, y); }

    void paint (Graphics& g) override
    {
        if (! isPositiveAndBelow (index, (int) lesson.steps.size())) return;
        // dim everything except the target
        Path dim; dim.addRectangle (getLocalBounds().toFloat());
        if (! target.isEmpty())
        {
            dim.setUsingNonZeroWinding (false);
            dim.addRoundedRectangle (target.toFloat().expanded (6), 8.0f);
        }
        g.setColour (Colours::black.withAlpha (0.45f)); g.fillPath (dim);
        if (! target.isEmpty())
        {
            const float pulse = 0.5f + 0.5f * std::sin ((float) Time::getMillisecondCounter() * 0.006f);
            g.setColour (col::ember.withAlpha (0.5f + 0.5f * pulse));
            g.drawRoundedRectangle (target.toFloat().expanded (6 + 3 * pulse), 9.0f, 3.0f);
            // arrow from card to target
            const auto from = card.getCentre().toFloat(), to = target.getCentre().toFloat();
            Line<float> ln (from, to);
            const auto end = ln.getPointAlongLine (ln.getLength() - jmin (target.getWidth(), target.getHeight()) * 0.6f - 10);
            Path arrow; arrow.addArrow ({ card.toFloat().getConstrainedPoint (end), end }, 3.0f, 14.0f, 14.0f);
            g.setColour (col::ember); g.fillPath (arrow);
        }
        // card
        g.setColour (col::panel); g.fillRoundedRectangle (card.toFloat(), 10.0f);
        g.setColour (col::ember); g.drawRoundedRectangle (card.toFloat().reduced (0.5f), 10.0f, 2.0f);
        auto& s = lesson.steps[(size_t) index];
        auto r = card.reduced (18, 14);
        g.setColour (col::ember); g.setFont (zfont (11.0f, true));
        g.drawText (lesson.name.toUpperCase() + "  -  STEP " + String (index + 1) + " OF " + String ((int) lesson.steps.size()), r.removeFromTop (18), Justification::centredLeft);
        g.setColour (col::text); g.setFont (zfont (18.0f, true));
        g.drawText (s.title, r.removeFromTop (30), Justification::centredLeft);
        g.setColour (col::bone); g.setFont (zfont (14.0f));
        g.drawFittedText (platformText (s.text), r.removeFromTop (r.getHeight() - 40), Justification::topLeft, 8);
        if (s.done != nullptr)
        {
            g.setColour (col::dim); g.setFont (zfont (12.0f, true));
            g.drawText ("Do it and I'll move on automatically...", card.reduced (18, 0).removeFromBottom (44), Justification::centredLeft);
        }
    }

    void resized() override { layoutCard(); }

private:
    void go (int i)
    {
        if (i >= (int) lesson.steps.size()) { stop(); return; }
        index = jmax (0, i);
        auto& s = lesson.steps[(size_t) index];
        if (s.onEnter) s.onEnter();
        next.setButtonText (index == (int) lesson.steps.size() - 1 ? "FINISH" : "NEXT");
        next.setVisible (s.done == nullptr);
        back.setVisible (index > 0);
        updateTarget();
    }

    void updateTarget()
    {
        Rectangle<int> t;
        if (auto* c = findById (&root, lesson.steps[(size_t) index].targetId))
            t = getLocalArea (c, c->getLocalBounds());
        if (t != target) { target = t; layoutCard(); }
        repaint();
    }

    void layoutCard()
    {
        const int w = 420, h = 210;
        Rectangle<int> c;
        if (target.isEmpty()) c = getLocalBounds().withSizeKeepingCentre (w, h);
        else
        {
            // put the card on the side of the target with the most room
            const int below = getHeight() - target.getBottom(), above = target.getY();
            const int x = jlimit (12, getWidth() - w - 12, target.getCentreX() - w / 2);
            c = below > h + 40 ? Rectangle<int> (x, target.getBottom() + 34, w, h)
              : above > h + 40 ? Rectangle<int> (x, target.getY() - h - 34, w, h)
                               : Rectangle<int> (target.getRight() + 40 + w < getWidth() ? target.getRight() + 40 : 12, jlimit (12, getHeight() - h - 12, target.getCentreY() - h / 2), w, h);
        }
        card = c;
        back.setBounds (card.getX() + 18, card.getBottom() - 42, 80, 30);
        next.setBounds (card.getRight() - 112, card.getBottom() - 42, 94, 30);
        close.setBounds (card.getRight() - 40, card.getY() + 10, 28, 24);
    }

    void timerCallback() override
    {
        if (! isPositiveAndBelow (index, (int) lesson.steps.size())) return;
        auto& s = lesson.steps[(size_t) index];
        if (s.done != nullptr && s.done()) { go (index + 1); return; }
        updateTarget();
    }

    Component& root;
    Lesson lesson;
    int index = -1;
    Rectangle<int> target, card;
    TextButton back, next, close;
};

} // namespace zs
