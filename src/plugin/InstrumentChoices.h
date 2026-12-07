#pragma once

#include <juce_core/juce_core.h>

#include "../engine/Sounds.h"

// rules.md "More strings and an instrument panel": which instruments are on,
// kept on this computer like the MIDI assignments, so every new Sublyte and
// every project uses them.
//
// The file lists the instruments that are OFF, by name: an instrument a later
// version adds starts on, and a name this version does not know (from a newer
// Sublyte) is kept when saving here.
class InstrumentChoices
{
public:
    // instruments.xml, in the same folder as the MIDI assignments (so
    // $SUBLYTE_SETTINGS_DIR moves it too: tests never touch the user's own).
    static juce::File defaultFile();

    explicit InstrumentChoices (juce::File file);

    // Message thread only.
    sub::InstrumentMask mask() const { return on; }
    void set (int instrument, bool isOn);   // saved at once
    bool reloadIfChanged();                 // another Sublyte saved the file: true if reloaded
    const juce::File& getFile() const { return file; }

private:
    void load();
    void save();

    juce::File file;
    juce::Time loadedTime;
    sub::InstrumentMask on = sub::allInstruments;
    juce::StringArray unknownOff;
};
