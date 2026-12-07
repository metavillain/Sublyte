#include "Parameters.h"

#include "../engine/Sounds.h"
#include "../engine/Theory.h"

namespace
{
using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;
using API = juce::AudioParameterInt;
using Attr = juce::AudioParameterFloatAttributes;

juce::ParameterID pid (const juce::String& id) { return { id, 1 }; }

std::unique_ptr<APF> percent (const juce::String& id, const juce::String& name, float def)
{
    return std::make_unique<APF> (pid (id), name, juce::NormalisableRange<float> (0.0f, 1.0f), def,
                                  Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }));
}

// A deep-editor knob: 0.5 = the preset as made, either side = less / more.
std::unique_ptr<APF> offsetKnob (const juce::String& id, const juce::String& name)
{
    return std::make_unique<APF> (pid (id), name, juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f,
                                  Attr().withStringFromValueFunction ([] (float v, int)
                                  {
                                      const int d = juce::roundToInt ((v - 0.5f) * 200.0f);
                                      return d == 0 ? juce::String ("as made") : (d > 0 ? "+" : "") + juce::String (d);
                                  }));
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    juce::StringArray moods;
    for (int i = 0; i < sub::numMoods; ++i) moods.add (sub::moodName (i));
    juce::StringArray keys { "C", "C#/Db", "D", "D#/Eb", "E", "F", "F#/Gb", "G", "G#/Ab", "A", "A#/Bb", "B" };

    // Key D is a PLACEHOLDER in rules.md. A new Sublyte starts as its first
    // mood (Calm) sets it: that mood's tempo, Space and Size, and a slow
    // arpeggio (rules.md "More moods").
    const auto& start = sub::mood (0);
    layout.add (std::make_unique<APC> (pid (ids::mood), "Mood", moods, 0));
    layout.add (std::make_unique<APC> (pid (ids::key), "Key", keys, 2));
    layout.add (std::make_unique<API> (pid (ids::chords), "Chords", sub::minChords, sub::maxChords, 4));
    layout.add (std::make_unique<APC> (pid (ids::bars), "Bars per chord", ids::barsChoices, 1));
    layout.add (std::make_unique<APF> (pid (ids::tempo), "Tempo", juce::NormalisableRange<float> (40.0f, 160.0f, 1.0f), (float) start.tempo,
                                       Attr().withLabel ("BPM")));
    layout.add (percent (ids::variation, "Variation", 0.5f));
    layout.add (std::make_unique<APC> (pid (ids::arpRate), "Arpeggio speed", ids::arpRateChoices, 0));
    layout.add (percent (ids::space, "Space", start.space));
    layout.add (percent (ids::spaceSize, "Space size", start.size));
    layout.add (percent (ids::volume, "Volume", 0.8f));
    layout.add (offsetKnob (ids::brightness, "Brightness"));
    layout.add (offsetKnob (ids::softness, "Softness"));
    layout.add (offsetKnob (ids::motion, "Motion"));
    layout.add (offsetKnob (ids::density, "Density"));

    const float defaultLevels[sub::numLayers] = { 0.8f, 0.6f, 0.55f, 0.6f };
    for (int l = 0; l < sub::numLayers; ++l)
    {
        const juce::String name = sub::layerName (l);
        juce::StringArray sounds;
        for (int i = 0; i < sub::numPresets (l); ++i) sounds.add (sub::preset (l, i).name);

        layout.add (std::make_unique<APB> (pid (ids::layerParam (l, "on")), name + " on", true));
        layout.add (percent (ids::layerParam (l, "level"), name + " volume", defaultLevels[l]));
        layout.add (std::make_unique<APC> (pid (ids::layerParam (l, "sound")), name + " sound", sounds, 0));
        layout.add (offsetKnob (ids::layerParam (l, "blend"), name + " real/synth"));
        layout.add (offsetKnob (ids::layerParam (l, "tone"), name + " tone"));
        layout.add (offsetKnob (ids::layerParam (l, "attack"), name + " attack"));
        layout.add (offsetKnob (ids::layerParam (l, "release"), name + " release"));
        layout.add (offsetKnob (ids::layerParam (l, "width"), name + " width"));
        layout.add (offsetKnob (ids::layerParam (l, "move"), name + " movement"));
        layout.add (offsetKnob (ids::layerParam (l, "air"), name + " air"));
        layout.add (offsetKnob (ids::layerParam (l, "shape"), name + " shape"));
        layout.add (offsetKnob (ids::layerParam (l, "space"), name + " space"));
        layout.add (std::make_unique<API> (pid (ids::layerParam (l, "octave")), name + " octave", -2, 2, 0));
    }

    // rules.md "MIDI control", added after 0.1.0: appended, because hosts list
    // parameters in this order. Buttons as parameters, so a DAW can press them;
    // they change other parameters (a roll picks new sounds), which hosts call
    // "meta" parameters.
    auto button = [] (const juce::String& id, const juce::String& name)
    {
        return std::make_unique<APB> (pid (id), name, false, juce::AudioParameterBoolAttributes().withMeta (true));
    };
    layout.add (button (ids::roll, "Roll"));
    layout.add (button (ids::back, "Back"));
    layout.add (std::make_unique<APB> (pid (ids::play), "Play / stop", false));
    layout.add (std::make_unique<APB> (pid (ids::loopLock), "Chords lock", false));
    for (int l = 0; l < sub::numLayers; ++l)
        layout.add (std::make_unique<APB> (pid (ids::layerParam (l, "lock")), juce::String (sub::layerName (l)) + " sound lock", false));
    return layout;
}
