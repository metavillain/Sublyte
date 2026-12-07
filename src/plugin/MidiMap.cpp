#include "MidiMap.h"

#include <juce_audio_basics/juce_audio_basics.h>

juce::String midisource::describe (int s)
{
    if (s < 0 || s >= count) return {};
    const auto where = ", channel " + juce::String (channel (s));
    if (isNote (s)) return "note " + juce::MidiMessage::getMidiNoteName (number (s), true, true, 3) + where;
    return "CC " + juce::String (number (s)) + where;
}

juce::File MidiMap::defaultFile()
{
    const auto overrideDir = juce::SystemStats::getEnvironmentVariable ("SUBLYTE_SETTINGS_DIR", {});
    if (overrideDir.isNotEmpty())
        return juce::File (overrideDir).getChildFile ("midi-map.xml");
   #if JUCE_MAC
    const auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support/Sublyte");
   #else
    const auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Sublyte");
   #endif
    return dir.getChildFile ("midi-map.xml");
}

MidiMap::MidiMap (juce::File f) : file (std::move (f))
{
    load();
}

int MidiMap::sourceFor (const juce::String& target) const
{
    for (auto& [t, s] : map)
        if (t == target) return s;
    return -1;
}

void MidiMap::assign (const juce::String& target, int source)
{
    if (source < 0 || source >= midisource::count || target.isEmpty()) return;
    // one control per knob or pad: the source leaves whatever had it
    map.erase (std::remove_if (map.begin(), map.end(), [&] (auto& e) { return e.first == target || e.second == source; }), map.end());
    map.emplace_back (target, source);
    save();
}

void MidiMap::forget (const juce::String& target)
{
    const auto before = map.size();
    map.erase (std::remove_if (map.begin(), map.end(), [&] (auto& e) { return e.first == target; }), map.end());
    if (map.size() != before) save();
}

bool MidiMap::reloadIfChanged()
{
    const auto t = file.existsAsFile() ? file.getLastModificationTime() : juce::Time();
    if (t == loadedTime) return false;
    load();
    return true;
}

void MidiMap::load()
{
    map.clear();
    loadedTime = file.existsAsFile() ? file.getLastModificationTime() : juce::Time();
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("SublyteMidiMap")) return;   // none yet, or unreadable: start empty
    for (auto* e : xml->getChildWithTagNameIterator ("MAP"))
    {
        const auto target = e->getStringAttribute ("target");
        const bool note = e->getStringAttribute ("type") == "note";
        const int channel = e->getIntAttribute ("channel", 0), number = e->getIntAttribute ("number", -1);
        if (target.isEmpty() || channel < 1 || channel > 16 || number < 0 || number > 127) continue;
        map.emplace_back (target, midisource::make (note, channel, number));
    }
}

void MidiMap::save()
{
    juce::XmlElement root ("SublyteMidiMap");
    root.setAttribute ("version", 1);
    for (auto& [target, s] : map)
    {
        auto* e = root.createNewChildElement ("MAP");
        e->setAttribute ("target", target);
        e->setAttribute ("type", midisource::isNote (s) ? "note" : "cc");
        e->setAttribute ("channel", midisource::channel (s));
        e->setAttribute ("number", midisource::number (s));
    }
    file.getParentDirectory().createDirectory();
    // written to a temporary file, then swapped in: a crash mid-save never
    // leaves a half-written map
    juce::TemporaryFile temp (file);
    if (root.writeTo (temp.getFile()) && temp.overwriteTargetFileWithTemporary())
        loadedTime = file.getLastModificationTime();
}
