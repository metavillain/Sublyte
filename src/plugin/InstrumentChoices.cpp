#include "InstrumentChoices.h"

#include "MidiMap.h"

juce::File InstrumentChoices::defaultFile()
{
    return MidiMap::defaultFile().getSiblingFile ("instruments.xml");
}

InstrumentChoices::InstrumentChoices (juce::File f) : file (std::move (f))
{
    load();
}

void InstrumentChoices::set (int instrument, bool isOn)
{
    if (instrument < 0 || instrument >= sub::numInstruments() || sub::isOn (on, instrument) == isOn) return;
    const auto bit = (sub::InstrumentMask) 1 << instrument;
    on = isOn ? (on | bit) : (on & ~bit);
    save();
}

bool InstrumentChoices::reloadIfChanged()
{
    const auto t = file.existsAsFile() ? file.getLastModificationTime() : juce::Time();
    if (t == loadedTime) return false;
    load();
    return true;
}

void InstrumentChoices::load()
{
    on = sub::allInstruments;
    unknownOff.clear();
    loadedTime = file.existsAsFile() ? file.getLastModificationTime() : juce::Time();
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("SublyteInstruments")) return;   // none yet, or unreadable: all on
    for (auto* e : xml->getChildWithTagNameIterator ("OFF"))
    {
        const auto name = e->getStringAttribute ("name");
        int found = -1;
        for (int i = 0; i < sub::numInstruments(); ++i)
            if (name == sub::instrumentName (i)) found = i;
        if (found >= 0) on &= ~((sub::InstrumentMask) 1 << found);
        else if (name.isNotEmpty()) unknownOff.addIfNotAlreadyThere (name);
    }
}

void InstrumentChoices::save()
{
    juce::XmlElement root ("SublyteInstruments");
    root.setAttribute ("version", 1);
    for (int i = 0; i < sub::numInstruments(); ++i)
        if (! sub::isOn (on, i)) root.createNewChildElement ("OFF")->setAttribute ("name", sub::instrumentName (i));
    for (auto& name : unknownOff)
        root.createNewChildElement ("OFF")->setAttribute ("name", name);
    file.getParentDirectory().createDirectory();
    // written to a temporary file, then swapped in: a crash mid-save never
    // leaves a half-written list
    juce::TemporaryFile temp (file);
    if (root.writeTo (temp.getFile()) && temp.overwriteTargetFileWithTemporary())
        loadedTime = file.getLastModificationTime();
}
