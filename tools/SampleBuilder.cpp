// SampleBuilder: turns the raw CC0 recordings (VSCO 2 CE, VCSL, sfzinstruments;
// tools/fetch-samples.ps1 lists them) into Sublyte's sample set.
//
//   SampleBuilder <raw dir> <out dir>
//
// raw dir  build/samples-raw (tools/fetch-samples.ps1 downloads it)
// out dir  assets/samples    (committed; embedded into the plugin)
//
// For every recording it
//   1. checks the pitch against the file name with a YIN pitch detector. The
//      libraries name octaves several ways (the string sections call middle C
//      "C3", the solo violin calls it "C4"), so the detector picks the octave
//      and measures the tuning; Sublyte plays from the measured pitch. A
//      folder names every file the same way, so the octave most of its files
//      measure in is the one each file is then measured in (a strong overtone
//      can fool the first, wider look by an octave);
//   2. trims the silence before the note;
//   3. sustained instruments: bakes a crossfade loop into the sustain, so a
//      held chord can last as long as the loop does without a click;
//      plucked ones: cuts the tail and fades it out;
//   4. levels the notes so a chord is even across the keyboard;
//   5. writes Ogg Vorbis plus one line of assets/samples/manifest.txt (a note
//      whose line is the same as last time keeps its file).
//
// The manifest is the contract between this tool and src/plugin/SampleBank.cpp:
//   instrument <TAB> file <TAB> pitch (MIDI, fractional) <TAB> sample rate
//   <TAB> length <TAB> loop start <TAB> loop end (0 0 = no loop) <TAB> source
//
// Exit code: number of recordings whose pitch disagreed with their name by
// more than half a semitone in every octave (0 = all good).

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <vector>

namespace
{
using juce::File;
using juce::String;

struct Instrument
{
    String id;            // permanent: sound presets refer to it
    String folder;        // under the raw dir
    String keepToken;     // file name must contain this ("" = all)
    bool sustained;       // loop it, or let it ring and fade
    double minPitch;      // keep notes whose root is in [minPitch, maxPitch)
    double maxPitch;
    double lengthSec;     // plucked: total length kept
};

// The string section is three recordings joined by register: cellos low,
// violas in the middle, violins on top (MIDI ranges, half-open).
// rules.md "More strings and an instrument panel" adds the rest (append only).
const Instrument instruments[] = {
    { "strings",  "Strings/Cello Section/susvib",   "_v1_1", true,  0.0,  55.0, 0.0 },
    { "strings",  "Strings/Viola Section/susvib",   "_v1_",  true,  55.0, 67.0, 0.0 },
    { "strings",  "Strings/Violin Section/susVib",  "_v1",   true,  67.0, 128.0, 0.0 },
    { "violin",   "Strings/Solo Violin/Arco Vib",   "_p",    true,  0.0,  128.0, 0.0 },
    { "harp",     "Strings/Harp",                   "",      false, 38.0, 92.0, 4.0 },
    { "piano",    "Keys/Upright Piano",             "dyn1_", false, 33.0, 96.0, 4.5 },
    { "violas",   "Strings/Viola Section/susvib",   "_v1_",  true,  0.0,  128.0, 0.0 },
    { "cellos",   "Strings/Cello Section/susvib",   "_v1_1", true,  0.0,  128.0, 0.0 },
    { "cello",    "cello/Samples/sus",              "_mf_d", true,  0.0,  128.0, 0.0 },
    { "erhu",     "erhu/Samples/sus",               "_rr1",  true,  0.0,  128.0, 0.0 },
    { "dantranh", "VCSL/Chordophones/Zithers/Dan Tranh/Normal", "_mf_1", false, 0.0, 128.0, 4.0 },
    { "psaltery", "VCSL/Chordophones/Zithers/Psaltery, Bowed and Plucked/LongBow", "", true, 0.0, 128.0, 0.0 },
    { "lyre",     "cithara/Samples/finger",         "_rr1",  false, 0.0,  128.0, 4.0 },
    { "zither",   "zither/Samples/mel",             "_rr1",  false, 0.0,  128.0, 3.5 },
};

// Recordings left out, and why. The notes either side cover their spot.
const char* const leftOut[][2] = {
    { "cithara_b5_finger_rr1.wav",   "it sounds near A5, not the B5 its name says" },
    { "prime_zither_c7_mel_rr1.flac", "more than half a semitone flat; the B6 below covers it" },
};

constexpr double loopStartSec  = 1.0;   // after the bow attack has settled
constexpr double loopLengthSec = 1.6;
constexpr double crossfadeSec  = 0.4;
constexpr double fadeOutSec    = 0.8;
constexpr float sustainRms     = 0.1f;  // -20 dBFS over the loop
constexpr float pluckRms       = 0.2f;  // -14 dBFS over the first 0.4 s
constexpr float peakLimit      = 0.95f;
constexpr int oggQualityIndex  = 5;     // "160 kbps"

// ---------------------------------------------------------------------------

int noteToMidi (const String& rawToken)
{
    // "F#3" -> 54, using C4 = 60; "eb5" and "Eb5" alike. Returns -1 if the token
    // is not a note.
    if (rawToken.length() < 2) return -1;
    const String token = rawToken.substring (0, 1).toUpperCase() + rawToken.substring (1);
    const String names = "C D EF G A B";
    auto pc = names.indexOfChar (token[0]);
    if (pc < 0 || token[0] == ' ') return -1;
    int i = 1;
    if (token[i] == '#') { ++pc; ++i; }
    else if (token[i] == 'b') { --pc; ++i; }
    auto rest = token.substring (i);
    if (rest.isEmpty() || ! rest.containsOnly ("0123456789")) return -1;
    return (rest.getIntValue() + 1) * 12 + pc;
}

int pitchFromName (const File& f)
{
    auto name = f.getFileNameWithoutExtension();
    if (name.startsWith ("Player_dyn"))   // upright piano, MappingChart.txt: index n -> key 21 + 2n (044 = 108)
        return std::min (108, 21 + 2 * name.fromLastOccurrenceOf ("_", false, false).getIntValue());

    juce::StringArray tokens;
    tokens.addTokens (name, "_", "");
    for (auto& t : tokens)
        if (auto m = noteToMidi (t); m >= 0)
            return m;
    return -1;
}

// YIN (de Cheveigné & Kawahara 2002) on one window, searching periods within
// `range` times the expected one either way (2.3: an octave and a bit; 1.4:
// this octave only). Returns Hz or 0.
double yin (const std::vector<float>& x, int start, double sr, double expectedHz, double range)
{
    const double expectedPeriod = sr / expectedHz;
    const int tauMax = (int) std::ceil (expectedPeriod * range);
    const int tauMin = std::max (2, (int) std::floor (expectedPeriod / range));
    const int w = std::max (2048, tauMax);
    if (start + w + tauMax >= (int) x.size()) return 0.0;

    std::vector<double> d ((size_t) tauMax + 1, 0.0);
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        double s = 0.0;
        for (int j = 0; j < w; ++j)
        {
            const double diff = x[(size_t) (start + j)] - x[(size_t) (start + j + tau)];
            s += diff * diff;
        }
        d[(size_t) tau] = s;
    }

    std::vector<double> cmnd ((size_t) tauMax + 1, 1.0);
    double running = 0.0;
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        running += d[(size_t) tau];
        cmnd[(size_t) tau] = running > 0.0 ? d[(size_t) tau] * tau / running : 1.0;
    }

    int best = -1;
    for (int tau = tauMin; tau < tauMax; ++tau)
    {
        if (cmnd[(size_t) tau] < 0.15)
        {
            while (tau + 1 < tauMax && cmnd[(size_t) tau + 1] < cmnd[(size_t) tau]) ++tau;
            best = tau;
            break;
        }
    }
    if (best < 0)
    {
        best = tauMin;
        for (int tau = tauMin; tau < tauMax; ++tau)
            if (cmnd[(size_t) tau] < cmnd[(size_t) best]) best = tau;
        if (cmnd[(size_t) best] > 0.4) return 0.0;
    }

    double t = best;
    if (best > 1 && best < tauMax)
    {
        const double a = cmnd[(size_t) best - 1], b = cmnd[(size_t) best], c = cmnd[(size_t) best + 1];
        const double den = a - 2.0 * b + c;
        if (std::abs (den) > 1e-12) t += 0.5 * (a - c) / den;
    }
    return sr / t;
}

double hzToMidi (double hz) { return 69.0 + 12.0 * std::log2 (hz / 440.0); }

// The median of five windows after the attack, as a fractional MIDI note; -1 if
// no pitch was found.
double measurePitch (const std::vector<float>& mono, int onset, double sr, double expectedMidi, double range)
{
    const double expectedHz = 440.0 * std::pow (2.0, (expectedMidi - 69.0) / 12.0);
    std::vector<double> found;
    for (int k = 0; k < 5; ++k)
        if (auto hz = yin (mono, onset + (int) ((0.25 + 0.15 * k) * sr), sr, expectedHz, range); hz > 0.0)
            found.push_back (hz);
    if (found.empty()) return -1.0;
    std::sort (found.begin(), found.end());
    return hzToMidi (found[found.size() / 2]);
}

// One recording, read as stereo, with its mono mix, peak and onset (the first
// sample above -34 dB of the peak).
struct Audio
{
    juce::AudioBuffer<float> in;
    std::vector<float> mono;
    double sr = 0.0;
    float peak = 0.0f;
    int onset = 0;
};

bool readAudio (juce::AudioFormatManager& formats, const File& f, Audio& a)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
    if (! reader) return false;
    a.sr = reader->sampleRate;
    const int len = (int) reader->lengthInSamples;
    a.in.setSize (2, len);
    reader->read (&a.in, 0, len, 0, true, true);
    if (reader->numChannels == 1) a.in.copyFrom (1, 0, a.in, 0, 0, len);
    a.mono.assign ((size_t) len, 0.0f);
    a.peak = 0.0f;
    for (int i = 0; i < len; ++i)
    {
        a.mono[(size_t) i] = 0.5f * (a.in.getSample (0, i) + a.in.getSample (1, i));
        a.peak = std::max (a.peak, std::abs (a.mono[(size_t) i]));
    }
    a.onset = 0;
    while (a.onset < len && std::abs (a.mono[(size_t) a.onset]) < a.peak * 0.02f) ++a.onset;
    return true;
}

struct Result
{
    String instrument, file, source;
    double pitch = 0.0;
    double sampleRate = 0.0;
    int length = 0, loopStart = 0, loopEnd = 0;
};

float rms (const juce::AudioBuffer<float>& b, int start, int len)
{
    double s = 0.0;
    int n = 0;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = start; i < start + len && i < b.getNumSamples(); ++i, ++n)
            s += (double) b.getSample (ch, i) * b.getSample (ch, i);
    return n > 0 ? (float) std::sqrt (s / n) : 0.0f;
}

} // namespace

int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::cout << "usage: SampleBuilder <raw dir> <out dir>\n";
        return 100;
    }
    const File rawDir (File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    const File outDir (File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    if (! rawDir.isDirectory())
    {
        std::cout << "No raw recordings in " << rawDir.getFullPathName() << ": run tools\\fetch-samples.ps1\n";
        return 100;
    }
    outDir.createDirectory();

    // A note that comes out exactly as last time keeps its file: an Ogg stream
    // gets a new random serial number each time it is written, so writing it
    // again would change every file's bytes for nothing.
    std::set<String> lastTime;
    {
        juce::StringArray lines;
        lines.addLines (outDir.getChildFile ("manifest.txt").loadFileAsString());
        for (auto& l : lines)
            if (! l.startsWithChar ('#') && l.trim().isNotEmpty()) lastTime.insert (l.trimEnd());
    }
    auto lineOf = [] (const Result& r)
    {
        return r.instrument + "\t" + r.file + "\t" + String (r.pitch, 3) + "\t" + String (r.sampleRate, 0) + "\t"
             + String (r.length) + "\t" + String (r.loopStart) + "\t" + String (r.loopEnd) + "\t" + r.source;
    };
    int kept = 0;

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    juce::OggVorbisAudioFormat ogg;

    std::vector<Result> results;
    int pitchErrors = 0;
    int64_t totalFrames = 0;

    std::cout << "instrument  source                                   name   measured  cents   snr dB  length s\n";

    // Every recording to build, in order.
    struct Job { int entry; File file; int named; };
    std::vector<Job> jobs;
    for (int entry = 0; entry < (int) std::size (instruments); ++entry)
    {
        const auto& inst = instruments[entry];
        auto files = rawDir.getChildFile (inst.folder).findChildFiles (File::findFiles, false, "*.wav;*.flac");
        if (files.isEmpty()) { std::cout << "  ! no recordings in " << inst.folder << "\n"; ++pitchErrors; }
        files.sort();
        for (auto& f : files)
        {
            if (inst.keepToken.isNotEmpty() && ! f.getFileName().contains (inst.keepToken))
                continue;
            const int named = pitchFromName (f);
            if (named < 0) { std::cout << "  ? no note in name: " << f.getFileName() << "\n"; continue; }
            bool skip = false;
            for (auto& [name, why] : leftOut)
                if (f.getFileName() == name) { std::cout << "  - left out: " << name << ": " << why << "\n"; skip = true; }
            if (! skip) jobs.push_back ({ entry, f, named });
        }
    }

    // 1a. How each folder names its octaves: measured over an octave and a bit
    // either side of every name, the most common distance from the name wins.
    // A few notes come out an octave out (a strong overtone fools the search);
    // the vote outnumbers them.
    std::map<int, std::map<int, int>> votes;   // entry -> octaves from the name -> how many
    std::map<size_t, double> firstPitch;        // job -> what the wide look measured
    std::map<size_t, int> firstLook;            // job -> octaves from the name
    for (size_t jobIndex = 0; jobIndex < jobs.size(); ++jobIndex)
    {
        Audio audio;
        const auto& job = jobs[jobIndex];
        if (! readAudio (formats, job.file, audio) || audio.peak <= 0.0f) continue;
        const double m = measurePitch (audio.mono, audio.onset, audio.sr, job.named, 2.3);
        if (m < 0.0) continue;
        firstPitch[jobIndex] = m;
        firstLook[jobIndex] = (int) std::round ((m - job.named) / 12.0);
        ++votes[job.entry][firstLook[jobIndex]];
    }
    std::map<int, int> usualOctaves;
    for (auto& [entry, counts] : votes)
    {
        int most = -1;
        for (auto& [octaves, count] : counts)
            if (count > most) { most = count; usualOctaves[entry] = octaves; }
    }

    for (size_t jobIndex = 0; jobIndex < jobs.size(); ++jobIndex)
    {
        const auto& job = jobs[jobIndex];
        const auto& inst = instruments[job.entry];
        const auto& f = job.file;
        const int named = job.named;

        Audio audio;
        if (! readAudio (formats, f, audio)) { std::cout << "  ! unreadable: " << f.getFileName() << "\n"; ++pitchErrors; continue; }
        if (audio.peak <= 0.0f) { std::cout << "  ! silent: " << f.getFileName() << "\n"; ++pitchErrors; continue; }
        const auto& in = audio.in;
        const auto& mono = audio.mono;
        const double sr = audio.sr;
        const int len = in.getNumSamples();
        const float peak = audio.peak;
        const int onset = audio.onset;

        // 2. Trim: 5 ms before the onset.
        const int start = std::max (0, onset - (int) (0.005 * sr));
        const float noise = onset > 64 ? rms (in, 0, onset - 32) : 0.0f;
        const double snr = noise > 0.0f ? 20.0 * std::log10 (peak / noise) : 99.0;

        // 1b. Pitch: the wide look's, when it landed in the octave the folder's
        // names put it in; otherwise measured again, within that octave only.
        const int octaves = usualOctaves.count (job.entry) > 0 ? usualOctaves[job.entry] : 0;
        const double expected = named + 12.0 * octaves;
        const bool agrees = firstLook.count (jobIndex) > 0 && firstLook[jobIndex] == octaves;
        const double measured = agrees ? firstPitch[jobIndex] : measurePitch (mono, onset, sr, expected, 1.4);
        double pitch = expected;
        bool disagrees = false;
        String note;
        if (firstLook.count (jobIndex) > 0 && ! agrees)
            note << "  (measured " << (firstLook[jobIndex] - octaves) << " octave(s) out at first; checked in its folder's octave)";
        if (measured < 0.0)
        {
            note << "  !! no pitch found in its folder's octave";
            disagrees = true;
        }
        else if (std::abs (measured - expected) > 0.5)
        {
            note << "  !! measured " << String (measured, 2) << ", which disagrees with the name";
            disagrees = true;
        }
        else
        {
            pitch = measured;
        }
        if (pitch < inst.minPitch || pitch >= inst.maxPitch)
            continue;   // outside this instrument's range: not shipped, so not a problem
        if (disagrees)
            ++pitchErrors;

        {
            Result r;
            r.instrument = inst.id;
            r.source = f.getRelativePathFrom (rawDir).replaceCharacter ('\\', '/');
            r.pitch = pitch;
            r.sampleRate = sr;
            r.file = inst.id + "_" + String (juce::roundToInt (pitch)) + ".ogg";

            juce::AudioBuffer<float> out;
            if (inst.sustained)
            {
                // 3a. Loop: end point searched +-25 ms for the best match with the
                // audio just before the loop start, then a baked crossfade.
                const int fade = (int) (crossfadeSec * sr);
                const int loopStart = start + (int) (loopStartSec * sr);
                const int available = len - loopStart - (int) (0.05 * sr);
                const int loopLen = std::min ((int) (loopLengthSec * sr), available);
                if (loopLen < fade * 2) { std::cout << "  ! too short to loop: " << f.getFileName() << "\n"; ++pitchErrors; continue; }

                const int search = (int) (0.025 * sr);
                int bestEnd = loopStart + loopLen;
                double bestCorr = -2.0;
                for (int e = loopStart + loopLen - search; e <= loopStart + loopLen; e += 2)
                {
                    double ab = 0.0, aa = 0.0, bb = 0.0;
                    for (int j = 0; j < fade; j += 4)
                    {
                        const double a = mono[(size_t) (e - fade + j)], b = mono[(size_t) (loopStart - fade + j)];
                        ab += a * b; aa += a * a; bb += b * b;
                    }
                    const double c = ab / std::sqrt (aa * bb + 1e-12);
                    if (c > bestCorr) { bestCorr = c; bestEnd = e; }
                }

                const int outLen = bestEnd - start;
                out.setSize (2, outLen);
                for (int ch = 0; ch < 2; ++ch)
                {
                    out.copyFrom (ch, 0, in, ch, start, outLen);
                    for (int j = 0; j < fade; ++j)
                    {
                        const double t = (double) j / fade;
                        // Equal gain when the two ends match well, equal power when they don't.
                        const double gIn  = bestCorr > 0.5 ? t : std::sin (t * juce::MathConstants<double>::halfPi);
                        const double gOut = bestCorr > 0.5 ? 1.0 - t : std::cos (t * juce::MathConstants<double>::halfPi);
                        const int dst = bestEnd - fade + j;
                        const float v = (float) (in.getSample (ch, dst) * gOut + in.getSample (ch, loopStart - fade + j) * gIn);
                        out.setSample (ch, dst - start, v);
                    }
                }
                r.loopStart = loopStart - start;
                r.loopEnd = outLen;

                // 4. Level by the loop's loudness.
                auto gain = sustainRms / std::max (1.0e-6f, rms (out, r.loopStart, r.loopEnd - r.loopStart));
                gain = std::min (gain, peakLimit / std::max (1.0e-6f, out.getMagnitude (0, outLen)));
                out.applyGain (gain);
            }
            else
            {
                // 3b. Let it ring, then fade out.
                const int outLen = std::min (len - start, (int) (inst.lengthSec * sr));
                out.setSize (2, outLen);
                for (int ch = 0; ch < 2; ++ch)
                    out.copyFrom (ch, 0, in, ch, start, outLen);
                const int fade = std::min (outLen / 2, (int) (fadeOutSec * sr));
                out.applyGainRamp (outLen - fade, fade, 1.0f, 0.0f);

                auto gain = pluckRms / std::max (1.0e-6f, rms (out, 0, (int) (0.4 * sr)));
                gain = std::min (gain, peakLimit / std::max (1.0e-6f, out.getMagnitude (0, outLen)));
                out.applyGain (gain);
            }
            r.length = out.getNumSamples();

            // 5. Write, unless last time's file is this one.
            auto dest = outDir.getChildFile (r.file);
            if (dest.existsAsFile() && lastTime.count (lineOf (r)) > 0)
            {
                ++kept;
            }
            else
            {
                dest.deleteFile();
                std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (dest);
                auto writer = ogg.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                               .withSampleRate (sr)
                                                               .withNumChannels (2)
                                                               .withBitsPerSample (16)
                                                               .withQualityOptionIndex (oggQualityIndex));
                if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples()))
                {
                    std::cout << "  ! could not write " << r.file << "\n";
                    ++pitchErrors;
                    continue;
                }
            }
            totalFrames += r.length;

            std::cout << String (inst.id).paddedRight (' ', 12)
                      << r.source.paddedRight (' ', 41).substring (0, 41)
                      << String (named).paddedLeft (' ', 4)
                      << String (pitch, 2).paddedLeft (' ', 10)
                      << String (juce::roundToInt ((pitch - juce::roundToInt (pitch)) * 100.0)).paddedLeft (' ', 7)
                      << String (juce::roundToInt (snr)).paddedLeft (' ', 9)
                      << String (r.length / sr, 2).paddedLeft (' ', 10)
                      << note << "\n";
            results.push_back (r);
        }
    }

    // Two recordings landing on the same rounded note would overwrite each
    // other's file; refuse rather than ship a silent gap.
    std::map<String, int> seen;
    for (auto& r : results)
        if (++seen[r.file] > 1) { std::cout << "  !! two recordings map to " << r.file << "\n"; ++pitchErrors; }

    String manifest;
    manifest << "# Sublyte sample set, written by tools/SampleBuilder.cpp. Do not edit by hand.\n"
             << "# Recordings, all CC0 1.0 (public domain):\n"
             << "#   VSCO 2 Community Edition, Versilian Studios (Sam Gossner); upright piano by Simon Dalzell\n"
             << "#   (Ivy Audio). https://github.com/sgossner/VSCO-2-CE\n"
             << "#   Versilian Community Sample Library (dan tranh, bowed psaltery). https://github.com/sgossner/VCSL\n"
             << "#   sfzinstruments: the Aliexpress erhu; the Karoryfer x bigcat cello, played by Kamila Borowiak;\n"
             << "#   Cithara Barbarica; the Hungarian zither. https://github.com/sfzinstruments\n"
             << "# instrument\tfile\tpitch\tsampleRate\tlength\tloopStart\tloopEnd\tsource\n";
    for (auto& r : results)
        manifest << lineOf (r) << "\n";
    outDir.getChildFile ("manifest.txt").replaceWithText (manifest, false, false, "\n");

    // files no note uses any more
    std::set<String> used;
    for (auto& r : results) used.insert (r.file);
    for (auto& f : outDir.findChildFiles (File::findFiles, false, "*.ogg"))
        if (used.count (f.getFileName()) == 0) f.deleteFile();

    int64_t bytes = 0;
    for (auto& f : outDir.findChildFiles (File::findFiles, false, "*.ogg"))
        bytes += f.getSize();
    std::cout << "\n" << results.size() << " samples (" << kept << " unchanged), " << String (bytes / 1048576.0, 1)
              << " MB on disk, " << String (totalFrames * 2 * 2 / 1048576.0, 1) << " MB in memory (16-bit); "
              << pitchErrors << " problem(s)\n";
    return pitchErrors;
}
