#pragma once

namespace med
{

struct Song
{
    Content content;
    double bpm = 120.0;
    Meter meter;
};

/** Every track of a standard MIDI file on one clip, in our resolution. Nothing if it isn't one. */
std::optional<Song> readMidi (juce::InputStream&);
juce::MemoryBlock writeMidi (const Song&);

/** A clip as text, for a plug-in's state, with the notes' tags (a MIDI file has no place for them). decode() takes nothing that is damaged. */
juce::String encode (const Content&);
std::optional<Content> decode (const juce::String&);

} // namespace med
