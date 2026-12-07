#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// rules.md "MIDI control": right-click a control to assign a controller knob or
// pad to it.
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

// The editor shows the menu for a right-click anywhere in it. A button or
// slider wrapped in Learnable lets the right-click do only that: a plain JUCE
// button would also click, and a slider would jump to where it was clicked.
template <class Base>
class Learnable : public Base
{
public:
    using Base::Base;

    void mouseDown (const juce::MouseEvent& e) override
    {
        rightClick = e.mods.isPopupMenu() && learnTargetOf (this).isNotEmpty();
        if (! rightClick) Base::mouseDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! rightClick) Base::mouseDrag (e);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! rightClick) Base::mouseUp (e);
        rightClick = false;
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! (e.mods.isPopupMenu() && learnTargetOf (this).isNotEmpty())) Base::mouseDoubleClick (e);
    }

private:
    bool rightClick = false;
};
