// SampleBuilder: turns the raw VSCO 2 CE recordings into Sublyte's sample set.
//
//   SampleBuilder <raw dir> <out dir>
//
// raw dir  build/samples-raw (tools/fetch-samples.ps1 downloads it)
// out dir  assets/samples    (committed; embedded into the plugin)
//
// For every recording it
//   1. checks the pitch against the file name with a YIN pitch detector. The
//      library names octaves two ways (the string sections call middle C "C3",
//      the solo violin calls it "C4"), so the detector picks the octave and
//      measures the tuning; Sublyte plays from the measured pitch;
//   2. trims the silence before the note;
//   3. sustained instruments: bakes a crossfade loop into the sustain, so a
//      held chord can last as long as the loop does without a click;
//      plucked ones: cuts the tail and fades it out;
//   4. levels the notes so a chord is even across the keyboard;
//   5. writes Ogg Vorbis plus one line of assets/samples/manifest.txt.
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
const Instrument instruments[] = {
    { "strings", "Strings/Cello Section/susvib",   "_v1_1", true,  0.0,  55.0, 0.0 },
    { "strings", "Strings/Viola Section/susvib",   "_v1_",  true,  55.0, 67.0, 0.0 },
    { "strings", "Strings/Violin Section/susVib",  "_v1",   true,  67.0, 128.0, 0.0 },
    { "violin",  "Strings/Solo Violin/Arco Vib",   "_p",    true,  0.0,  128.0, 0.0 },
    { "harp",    "Strings/Harp",                   "",      false, 38.0, 92.0, 4.0 },
    { "piano",   "Keys/Upright Piano",             "dyn1_", false, 33.0, 96.0, 4.5 },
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

int noteToMidi (const String& token)
{
    // "F#3" -> 54, using C4 = 60. Returns -1 if the token is not a note.
    if (token.length() < 2) return -1;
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
// an octave and a bit either side of the expected one. Returns Hz or 0.
double yin (const std::vector<float>& x, int start, double sr, double expectedHz)
{
    const double expectedPeriod = sr / expectedHz;
    const int tauMax = (int) std::ceil (expectedPeriod * 2.3);
    const int tauMin = std::max (2, (int) std::floor (expectedPeriod / 2.3));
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
    for (auto& old : outDir.findChildFiles (File::findFiles, false, "*.ogg"))
        old.deleteFile();

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    juce::OggVorbisAudioFormat ogg;

    std::vector<Result> results;
    int pitchErrors = 0;
    int64_t totalFrames = 0;

    std::cout << "instrument  source                                   name   measured  cents   snr dB  length s\n";

    for (auto& inst : instruments)
    {
        auto files = rawDir.getChildFile (inst.folder).findChildFiles (File::findFiles, false, "*.wav");
        files.sort();
        for (auto& f : files)
        {
            if (inst.keepToken.isNotEmpty() && ! f.getFileName().contains (inst.keepToken))
                continue;
            const int named = pitchFromName (f);
            if (named < 0) { std::cout << "  ? no note in name: " << f.getFileName() << "\n"; continue; }

            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
            if (! reader) { std::cout << "  ! unreadable: " << f.getFileName() << "\n"; ++pitchErrors; continue; }

            const double sr = reader->sampleRate;
            const int len = (int) reader->lengthInSamples;
            juce::AudioBuffer<float> in (2, len);
            reader->read (&in, 0, len, 0, true, true);
            if (reader->numChannels == 1) in.copyFrom (1, 0, in, 0, 0, len);

            std::vector<float> mono ((size_t) len);
            float peak = 0.0f;
            for (int i = 0; i < len; ++i)
            {
                mono[(size_t) i] = 0.5f * (in.getSample (0, i) + in.getSample (1, i));
                peak = std::max (peak, std::abs (mono[(size_t) i]));
            }
            if (peak <= 0.0f) { std::cout << "  ! silent: " << f.getFileName() << "\n"; ++pitchErrors; continue; }

            // 2. Trim: 5 ms before the first sample above -34 dB of the peak.
            int onset = 0;
            while (onset < len && std::abs (mono[(size_t) onset]) < peak * 0.02f) ++onset;
            const int start = std::max (0, onset - (int) (0.005 * sr));
            const float noise = onset > 64 ? rms (in, 0, onset - 32) : 0.0f;
            const double snr = noise > 0.0f ? 20.0 * std::log10 (peak / noise) : 99.0;

            // 1. Pitch: median of five windows after the attack.
            const double namedHz = 440.0 * std::pow (2.0, (named - 69) / 12.0);
            std::vector<double> found;
            for (int k = 0; k < 5; ++k)
                if (auto hz = yin (mono, onset + (int) ((0.25 + 0.15 * k) * sr), sr, namedHz); hz > 0.0)
                    found.push_back (hz);
            double pitch = named;
            bool disagrees = false;
            String note;
            if (found.empty())
            {
                note = "  (no pitch found, using name)";
            }
            else
            {
                std::sort (found.begin(), found.end());
                const double measured = hzToMidi (found[found.size() / 2]);
                const double octaves = std::round ((measured - named) / 12.0);
                const double offBy = measured - (named + 12.0 * octaves);
                if (std::abs (offBy) > 0.5)
                {
                    note = "  !! pitch disagrees with name";
                    disagrees = true;
                    pitch = named + 12.0 * octaves;
                }
                else
                {
                    pitch = measured;
                }
            }
            if (pitch < inst.minPitch || pitch >= inst.maxPitch)
                continue;   // outside this instrument's range: not shipped, so not a problem
            if (disagrees)
                ++pitchErrors;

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

            // 5. Write.
            auto dest = outDir.getChildFile (r.file);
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
            writer.reset();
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
             << "# Recordings: VSCO 2 Community Edition, Versilian Studios (Sam Gossner); upright piano\n"
             << "# by Simon Dalzell (Ivy Audio). CC0 1.0. https://github.com/sgossner/VSCO-2-CE\n"
             << "# instrument\tfile\tpitch\tsampleRate\tlength\tloopStart\tloopEnd\tsource\n";
    for (auto& r : results)
        manifest << r.instrument << "\t" << r.file << "\t" << String (r.pitch, 3) << "\t"
                 << String (r.sampleRate, 0) << "\t" << r.length << "\t" << r.loopStart << "\t"
                 << r.loopEnd << "\t" << r.source << "\n";
    outDir.getChildFile ("manifest.txt").replaceWithText (manifest, false, false, "\n");

    int64_t bytes = 0;
    for (auto& f : outDir.findChildFiles (File::findFiles, false, "*.ogg"))
        bytes += f.getSize();
    std::cout << "\n" << results.size() << " samples, " << String (bytes / 1048576.0, 1) << " MB on disk, "
              << String (totalFrames * 2 * 4 / 1048576.0, 1) << " MB in memory as float; "
              << pitchErrors << " problem(s)\n";
    return pitchErrors;
}
