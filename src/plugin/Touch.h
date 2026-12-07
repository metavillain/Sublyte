#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// rules.md "Phones and tablets": what changes on a touch screen.
namespace touch
{
// A touch screen: the phones' and tablets' own, or the tests pretending to be one
// (a desktop test cannot make a touch, so it can make the mouse count as one).
inline bool& mouseCountsAsTouch() { static bool b = false; return b; }

inline bool isTouch (const juce::MouseEvent& e) { return e.source.isTouch() || mouseCountsAsTouch(); }

inline bool screenIsTouch()
{
   #if JUCE_IOS || JUCE_ANDROID
    return true;
   #else
    return mouseCountsAsTouch();
   #endif
}

constexpr int longPressMs = 500;
}
