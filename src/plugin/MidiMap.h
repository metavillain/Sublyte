#pragma once

#include <juce_core/juce_core.h>

#include <utility>
#include <vector>

// rules.md "MIDI control": controller assignments made with MIDI learn, kept on
// this computer so a controller mapped once works in the app and every project.
//
// A controller knob or pad is a "source": a control change (CC) or a note, on
// one of the 16 channels, packed into 0..4095 so the audio thread can look it
// up in a flat table.
namespace midisource
{
constexpr int count = 2 * 16 * 128;
inline int make (bool note, int channel1to16, int number)
{
    return (note ? 2048 : 0) + (juce::jlimit (1, 16, channel1to16) - 1) * 128 + juce::jlimit (0, 127, number);
}
inline bool isNote (int s) { return s >= 2048; }
inline int channel (int s) { return (s % 2048) / 128 + 1; }
inline int number (int s) { return s % 128; }
// "CC 21, channel 1" / "note C3, channel 10" (middle C = C3, as most DAWs show it)
juce::String describe (int s);
} // namespace midisource

class MidiMap
{
public:
    // The file in Sublyte's folder in the user's application data, or in
    // $SUBLYTE_SETTINGS_DIR when that is set (tests, pluginval, CI: they never
    // touch the user's own settings).
    static juce::File defaultFile();

    explicit MidiMap (juce::File file);

    // Message thread only.
    int sourceFor (const juce::String& target) const;   // -1 if not assigned
    void assign (const juce::String& target, int source);   // the source leaves any other target; saved at once
    void forget (const juce::String& target);               // saved at once
    bool reloadIfChanged();   // another Sublyte saved the file: true if reloaded
    const std::vector<std::pair<juce::String, int>>& entries() const { return map; }
    const juce::File& getFile() const { return file; }

private:
    void load();
    void save();

    juce::File file;
    juce::Time loadedTime;
    // target id -> source. Targets this version does not know (from a newer
    // Sublyte) are kept, so saving here does not lose them.
    std::vector<std::pair<juce::String, int>> map;
};
