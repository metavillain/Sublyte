#pragma once

#include "PluginProcessor.h"

// rules.md "Home-screen widget and playing in the background": what the
// buttons of the Android home-screen widget and of the "playing" notification
// do. src/android/SublyteAndroid.cpp calls these on the phone; the tests call
// them on the computer. Message thread only.
namespace quick
{
// The numbers are shared with SublyteBridge.java (platform/android/java).
enum class Action { roll = 0, play = 1, stop = 2 };

// The notification's Roll: the mood that is playing, whichever it is.
constexpr int currentMood = -1;

// Roll and Play first switch Sublyte to `mood`, as pressing that mood in the
// app does, unless Sublyte is in it already; then they roll or play. Roll
// while stopped changes the loop without a sound; while playing, it lands on
// the next bar. Play while the loop plays (in another mood) keeps it playing.
// Stop stops whatever plays.
void press (SublyteProcessor&, Action, int mood);

// The mood the loop is playing in, or -1 when it is stopped: that mood's
// widget shows Stop, every other one Play.
int playingMood (const SublyteProcessor&);

// The notification's line, the mood and the key: "Calm · C major"
juce::String nowPlaying (const SublyteProcessor&);
}
