#include "PluginProcessor.h"

#include "../engine/Sounds.h"
#include "Parameters.h"
#include "PluginEditor.h"
#include "SampleBank.h"

#include <thread>

namespace
{
const char* knobNames[9] = { "blend", "tone", "attack", "release", "width", "move", "air", "shape", "space" };
constexpr uint32_t firstSeed = 1;   // a new Sublyte always starts on the same loop
}

SublyteProcessor::SublyteProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout()),
      instruments (InstrumentChoices::defaultFile()),
      midiMap (MidiMap::defaultFile())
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
        lockRaw[l] = raw (ids::layerParam (l, "lock"));
    }
    lockRaw[chordsLock] = raw (ids::loopLock);

    // rules.md "MIDI control": the buttons a DAW presses through parameters
    rollParam = apvts.getParameter (ids::roll);
    backParam = apvts.getParameter (ids::back);
    playParam = apvts.getParameter (ids::play);
    for (auto* p : { rollParam, backParam, playParam }) p->addListener (this);

    // everything MIDI learn can assign: every parameter, and each mood button
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            Target t;
            t.id = r->paramID;
            t.param = r;
            t.kind = (r == rollParam || r == backParam || r == playParam) ? Kind::trigger
                   : dynamic_cast<juce::AudioParameterBool*> (r) != nullptr ? Kind::toggle
                   : Kind::knob;
            targets.push_back (t);
        }
    for (int m = 0; m < sub::numMoods; ++m)
        targets.push_back ({ "mood:" + juce::String (m), Kind::mood, nullptr, m });
    rebuildSourceTable();

    for (auto& s : chordSlots) s = 0;
    rollDiceWithSeed (firstSeed);
    // rules.md "More strings and an instrument panel": a new Sublyte's starting
    // instruments that are off on this computer change, as turning them off
    // would (a project that opens afterwards is played as it was saved)
    moveOffInstruments (firstSeed);
    startTimerHz (30);
}

SublyteProcessor::~SublyteProcessor()
{
    stopTimer();
    for (auto* p : { rollParam, backParam, playParam }) p->removeListener (this);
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
    lastController.fill (0);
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

void SublyteProcessor::setLocked (int what, bool locked)
{
    if (what >= 0 && what < sub::numLayers) setPlain (ids::layerParam (what, "lock"), locked ? 1.0f : 0.0f);
    else if (what == chordsLock) setPlain (ids::loopLock, locked ? 1.0f : 0.0f);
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
    if (s.touches (chordsLock))
    {
        for (int i = 0; i < sub::maxChords; ++i) chordSlots[(size_t) i] = s.chords[(size_t) i];
        seed = s.seed;
    }
    for (int l = 0; l < sub::numLayers; ++l)
    {
        if (! s.touches (l)) continue;
        setPlain (ids::layerParam (l, "sound"), s.sound[l]);
        setPlain (ids::layerParam (l, "octave"), s.octave[l]);
        for (int k = 0; k < 9; ++k) setPlain (ids::layerParam (l, knobNames[k]), s.knobs[l][k]);
    }
}

// ---------------------------------------------------------------------------
// Instruments on and off (rules.md "More strings and an instrument panel")

bool SublyteProcessor::layerHasInstrumentOn (int layer, sub::InstrumentMask on) const
{
    for (int p = 0; p < sub::numPresets (layer); ++p)
        if (sub::isOn (on, sub::instrumentOf (layer, p))) return true;
    return false;
}

bool SublyteProcessor::changeIfOff (Snapshot& s, int layer, uint32_t changeSeed) const
{
    const auto on = instruments.mask();
    const int current = (int) s.sound[layer];
    const int instrument = sub::instrumentOf (layer, current);
    if (instrument < 0 || sub::isOn (on, instrument)) return false;   // Blank Synth is not an instrument
    const int next = sub::rollSound (layer, current, changeSeed, on);
    if (next == current) return false;   // nothing on to change to (a list edited by hand)
    // it arrives as made, as a rolled sound does
    s.sound[layer] = (float) next;
    for (int k = 0; k < 9; ++k) s.knobs[layer][k] = 0.5f;
    s.octave[layer] = 0.0f;
    return true;
}

void SublyteProcessor::moveOffInstruments (uint32_t changeSeed)
{
    // A roll or Back waiting for its bar lands on instruments that are on.
    commitIfInPlace();
    if (takeBackWaiting())
    {
        while (readingPending.load()) std::this_thread::yield();
        for (int l = 0; l < sub::numLayers; ++l)
            if (pending.touches (l)) changeIfOff (pending, l, changeSeed + (uint32_t) l);
        pendingState.store (waitingForBar);
    }

    // What plays now changes at once, a locked layer too (it stays locked).
    // Not a step Back can undo.
    auto now = snapshot();
    for (int l = 0; l < sub::numLayers; ++l)
    {
        if (! changeIfOff (now, l, changeSeed + (uint32_t) l)) continue;
        setPlain (ids::layerParam (l, "sound"), now.sound[l]);
        setPlain (ids::layerParam (l, "octave"), now.octave[l]);
        for (int k = 0; k < 9; ++k) setPlain (ids::layerParam (l, knobNames[k]), now.knobs[l][k]);
    }
}

int SublyteProcessor::setInstrumentOn (int instrument, bool on)
{
    if (instrument < 0 || instrument >= sub::numInstruments() || isInstrumentOn (instrument) == on) return -1;
    if (! on)
    {
        // every layer keeps at least one instrument on
        const auto after = instruments.mask() & ~((sub::InstrumentMask) 1 << instrument);
        for (int l = 0; l < sub::numLayers; ++l)
            if (sub::presetOf (l, instrument) >= 0 && ! layerHasInstrumentOn (l, after)) return l;
    }
    instruments.set (instrument, on);
    ++instrumentsChanged;
    if (! on)
    {
        uint32_t s = 0;
        while (s == 0) s = (uint32_t) juce::Random::getSystemRandom().nextInt();
        moveOffInstruments (s);
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Rolls and Back, landing on the next bar (rules.md "MIDI control")

SublyteProcessor::Waiting SublyteProcessor::waiting() const
{
    if (pendingState.load() != waitingForBar) return Waiting::nothing;
    return pendingIsBack ? Waiting::back : Waiting::roll;
}

void SublyteProcessor::schedule (const Snapshot& wanted, bool isBack, std::vector<Snapshot> popped)
{
    // Back can reach an instrument that has been turned off since: it changes
    // as turning it off would have (the history keeps it, for when it is on again)
    auto target = wanted;
    for (int l = 0; l < sub::numLayers; ++l)
        if (target.touches (l)) changeIfOff (target, l, target.seed + (uint32_t) l);

    if (! engine.status.playing.load())
    {
        restore (target);   // stopped: at once
        return;
    }
    // The audio thread reads `pending` only while it is in place. It says it is
    // reading before it looks at the state, so a read that began before the last
    // change was made the saved state is waited out here.
    while (readingPending.load()) std::this_thread::yield();
    pending = target;
    pendingIsBack = isBack;
    pendingPopped = std::move (popped);
    pendingState.store (waitingForBar);
}

bool SublyteProcessor::takeBackWaiting()
{
    int expected = waitingForBar;
    if (pendingState.compare_exchange_strong (expected, idle)) return true;
    commitIfInPlace();   // it landed on its bar just now
    return false;
}

void SublyteProcessor::cancelWaiting()
{
    if (! takeBackWaiting()) return;
    if (pendingIsBack)
        for (auto it = pendingPopped.rbegin(); it != pendingPopped.rend(); ++it) history.push_back (*it);
    else if (! history.empty())
        history.pop_back();   // the roll never happened
    pendingPopped.clear();
}

void SublyteProcessor::commitIfInPlace()
{
    if (pendingState.load() != inPlace) return;
    restore (pending);   // the parameters catch up with what is already playing
    pendingPopped.clear();
    pendingState.store (idle);
}

void SublyteProcessor::rollWithSeed (uint32_t s)
{
    bool anything = ! isLocked (chordsLock);
    for (int l = 0; l < sub::numLayers; ++l) anything = anything || ! isLocked (l);
    if (! anything) return;

    commitIfInPlace();
    cancelWaiting();   // another Roll replaces a waiting one; nothing waits after this

    const auto before = snapshot();
    Snapshot next = before;
    next.touched = 0;
    if (! isLocked (chordsLock))
    {
        const auto rolled = sub::roll (currentLoop(), s);
        for (int i = 0; i < sub::maxChords; ++i) next.chords[(size_t) i] = pack (rolled.chords[(size_t) i]);
        next.seed = rolled.seed;
        next.touched |= (uint8_t) (1 << chordsLock);
    }
    for (int l = 0; l < sub::numLayers; ++l)
    {
        if (isLocked (l)) continue;
        next.sound[l] = (float) sub::rollSound (l, (int) before.sound[l], s, instruments.mask());
        // a rolled sound arrives as made
        for (int k = 0; k < 9; ++k) next.knobs[l][k] = 0.5f;
        next.octave[l] = 0.0f;
        next.touched |= (uint8_t) (1 << l);
    }

    history.push_back (before);
    if ((int) history.size() > maxHistory) history.erase (history.begin());
    schedule (next, false, {});
}

void SublyteProcessor::goBack()
{
    commitIfInPlace();
    std::vector<Snapshot> popped;
    const bool wasWaiting = pendingState.load() == waitingForBar;
    if (wasWaiting && takeBackWaiting())
    {
        if (! pendingIsBack)
        {
            // Back while a roll waits: the roll never happens
            if (! history.empty()) history.pop_back();
            return;
        }
        // Back again while one waits: one step further back, from the same bar
        popped = std::move (pendingPopped);
        pendingPopped.clear();
    }
    if (! history.empty())
    {
        popped.push_back (history.back());
        history.pop_back();
    }
    if (popped.empty()) return;
    const auto target = popped.back();
    schedule (target, true, std::move (popped));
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

sub::Loop SublyteProcessor::loopFrom (const Snapshot* over) const
{
    auto l = currentLoop();
    if (over != nullptr && over->touches (chordsLock))
    {
        for (int i = 0; i < sub::maxChords; ++i) l.chords[(size_t) i] = unpack (over->chords[(size_t) i]);
        l.seed = over->seed;
    }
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

// ---------------------------------------------------------------------------
// MIDI control (rules.md "MIDI control")

int SublyteProcessor::targetIndex (const juce::String& id) const
{
    for (size_t i = 0; i < targets.size(); ++i)
        if (targets[i].id == id) return (int) i;
    return -1;
}

void SublyteProcessor::rebuildSourceTable()
{
    for (auto& s : sourceTable) s.store (-1, std::memory_order_relaxed);
    for (auto& [target, source] : midiMap.entries())
        if (const int t = targetIndex (target); t >= 0 && source >= 0 && source < midisource::count)
            sourceTable[(size_t) source].store ((int16_t) t, std::memory_order_relaxed);
}

void SublyteProcessor::startLearning (const juce::String& target)
{
    learnTarget = targetIndex (target);
}

juce::String SublyteProcessor::learningTarget() const
{
    const int t = learnTarget.load();
    return t >= 0 ? targets[(size_t) t].id : juce::String();
}

juce::String SublyteProcessor::midiAssignment (const juce::String& target) const
{
    return midisource::describe (midiMap.sourceFor (target));
}

void SublyteProcessor::forgetMidi (const juce::String& target)
{
    midiMap.forget (target);
    rebuildSourceTable();
}

// Called on whichever thread changed the parameter, every time it changes, so
// a press shorter than an audio block is not missed.
void SublyteProcessor::parameterValueChanged (int index, float value)
{
    const bool on = value >= 0.5f;
    auto pressed = [on] (std::atomic<bool>& was) { return ! was.exchange (on) && on; };
    if (rollParam != nullptr && index == rollParam->getParameterIndex() && pressed (rollWasOn)) requests.fetch_or (requestRoll);
    if (backParam != nullptr && index == backParam->getParameterIndex() && pressed (backWasOn)) requests.fetch_or (requestBack);
    if (playParam != nullptr && index == playParam->getParameterIndex() && pressed (playWasOn)) requests.fetch_or (requestPlay);
}

void SublyteProcessor::press (const Target& t)
{
    switch (t.kind)
    {
        case Kind::toggle:  t.param->setValueNotifyingHost (t.param->getValue() < 0.5f ? 1.0f : 0.0f); break;
        case Kind::trigger: requests.fetch_or (t.param == rollParam ? requestRoll : t.param == backParam ? requestBack : requestPlay); break;
        case Kind::mood:    moodRequest.store (t.mood + 1); break;
        case Kind::knob:    break;   // knobs follow a controller knob, not a press
    }
}

void SublyteProcessor::handlePendingActions()
{
    commitIfInPlace();

    // A change waiting for a bar the audio is not running to reach (the audio
    // stopped): place it now rather than never.
    const auto blocks = blocksProcessed.load();
    ticksWithoutAudio = blocks == blocksAtLastTick ? ticksWithoutAudio + 1 : 0;
    blocksAtLastTick = blocks;
    if (ticksWithoutAudio > 10)
    {
        int expected = waitingForBar;
        if (pendingState.compare_exchange_strong (expected, idle))
        {
            restore (pending);
            pendingPopped.clear();
        }
    }

    if (const int t = learnedTarget.exchange (-1); t >= 0 && t < (int) targets.size())
    {
        midiMap.assign (targets[(size_t) t].id, learnedSource.load());
        rebuildSourceTable();
    }

    const int r = requests.fetch_and (requestPlay);   // play / stop is the audio thread's
    if (r & requestRoll) rollDice();
    if (r & requestBack) goBack();
    if (const int m = moodRequest.exchange (0); m > 0) applyMood (m - 1);

    // another Sublyte (the app, another track) changed the assignments
    if (++ticksSinceFileCheck >= 30)
    {
        ticksSinceFileCheck = 0;
        if (midiMap.reloadIfChanged()) rebuildSourceTable();
        // the instrument list: for the menus and the dice from now on; what
        // plays here does not change (rules.md "More strings and an instrument panel")
        if (instruments.reloadIfChanged()) ++instrumentsChanged;
    }
}

// ---------------------------------------------------------------------------

sub::EngineParams SublyteProcessor::engineParams (const Snapshot* over) const
{
    sub::EngineParams p;
    for (int l = 0; l < sub::numLayers; ++l)
    {
        auto& r = layerRaw[l];
        auto& lp = p.layers[l];
        lp.on = r.on->load() > 0.5f;
        lp.level = r.level->load();
        const Snapshot* o = over != nullptr && over->touches (l) ? over : nullptr;
        lp.preset = (int) (o != nullptr ? o->sound[l] : r.sound->load());
        float* k[9] = { &lp.knobs.blend, &lp.knobs.tone, &lp.knobs.attack, &lp.knobs.release, &lp.knobs.width,
                        &lp.knobs.movement, &lp.knobs.air, &lp.knobs.shape, &lp.knobs.space };
        for (int i = 0; i < 9; ++i) *k[i] = o != nullptr ? o->knobs[l][i] : r.knobs[i]->load();
        lp.knobs.octave = (int) std::lround (o != nullptr ? o->octave[l] : r.octave->load());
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
    return p;
}

void SublyteProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n <= 0) return;
    blocksProcessed.fetch_add (1, std::memory_order_relaxed);

    // Play / stop pressed on a controller or by a DAW: the app's own transport only
    if (requests.load (std::memory_order_relaxed) & requestPlay)
    {
        requests.fetch_and (~requestPlay);
        if (! hostTransport.load()) setPlaying (! ownPlaying.load());
    }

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

    // MIDI: controller assignments and MIDI learn first (an assigned knob or pad
    // does not play), then the notes for the engine.
    int count = 0;
    for (const auto meta : midi)
    {
        if (count >= (int) midiScratch.size()) break;
        const auto m = meta.getMessage();

        int source = -1, value = 0;
        bool pressed = false;
        if (m.isController() && m.getControllerNumber() != 64 && m.getControllerNumber() < 120)   // not sustain, not channel modes
        {
            source = midisource::make (false, m.getChannel(), m.getControllerNumber());
            value = m.getControllerValue();
            auto& last = lastController[(size_t) (source % 2048)];
            pressed = value >= 64 && last < 64;
            last = (uint8_t) value;
        }
        else if (m.isNoteOnOrOff())
        {
            source = midisource::make (true, m.getChannel(), m.getNoteNumber());
            pressed = m.isNoteOn();
        }
        if (source >= 0)
        {
            if (const int learning = learnTarget.load(); learning >= 0)
            {
                const bool note = midisource::isNote (source);
                // a knob learns a controller knob; a button or mood learns either
                const bool fits = note ? (m.isNoteOn() && targets[(size_t) learning].kind != Kind::knob) : true;
                if (fits)
                {
                    learnedSource.store (source);
                    learnedTarget.store (learning);
                    learnTarget.store (-1);
                    continue;
                }
            }
            if (const int ti = sourceTable[(size_t) source].load (std::memory_order_relaxed); ti >= 0)
            {
                const auto& target = targets[(size_t) ti];
                if (target.kind == Kind::knob)
                {
                    if (! midisource::isNote (source)) target.param->setValueNotifyingHost ((float) value / 127.0f);
                }
                else if (pressed)
                {
                    press (target);
                }
                continue;
            }
        }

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

    // A roll or Back waiting for the next bar: where in this block it lands.
    const double perSample = t.bpm / 60.0 / sampleRateCopy;
    int split = -1;
    if (pendingState.load() == waitingForBar)
    {
        int at = 0;
        if (t.playing)
        {
            const double bar = t.beatsPerBar > 0.0 ? t.beatsPerBar : 4.0;
            const double next = std::ceil (t.ppq / bar - 1.0e-9) * bar;
            at = (int) std::lround ((next - t.ppq) / perSample);
        }
        if (at < n) split = juce::jmax (0, at);
    }

    // The settings to play: the parameters, or a change already in place that
    // the message thread has not yet made the saved state.
    auto setEngine = [this]
    {
        readingPending.store (true);
        if (pendingState.load() == inPlace)
        {
            engine.setParams (engineParams (&pending));
            engine.setLoop (loopFrom (&pending));
        }
        else
        {
            engine.setParams (engineParams (nullptr));
            engine.setLoop (currentLoop());
        }
        readingPending.store (false);
    };
    auto putInPlace = [this]
    {
        int expected = waitingForBar;
        pendingState.compare_exchange_strong (expected, inPlace);   // fails only if it was cancelled
    };

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);
    float* left = buffer.getWritePointer (0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    if (right == nullptr)
    {
        if ((int) scratchRight.size() < n) scratchRight.resize ((size_t) n);   // only if the host broke its promise
        right = scratchRight.data();
    }

    if (split == 0) putInPlace();
    setEngine();
    if (split > 0)
    {
        // up to the bar as it was, from the bar the new loop
        int k = 0;
        while (k < count && midiScratch[(size_t) k].offset < split) ++k;
        engine.process (left, right, split, t, midiScratch.data(), k);
        for (int i = k; i < count; ++i) midiScratch[(size_t) i].offset -= split;
        putInPlace();
        setEngine();
        sub::Transport after = t;
        if (t.playing) after.ppq += split * perSample;
        engine.process (left + split, right + split, n - split, after, midiScratch.data() + k, count - k);
    }
    else
    {
        engine.process (left, right, n, t, midiScratch.data(), count);
    }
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
    // The locks are parameters now; this copy is for Sublyte 0.1.0, which reads
    // them from here. "01001": the layers' sounds, then the chords.
    juce::String lockText;
    for (int i = 0; i <= chordsLock; ++i) lockText << (isLocked (i) ? "1" : "0");
    loop->setAttribute ("locks", lockText);
    copyXmlToBinary (root, destData);
}

void SublyteProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("SublyteState")) return;

    // A different project: nothing waits for a bar, and Back is for this
    // session's rolls, not across projects.
    pendingState.store (idle);
    pendingPopped.clear();
    history.clear();

    bool hasLockParameters = false;
    if (auto* params = xml->getChildByName (apvts.state.getType()))
    {
        hasLockParameters = params->getChildByAttribute ("id", ids::loopLock) != nullptr;
        apvts.replaceState (juce::ValueTree::fromXml (*params));
    }
    // A button saved mid-press must not act on opening. (Its value is kept: a
    // DAW expects a parameter to re-open as it was saved.)
    requests.store (0);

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
        // a project saved by 0.1.0 keeps its locks here only
        if (! hasLockParameters)
        {
            const auto lockText = loop->getStringAttribute ("locks");
            for (int i = 0; i <= chordsLock; ++i) setLocked (i, i < lockText.length() && lockText[i] == '1');
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SublyteProcessor();
}
