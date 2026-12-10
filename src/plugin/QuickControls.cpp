#include "QuickControls.h"

namespace quick
{
void press (SublyteProcessor& p, Action action, int mood)
{
    if (action == Action::stop)
    {
        p.setPlaying (false);
        return;
    }

    if (mood >= 0 && mood < sub::numMoods && mood != p.currentLoop().mood)
        p.applyMood (mood);

    if (action == Action::roll)
        p.rollDice();
    else if (! p.isOwnTransportPlaying())   // already playing: it plays on, in the new mood
        p.setPlaying (true);
}

int playingMood (const SublyteProcessor& p)
{
    return p.isOwnTransportPlaying() ? p.currentLoop().mood : -1;
}

juce::String nowPlaying (const SublyteProcessor& p)
{
    const auto loop = p.currentLoop();
    return juce::String (sub::moodName (loop.mood)) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "))
         + juce::String (sub::keyName (loop));
}
}
