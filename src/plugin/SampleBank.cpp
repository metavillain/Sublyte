#include "SampleBank.h"

#include <SublyteData.h>
#include <juce_audio_formats/juce_audio_formats.h>

namespace
{
const char* findResource (const juce::String& fileName, int& size)
{
    for (int i = 0; i < SublyteData::namedResourceListSize; ++i)
        if (fileName == SublyteData::originalFilenames[i])
            return SublyteData::getNamedResource (SublyteData::namedResourceList[i], size);
    size = 0;
    return nullptr;
}

struct Loaded
{
    sub::SampleSet set;
    juce::String report;
};

Loaded load()
{
    Loaded out;
    int size = 0;
    const char* manifest = findResource ("manifest.txt", size);
    if (manifest == nullptr)
    {
        out.report = "no manifest.txt built in";
        return out;
    }

    juce::OggVorbisAudioFormat ogg;
    int notes = 0, problems = 0;
    juce::StringArray lines;
    lines.addLines (juce::String::fromUTF8 (manifest, size));
    for (auto& line : lines)
    {
        if (line.startsWithChar ('#') || line.trim().isEmpty()) continue;
        juce::StringArray f;
        f.addTokens (line, "\t", "");
        if (f.size() < 7) { ++problems; continue; }

        int instrument = -1;
        for (int i = 0; i < sub::numSampleInstruments; ++i)
            if (f[0] == sub::sampleInstrumentId (i)) instrument = i;
        int dataSize = 0;
        const char* data = findResource (f[1], dataSize);
        if (instrument < 0 || data == nullptr) { ++problems; continue; }

        std::unique_ptr<juce::AudioFormatReader> reader (
            ogg.createReaderFor (new juce::MemoryInputStream (data, (size_t) dataSize, false), true));
        if (reader == nullptr) { ++problems; continue; }

        sub::SampleZone z;
        z.pitch = f[2].getFloatValue();
        z.sampleRate = reader->sampleRate;
        z.length = (int) reader->lengthInSamples;
        juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), z.length);
        reader->read (&buf, 0, z.length, 0, true, true);
        z.left.assign (buf.getReadPointer (0), buf.getReadPointer (0) + z.length);
        const int rch = buf.getNumChannels() > 1 ? 1 : 0;
        z.right.assign (buf.getReadPointer (rch), buf.getReadPointer (rch) + z.length);
        z.loopStart = juce::jlimit (0, z.length, f[5].getIntValue());
        z.loopEnd = juce::jlimit (0, z.length, f[6].getIntValue());
        if (z.loopEnd - z.loopStart < 64) z.loopStart = z.loopEnd = 0;
        out.set.zones[instrument].push_back (std::move (z));
        ++notes;
    }

    int instruments = 0;
    for (auto& zones : out.set.zones) instruments += zones.empty() ? 0 : 1;
    out.report = juce::String (notes) + " notes, " + juce::String (instruments) + " instruments"
               + (problems > 0 ? ", " + juce::String (problems) + " problem(s)" : juce::String());
    return out;
}

const Loaded& loaded()
{
    static const Loaded instance = load();   // thread-safe, once per process
    return instance;
}
} // namespace

namespace SampleBank
{
const sub::SampleSet& get() { return loaded().set; }
juce::String report() { return loaded().report; }
} // namespace SampleBank
