#include "PluginProcessor.h"

#include "../engine/Sounds.h"
#include "Parameters.h"
#include "PluginEditor.h"
#include "SampleBank.h"

namespace
{
const char* knobNames[9] = { "blend", "tone", "attack", "release", "width", "move", "air", "shape", "space" };
constexpr uint32_t firstSeed = 1;   // a new Sublyte always starts on the same loop
}

SublyteProcessor::SublyteProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    auto raw = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    mood = raw (ids::mood);
    key = raw (ids::key);
    chords = raw (ids::chords);
    bars = raw (ids::bars);
    tempo = raw (ids::tempo);
    variation = raw (ids::variation);
    arpRate = raw (ids::arpRate);
    space = raw (ids::space);
    spaceSize = raw (ids::spaceSize);
    volume = raw (ids::volume);
    brightness = raw (ids::brightness);
    softness = raw (ids::softness);
    motion = raw (ids::motion);
    density = raw (ids::density);
    for (int l = 0; l < sub::numLayers; ++l)
    {
        auto& r = layerRaw[l];
        r.on = raw (ids::layerParam (l, "on"));
        r.level = raw (ids::layerParam (l, "level"));
        r.sound = raw (ids::layerParam (l, "sound"));
        for (int k = 0; k < 9; ++k) r.knobs[k] = raw (ids::layerParam (l, knobNames[k]));
        r.octave = raw (ids::layerParam (l, "octave"));
    }

    for (auto& s : chordSlots) s = 0;
    for (auto& l : locks) l = false;
    rollDiceWithSeed (firstSeed);
}

bool SublyteProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void SublyteProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    // CLAUDE.md invariant 3: keep our own sample rate (getSampleRate() is 0 in
    // tests) and reset everything that outlives a run.
    sampleRateCopy = sampleRate > 0.0 ? sampleRate : 48000.0;
    engine.prepare (sampleRateCopy, samplesPerBlock);
    engine.setSamples (&SampleBank::get());
    scratchRight.assign ((size_t) juce::jmax (16, samplesPerBlock), 0.0f);
    ownBeat = 0.0;
}

float SublyteProcessor::plain (const juce::String& id) const
{
    return apvts.getRawParameterValue (id)->load();
}

void SublyteProcessor::setPlain (const juce::String& id, float v)
{
    if (auto* param = apvts.getParameter (id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (v));
        param->endChangeGesture();
    }
}

void SublyteProcessor::applyMood (int moodIndex)
{
    moodIndex = juce::jlimit (0, sub::numMoods - 1, moodIndex);
    const auto& m = sub::mood (moodIndex);
    setPlain (ids::mood, (float) moodIndex);
    setPlain (ids::tempo, (float) m.tempo);
    setPlain (ids::space, m.space);
    setPlain (ids::spaceSize, m.size);
}

SublyteProcessor::Snapshot SublyteProcessor::snapshot() const
{
    Snapshot s;
    for (int i = 0; i < sub::maxChords; ++i) s.chords[(size_t) i] = chordSlots[(size_t) i].load();
    s.seed = seed.load();
    for (int l = 0; l < sub::numLayers; ++l)
    {
        s.sound[l] = plain (ids::layerParam (l, "sound"));
        s.octave[l] = plain (ids::layerParam (l, "octave"));
        for (int k = 0; k < 9; ++k) s.knobs[l][k] = plain (ids::layerParam (l, knobNames[k]));
    }
    return s;
}

void SublyteProcessor::restore (const Snapshot& s)
{
    for (int i = 0; i < sub::maxChords; ++i) chordSlots[(size_t) i] = s.chords[(size_t) i];
    seed = s.seed;
    for (int l = 0; l < sub::numLayers; ++l)
    {
        setPlain (ids::layerParam (l, "sound"), s.sound[l]);
        setPlain (ids::layerParam (l, "octave"), s.octave[l]);
        for (int k = 0; k < 9; ++k) setPlain (ids::layerParam (l, knobNames[k]), s.knobs[l][k]);
    }
}

void SublyteProcessor::rollWithSeed (uint32_t s)
{
    bool anything = ! isLocked (chordsLock);
    for (int l = 0; l < sub::numLayers; ++l) anything = anything || ! isLocked (l);
    if (! anything) return;

    history.push_back (snapshot());
    if ((int) history.size() > maxHistory) history.erase (history.begin());

    if (! isLocked (chordsLock)) rollDiceWithSeed (s);
    for (int l = 0; l < sub::numLayers; ++l)
    {
        if (isLocked (l)) continue;
        const int current = (int) plain (ids::layerParam (l, "sound"));
        setPlain (ids::layerParam (l, "sound"), (float) sub::rollSound (l, current, s));
        // a rolled sound arrives as made
        for (int k = 0; k < 9; ++k) setPlain (ids::layerParam (l, knobNames[k]), 0.5f);
        setPlain (ids::layerParam (l, "octave"), 0.0f);
    }
}

void SublyteProcessor::goBack()
{
    if (history.empty()) return;
    restore (history.back());
    history.pop_back();
}

sub::Loop SublyteProcessor::currentLoop() const
{
    sub::Loop l;
    l.mood = (int) mood->load();
    l.key = (int) key->load();
    l.numChords = juce::jlimit (sub::minChords, sub::maxChords, (int) chords->load());
    l.barsPerChord = ids::barsFromIndex ((int) bars->load());
    for (int i = 0; i < sub::maxChords; ++i) l.chords[(size_t) i] = unpack (chordSlots[(size_t) i].load());
    l.seed = seed.load();
    return l;
}

void SublyteProcessor::storeLoop (const sub::Loop& loop)
{
    for (int i = 0; i < sub::maxChords; ++i) chordSlots[(size_t) i] = pack (loop.chords[(size_t) i]);
    seed = loop.seed;
}

void SublyteProcessor::rollDice()
{
    uint32_t s = 0;
    while (s == 0) s = (uint32_t) juce::Random::getSystemRandom().nextInt();
    rollWithSeed (s);
}

void SublyteProcessor::rollDiceWithSeed (uint32_t s)
{
    storeLoop (sub::roll (currentLoop(), s));
}

void SublyteProcessor::setChord (int index, sub::Chord chord)
{
    if (index >= 0 && index < sub::maxChords) chordSlots[(size_t) index] = pack (chord);
}

void SublyteProcessor::setPlaying (bool shouldPlay)
{
    if (shouldPlay) restartOwn = true;   // the loop starts from its first chord
    ownPlaying = shouldPlay;
}

void SublyteProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n <= 0) return;

    sub::EngineParams p;
    for (int l = 0; l < sub::numLayers; ++l)
    {
        auto& r = layerRaw[l];
        auto& lp = p.layers[l];
        lp.on = r.on->load() > 0.5f;
        lp.level = r.level->load();
        lp.preset = (int) r.sound->load();
        float* k[9] = { &lp.knobs.blend, &lp.knobs.tone, &lp.knobs.attack, &lp.knobs.release, &lp.knobs.width,
                        &lp.knobs.movement, &lp.knobs.air, &lp.knobs.shape, &lp.knobs.space };
        for (int i = 0; i < 9; ++i) *k[i] = r.knobs[i]->load();
        lp.knobs.octave = (int) std::lround (r.octave->load());
    }
    p.arpRate = (int) arpRate->load();
    p.variation = variation->load();
    p.space = space->load();
    p.spaceSize = spaceSize->load();
    p.volume = volume->load();
    p.brightness = brightness->load();
    p.softness = softness->load();
    p.motion = motion->load();
    p.density = density->load();
    engine.setParams (p);
    engine.setLoop (currentLoop());

    sub::Transport t;
    bool fromHost = false;
    if (! isStandaloneApp())
        if (auto* host = getPlayHead())
            if (auto pos = host->getPosition())
                if (pos->getPpqPosition().hasValue())
                {
                    fromHost = true;
                    t.playing = pos->getIsPlaying();
                    t.ppq = *pos->getPpqPosition();
                    t.bpm = pos->getBpm().orFallback (120.0);
                    if (auto sig = pos->getTimeSignature())
                        t.beatsPerBar = sig->numerator * 4.0 / juce::jmax (1, sig->denominator);
                }
    hostTransport = fromHost;
    if (! fromHost)
    {
        if (restartOwn.exchange (false)) ownBeat = 0.0;
        t.playing = ownPlaying.load();
        t.ppq = ownBeat;
        t.bpm = tempo->load();
        t.beatsPerBar = 4.0;
        if (t.playing) ownBeat += n * t.bpm / 60.0 / sampleRateCopy;
    }

    int count = 0;
    for (const auto meta : midi)
    {
        if (count >= (int) midiScratch.size()) break;
        const auto m = meta.getMessage();
        sub::MidiNote e;
        e.offset = juce::jlimit (0, n - 1, meta.samplePosition);
        if (m.isNoteOn())                       { e.kind = sub::MidiNote::noteOn; e.note = (uint8_t) m.getNoteNumber(); e.velocity = m.getFloatVelocity(); }
        else if (m.isNoteOff())                 { e.kind = sub::MidiNote::noteOff; e.note = (uint8_t) m.getNoteNumber(); }
        else if (m.isSustainPedalOn())          e.kind = sub::MidiNote::sustainOn;
        else if (m.isSustainPedalOff())         e.kind = sub::MidiNote::sustainOff;
        else if (m.isAllNotesOff() || m.isAllSoundOff()) e.kind = sub::MidiNote::allOff;
        else continue;
        midiScratch[(size_t) count++] = e;
    }

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);
    float* left = buffer.getWritePointer (0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    if (right == nullptr)
    {
        if ((int) scratchRight.size() < n) scratchRight.resize ((size_t) n);   // only if the host broke its promise
        right = scratchRight.data();
    }
    engine.process (left, right, n, t, midiScratch.data(), count);
    if (buffer.getNumChannels() == 1)
        for (int i = 0; i < n; ++i) left[i] = 0.5f * (left[i] + right[i]);
}

juce::AudioProcessorEditor* SublyteProcessor::createEditor()
{
    return new SublyteEditor (*this);
}

void SublyteProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::XmlElement root ("SublyteState");
    root.setAttribute ("version", 1);
    if (auto xml = state.createXml()) root.addChildElement (xml.release());
    auto* loop = root.createNewChildElement ("LOOP");
    loop->setAttribute ("seed", juce::String (seed.load()));
    for (int i = 0; i < sub::maxChords; ++i)
    {
        const auto c = unpack (chordSlots[(size_t) i].load());
        loop->setAttribute ("c" + juce::String (i), juce::String (c.degree) + "," + juce::String ((int) c.shape));
    }
    juce::String lockText;   // "01001": the layers' sounds, then the chords
    for (auto& l : locks) lockText << (l.load() ? "1" : "0");
    loop->setAttribute ("locks", lockText);
    copyXmlToBinary (root, destData);
}

void SublyteProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("SublyteState")) return;
    if (auto* params = xml->getChildByName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*params));
    if (auto* loop = xml->getChildByName ("LOOP"))
    {
        seed = (uint32_t) loop->getStringAttribute ("seed", "1").getLargeIntValue();
        for (int i = 0; i < sub::maxChords; ++i)
        {
            juce::StringArray parts;
            parts.addTokens (loop->getStringAttribute ("c" + juce::String (i), "0,0"), ",", "");
            sub::Chord c { (uint8_t) juce::jlimit (0, 6, parts[0].getIntValue()),
                           (sub::Shape) juce::jlimit (0, (int) sub::Shape::count - 1, parts[1].getIntValue()) };
            chordSlots[(size_t) i] = pack (c);
        }
        const auto lockText = loop->getStringAttribute ("locks");
        for (int i = 0; i < (int) locks.size(); ++i) locks[(size_t) i] = lockText[i] == '1';
    }
    history.clear();   // Back is for this session's rolls, not across projects
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SublyteProcessor();
}
