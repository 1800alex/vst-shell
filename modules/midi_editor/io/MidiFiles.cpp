namespace med
{

std::optional<Song> readMidi (juce::InputStream& in)
{
    juce::MidiFile file;
    if (! file.readFrom (in) || file.getTimeFormat() <= 0) return {};       // (SMPTE time has no beats)
    const double scale = (double) ppq / file.getTimeFormat();
    const auto ticks = [&] (double t) { return (Tick) std::llround (t * scale); };
    Song song;
    song.content.length = 0;
    Tick end = 0;
    bool hasTempo = false, hasMeter = false;
    for (int t = 0; t < file.getNumTracks(); ++t)
    {
        auto track = *file.getTrack (t);
        track.updateMatchedPairs();
        for (const auto* e : track)
        {
            const auto& m = e->message;
            const auto at = ticks (m.getTimeStamp());
            const int channel = std::max (0, m.getChannel() - 1);
            if (m.isNoteOn())
            {
                const auto off = e->noteOffObject != nullptr ? ticks (e->noteOffObject->message.getTimeStamp()) : ticks (track.getEndTime());
                song.content.notes.push_back ({ 0, at, std::max<Tick> (1, off - at), m.getNoteNumber(), m.getVelocity(), channel });
                end = std::max (end, off);
            }
            else if (m.isController())      song.content.points.push_back ({ 0, at, m.getControllerNumber(), m.getControllerValue(), channel });
            else if (m.isPitchWheel())      song.content.points.push_back ({ 0, at, pitchBend, m.getPitchWheelValue(), channel });
            else if (m.isChannelPressure()) song.content.points.push_back ({ 0, at, channelPressure, m.getChannelPressureValue(), channel });
            else if (m.isTempoMetaEvent() && ! std::exchange (hasTempo, true)) song.bpm = 60.0 / std::max (1.0e-3, m.getTempoSecondsPerQuarterNote());
            else if (m.isTimeSignatureMetaEvent() && ! std::exchange (hasMeter, true)) m.getTimeSignatureInfo (song.meter.beats, song.meter.unit);
            end = std::max (end, at);
        }
    }
    song.meter.beats = std::clamp (song.meter.beats, 1, 32);
    song.meter.unit = std::clamp (song.meter.unit, 1, 32);
    const auto bar = song.meter.bar();
    song.content.length = std::max<Tick> (bar, (end + bar - 1) / bar * bar);
    Id last = 0;
    normalise (song.content, last);
    return song;
}

juce::MemoryBlock writeMidi (const Song& song)
{
    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60.0e6 / std::max (1.0, song.bpm))), 0.0);
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (song.meter.beats, song.meter.unit), 0.0);
    struct Event { Tick at; int order; juce::MidiMessage message; };
    std::vector<Event> events;                          // at one time: ends, then controllers, then beginnings
    for (const auto& n : song.content.notes)
    {
        if (n.muted) continue;
        events.push_back ({ n.end(), 0, juce::MidiMessage::noteOff (n.channel + 1, n.pitch) });
        events.push_back ({ n.start, 2, juce::MidiMessage::noteOn (n.channel + 1, n.pitch, (juce::uint8) n.velocity) });
    }
    for (const auto& p : song.content.points)
        events.push_back ({ p.at, 1, p.controller == pitchBend ? juce::MidiMessage::pitchWheel (p.channel + 1, p.value)
                                   : p.controller == channelPressure ? juce::MidiMessage::channelPressureChange (p.channel + 1, p.value)
                                   : juce::MidiMessage::controllerEvent (p.channel + 1, p.controller, p.value) });
    std::stable_sort (events.begin(), events.end(), [] (auto& a, auto& b) { return std::tie (a.at, a.order) < std::tie (b.at, b.order); });
    for (const auto& e : events) track.addEvent (e.message, (double) e.at);
    track.addEvent (juce::MidiMessage::endOfTrack(), (double) std::max (song.content.length, events.empty() ? (Tick) 0 : events.back().at));
    juce::MidiFile file;
    file.setTicksPerQuarterNote ((int) ppq);
    file.addTrack (track);
    juce::MemoryBlock data;
    juce::MemoryOutputStream out (data, false);
    file.writeTo (out);
    out.flush();
    return data;
}

//==============================================================================
juce::String encode (const Content& c)
{
    juce::MemoryOutputStream s;
    s << "med1|" << (juce::int64) c.length << "|";
    for (const auto& n : c.notes) s << (juce::int64) n.start << "," << (juce::int64) n.length << "," << n.pitch << "," << n.velocity << "," << n.channel << "," << (n.muted ? 1 : 0) << (n.tag > 0 ? "," + juce::String (n.tag) : juce::String()) << ";";
    s << "|";
    for (const auto& p : c.points) s << (juce::int64) p.at << "," << p.controller << "," << p.value << "," << p.channel << ";";
    return s.toString();
}

std::optional<Content> decode (const juce::String& text)
{
    const auto parts = juce::StringArray::fromTokens (text, "|", {});
    if (parts.size() != 4 || parts[0] != "med1") return {};
    constexpr Tick most = Tick (1) << 40;
    bool good = true;
    const auto rows = [&] (const juce::String& s, int fields, int optional = 0)
    {
        std::vector<std::vector<Tick>> all;
        for (const auto& row : juce::StringArray::fromTokens (s, ";", {}))
        {
            if (row.isEmpty()) continue;
            std::vector<Tick> v;
            for (const auto& f : juce::StringArray::fromTokens (row, ",", {}))
            {
                good = good && f.isNotEmpty() && f.containsOnly ("0123456789") && f.length() < 14;
                v.push_back (f.getLargeIntValue());
                good = good && v.back() <= most;
            }
            good = good && (int) v.size() >= fields && (int) v.size() <= fields + optional;
            v.resize ((std::size_t) (fields + optional));
            if (! good) return all;
            all.push_back (std::move (v));
        }
        return all;
    };
    Content c;
    const auto length = rows (parts[1], 1), notes = rows (parts[2], 6, 1), points = rows (parts[3], 4);
    if (! good || length.size() != 1) return {};
    c.length = length[0][0];
    const auto small = [] (Tick v) { return (int) std::min<Tick> (v, 1 << 20); };
    for (const auto& n : notes) c.notes.push_back ({ 0, n[0], n[1], small (n[2]), small (n[3]), small (n[4]), n[5] != 0, small (n[6]) });
    for (const auto& p : points) c.points.push_back ({ 0, p[0], small (p[1]), small (p[2]), small (p[3]) });
    Id last = 0;
    normalise (c, last);
    return c;
}

} // namespace med
