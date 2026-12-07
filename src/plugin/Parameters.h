#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../engine/LoopGen.h"

// Parameter ids are permanent (CLAUDE.md invariant 1): DAW projects store
// them. Add freely; never rename, reuse or reorder, and never reorder a
// choice's options.
namespace ids
{
inline const juce::String mood = "mood";
inline const juce::String key = "key";
inline const juce::String chords = "chords";
inline const juce::String bars = "bars";
inline const juce::String tempo = "tempo";
inline const juce::String variation = "variation";
inline const juce::String arpRate = "arp_rate";
inline const juce::String space = "space";
inline const juce::String spaceSize = "space_size";
inline const juce::String volume = "volume";
// Mood knobs (rules.md "More moods"): every layer at once, 0.5 = no change.
inline const juce::String brightness = "brightness";
inline const juce::String softness = "softness";
inline const juce::String motion = "motion";
inline const juce::String density = "density";
// rules.md "MIDI control": the buttons a DAW or controller can press. Roll, Back
// and Play / stop act when they go on; the locks are switches.
inline const juce::String roll = "roll";
inline const juce::String back = "back";
inline const juce::String play = "play";
inline const juce::String loopLock = "loop_lock";   // the chords; each layer's sound lock is "<layer>_lock"

// Per layer: "<layer>_<name>", e.g. "chords_on", "melody_tone".
inline const char* layerParamNames[] = { "on", "level", "sound", "blend", "tone", "attack", "release",
                                         "width", "move", "air", "shape", "space", "octave", "lock" };
inline juce::String layerParam (int layer, const char* name) { return juce::String (sub::layerId (layer)) + "_" + name; }

const juce::StringArray barsChoices { "1 bar", "2 bars", "4 bars" };
const juce::StringArray arpRateChoices { "Slow", "Flowing", "Rippling" };
inline int barsFromIndex (int index) { return index <= 0 ? 1 : (index == 1 ? 2 : 4); }
} // namespace ids

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
