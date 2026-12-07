#pragma once

#include "../engine/SampleSet.h"

#include <juce_core/juce_core.h>

// The recordings built into the plugin (assets/samples, see
// tools/SampleBuilder.cpp), decoded once per process and shared by every
// Sublyte instance.
namespace SampleBank
{
const sub::SampleSet& get();

// What loading found: "61 notes, 4 instruments" or the problem.
juce::String report();
} // namespace SampleBank
