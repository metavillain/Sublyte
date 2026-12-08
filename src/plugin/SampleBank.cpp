#include "SampleBank.h"

#if __has_include(<SublyteData.h>)
 #include <SublyteData.h>
#else
 #include "BinaryData.h"   // the Android build: the Projucer names it BinaryData.h (namespace SublyteData)
#endif
#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <thread>
#include <vector>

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

    // One job per note, in the manifest's order.
    struct Job
    {
        int instrument = -1;
        const char* data = nullptr;
        int dataSize = 0;
        sub::SampleZone zone;
        bool ok = false;
    };
    std::vector<Job> jobs;
    int problems = 0;
    juce::StringArray lines;
    lines.addLines (juce::String::fromUTF8 (manifest, size));
    for (auto& line : lines)
    {
        if (line.startsWithChar ('#') || line.trim().isEmpty()) continue;
        juce::StringArray f;
        f.addTokens (line, "	", "");
        if (f.size() < 7) { ++problems; continue; }

        Job job;
        for (int i = 0; i < sub::numSampleInstruments; ++i)
            if (f[0] == sub::sampleInstrumentId (i)) job.instrument = i;
        job.data = findResource (f[1], job.dataSize);
        if (job.instrument < 0 || job.data == nullptr) { ++problems; continue; }
        job.zone.pitch = f[2].getFloatValue();
        job.zone.loopStart = f[5].getIntValue();
        job.zone.loopEnd = f[6].getIntValue();
        jobs.push_back (std::move (job));
    }

    // Decoding is most of the time it takes, and each note is its own: every
    // core takes notes until none are left. The set comes out the same.
    auto decode = [] (Job& job, juce::OggVorbisAudioFormat& ogg)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (
            ogg.createReaderFor (new juce::MemoryInputStream (job.data, (size_t) job.dataSize, false), true));
        if (reader == nullptr) return;
        auto& z = job.zone;
        z.sampleRate = reader->sampleRate;
        z.length = (int) reader->lengthInSamples;
        juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), z.length);
        reader->read (&buf, 0, z.length, 0, true, true);
        auto toShort = [&buf, &z] (int channel, std::vector<int16_t>& dest)
        {
            const float* src = buf.getReadPointer (channel);
            dest.resize ((size_t) z.length);
            for (int i = 0; i < z.length; ++i)
                dest[(size_t) i] = (int16_t) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, src[i]) * 32767.0f);
        };
        toShort (0, z.left);
        toShort (buf.getNumChannels() > 1 ? 1 : 0, z.right);
        z.loopStart = juce::jlimit (0, z.length, z.loopStart);
        z.loopEnd = juce::jlimit (0, z.length, z.loopEnd);
        if (z.loopEnd - z.loopStart < 64) z.loopStart = z.loopEnd = 0;
        job.ok = true;
    };
    std::atomic<size_t> next { 0 };
    auto worker = [&jobs, &next, &decode]
    {
        juce::OggVorbisAudioFormat ogg;
        for (size_t j = next++; j < jobs.size(); j = next++) decode (jobs[j], ogg);
    };
    const int helpers = juce::jlimit (0, 15, juce::SystemStats::getNumCpus() - 1);
    std::vector<std::thread> threads;
    for (int t = 0; t < helpers; ++t) threads.emplace_back (worker);
    worker();
    for (auto& t : threads) t.join();

    int notes = 0;
    for (auto& job : jobs)
    {
        if (! job.ok) { ++problems; continue; }
        out.set.zones[job.instrument].push_back (std::move (job.zone));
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
