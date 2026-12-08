#pragma once

#include "Touch.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <optional>
#include <type_traits>

// rules.md "MIDI control": right-click a control to assign a controller knob or
// pad to it. rules.md "Phones and tablets": on a touch screen, a long press
// (half a second) does what the right-click does.
//
// A control that can be assigned names what it controls in its "learn"
// property: a parameter id, or "mood:<n>" for a mood button. A part of a
// control (a slider's + and - buttons, a menu's text) takes its control's.
inline juce::String learnTargetOf (const juce::Component* c)
{
    for (; c != nullptr; c = c->getParentComponent())
        if (c->getProperties().contains ("learn")) return c->getProperties()["learn"].toString();
    return {};
}

// Where a long press asks for the right-click menu: the editor.
struct LearnMenuHost
{
    virtual ~LearnMenuHost() = default;
    virtual void showLearnMenuFor (juce::Component& control) = 0;
};


// The editor shows the menu for a right-click anywhere in it. A button or
// slider wrapped in Learnable lets the right-click do only that: a plain JUCE
// button would also click, and a slider would jump to where it was clicked.
//
// On a touch screen a press is held back until it is clearly a tap, a drag or
// a long press: a tap reaches the control when the finger lifts; a drag reaches
// a slider as a drag, and cancels a button or a menu (it is a swipe to another
// page, not a press); a long press shows the right-click menu and nothing else.
template <class Base>
class Learnable : public Base
{
public:
    using Base::Base;

    void mouseDown (const juce::MouseEvent& e) override
    {
        rightClick = e.mods.isPopupMenu() && learnTargetOf (this).isNotEmpty();
        if (rightClick) return;
        if (touch::isTouch (e))
        {
            held.reset();
            held.emplace (e);
            if (learnTargetOf (this).isNotEmpty()) longPress.startTimer (touch::longPressMs);
            return;
        }
        Base::mouseDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (rightClick) return;
        if (held)
        {
            if (e.getDistanceFromDragStart() < (dragsMatter ? 6 : 14)) return;
            if (! dragsMatter)
            {
                // a button or a menu moved under the finger: a swipe, not a press
                forget();
                rightClick = true;
                return;
            }
            pressNow();
        }
        Base::mouseDrag (e);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! rightClick)
        {
            if (held) pressNow();   // a tap: its press arrives now, then its release
            Base::mouseUp (e);
        }
        rightClick = false;
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! (e.mods.isPopupMenu() && learnTargetOf (this).isNotEmpty())) Base::mouseDoubleClick (e);
    }

    // for the tests: what a held finger does after half a second
    void longPressForTests() { if (held) longPressed(); }

private:
    static constexpr bool dragsMatter = std::is_base_of_v<juce::Slider, Base>;

    struct Timer : juce::Timer
    {
        explicit Timer (std::function<void()> f) : fire (std::move (f)) {}
        void timerCallback() override { stopTimer(); fire(); }
        std::function<void()> fire;
    };

    void forget()
    {
        longPress.stopTimer();
        held.reset();
    }
    void pressNow()
    {
        longPress.stopTimer();
        const auto down = *held;
        held.reset();
        Base::mouseDown (down);
    }
    void longPressed()
    {
        // held still for half a second: the right-click menu, and nothing else for this touch
        forget();
        rightClick = true;
        if (auto* host = this->template findParentComponentOfClass<LearnMenuHost>())
            host->showLearnMenuFor (*this);
    }

    bool rightClick = false;
    std::optional<juce::MouseEvent> held;   // a touch not yet known to be a tap, a drag or a long press
    Timer longPress { [this] { longPressed(); } };
};
