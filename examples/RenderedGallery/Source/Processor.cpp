#include "Processor.h"
#include "Editor.h"

juce::AudioProcessorValueTreeState::ParameterLayout GalleryProcessor::createLayout()
{
    using namespace st::params;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (makeFloat ("drive", "Drive", skewed (0.0f, 36.0f, 12.0f, 0.01f), 12.0f, dbAttributes()));
    layout.add (makeFloat ("tone", "Tone", linear (-100.0f, 100.0f, 0.1f), 0.0f, percentAttributes (true)));
    layout.add (makeFloat ("width", "Width", linear (0.0f, 200.0f, 0.1f), 100.0f, percentAttributes()));
    layout.add (makeFloat ("output", "Output", linear (-24.0f, 24.0f, 0.01f), 0.0f, dbAttributes()));
    layout.add (makeFloat ("mix", "Mix", linear (0.0f, 100.0f, 0.1f), 100.0f, percentAttributes()));
    layout.add (makeFloat ("glow", "Glow", linear (0.0f, 100.0f, 0.1f), 80.0f, percentAttributes()));
    layout.add (makeChoice ("colour", "Colour", { "Ice", "Amber", "Red", "Green", "Violet" }, 0));
    layout.add (makeBool ("power", "Power", true));
    layout.add (makeBool ("boost", "Boost", false));
    for (int i = 1; i <= 4; ++i)
        layout.add (makeBool ("pad" + juce::String (i), "Pad " + juce::String (i), i == 1 || i == 3));
    layout.add (makeBool ("driveOn", "Drive On", true));
    layout.add (makeBool ("widthOn", "Width On", true));
    layout.add (makeBool ("toneOn", "Tone On", true));
    juce::StringArray orderNames;
    for (const auto& name : ped::chain::names (pedalNames)) orderNames.add (name);
    layout.add (makeChoice ("order", "Order", orderNames, 0));
    layout.add (makeBool ("curveOn", "Curve On", false));
    layout.add (makeFloat ("curveDepth", "Curve Depth", linear (0.0f, 24.0f, 0.01f), 12.0f, dbAttributes()));
    return layout;
}

GalleryProcessor::GalleryProcessor()
    : ProcessorBase (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createLayout(), "Alex")
{
    drive.bind (apvts, "drive");   tone.bind (apvts, "tone");  width.bind (apvts, "width");
    output.bind (apvts, "output"); mix.bind (apvts, "mix");    power.bind (apvts, "power");
    boost.bind (apvts, "boost");
    driveOn.bind (apvts, "driveOn"); widthOn.bind (apvts, "widthOn"); toneOn.bind (apvts, "toneOn");
    order.bind (apvts, "order"); curveOn.bind (apvts, "curveOn"); curveDepth.bind (apvts, "curveDepth");
    hearCurve (curve);
    midiLearn.onChange = [this]
    {
        if (restoring || midiLearn.learning().isNotEmpty()) return;
        midiLearn.save (uiState);
        changedInWindow();
    };
    // notes go into the same undo list as the knobs, and with the session (uiState) rather than with the presets
    clip.replace (demo());
    clip.record = edit::juceRecorder (undoManager);
    clipChanged = clip.changed().connect ([this]
    {
        player.set (clip.get());
        if (clip.isEditing() || restoring) return;
        uiState.setProperty ("clip", med::encode (clip.get()), nullptr);
        changedInWindow();
    });
    player.set (clip.get());
    // neutral graphite instead of ST Shell's red, so the frame doesn't argue with the panels
    auto& t = st::Theme::get();
    t.bg0 = juce::Colour (0xff08090a); t.bg1 = juce::Colour (0xff101113); t.bg2 = juce::Colour (0xff18191c);
    t.bg3 = juce::Colour (0xff232529); t.bg4 = juce::Colour (0xff31343a); t.stroke = juce::Colour (0xff34373d);
    t.strokeSoft = juce::Colour (0xff1f2125); t.displayTop = juce::Colour (0xff23262b); t.displayGlow = juce::Colour (0xff4a525e);
    t.glassPanel = juce::Colour (0xa6222428); t.accent = juce::Colour (0xff2aa9e8); t.accent2 = juce::Colour (0xff7fd4ff);
    t.spectrum = juce::Colour (0xff8fd6ff);

    presets.addFactoryPreset ("Warm", "Basics", { { "drive", 9.0f }, { "tone", -20.0f }, { "colour", 1.0f } });
    presets.addFactoryPreset ("Hot", "Basics", { { "drive", 26.0f }, { "output", -6.0f }, { "colour", 2.0f } });
}

void GalleryProcessor::prepareToPlay (double sampleRate, int)
{
    prepareShell (sampleRate);
    rate = sampleRate;
    synth.prepare (sampleRate);
    rackMeter.prepare (sampleRate);
    for (auto* s : { &driveGain, &outGain, &mixAmount, &widthAmount }) s->prepare (sampleRate, 30.0);
    tilt.prepare (sampleRate, 2);
}

void GalleryProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    midiLearn.process (midi);
    playMidi (buffer);
    const int right = juce::jmin (1, buffer.getNumChannels() - 1);
    inputMeter.push (buffer, n);
    preAnalyzer.push (buffer, n);
    if (right >= 0) levels.input (buffer.getReadPointer (0), buffer.getReadPointer (right), n);

    // with the notes while they play, else by itself
    constexpr double bar = 4.0 * (double) med::ppq;
    const double perSample = tempo / 60.0 / 4.0 / rate, start = running ? std::fmod (blockStart, bar) / bar : curvePosition.load();
    const double end = start + n * perSample;
    curvePosition = end - std::floor (end);

    if (power.getBool())
    {
        for (const int stage : orders[(size_t) juce::jlimit (0, (int) orders.size() - 1, juce::roundToInt (order.get()))])
        {
            if (stage == 0 && driveOn.getBool()) runDrive (buffer, start, perSample);
            if (stage == 1 && widthOn.getBool()) runWidth (buffer);
            if (stage == 2 && toneOn.getBool()) { tilt.setTilt (tone.get() * 0.01f); tilt.process (buffer, n); }
        }
        outGain.setTarget (st::dsp::dbToGain (output.get()));
        for (int i = 0; i < n; ++i)
        {
            const float o = outGain.getNext();
            for (int c = 0; c <= right; ++c) buffer.setSample (c, i, buffer.getSample (c, i) * o);
        }
    }
    if (right >= 0) levels.output (buffer.getReadPointer (0), buffer.getReadPointer (right), n);
    outputMeter.push (buffer, n);
    rackMeter.push (buffer, n);
    postAnalyzer.push (buffer, n);
}

void GalleryProcessor::runDrive (juce::AudioBuffer<float>& buffer, double curveFrom, double curvePerSample)
{
    const float db = drive.get() + (boost.getBool() ? 6.0f : 0.0f), depth = curveOn.getBool() ? curveDepth.get() : 0.0f;
    const int channels = juce::jmin (2, buffer.getNumChannels());
    mixAmount.setTarget (mix.get() * 0.01f);
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        if (i % 32 == 0) driveGain.setTarget (st::dsp::dbToGain (db + depth * curveAt (curveFrom + i * curvePerSample)));
        const float d = driveGain.getNext(), m = mixAmount.getNext();
        for (int c = 0; c < channels; ++c)
        {
            const float x = buffer.getSample (c, i), wet = std::tanh (x * d) / std::sqrt (d);
            buffer.setSample (c, i, x + m * (wet - x));
        }
    }
}

void GalleryProcessor::runWidth (juce::AudioBuffer<float>& buffer)
{
    if (buffer.getNumChannels() < 2) return;
    widthAmount.setTarget (width.get() * 0.01f);
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const float l = buffer.getSample (0, i), r = buffer.getSample (1, i), mid = 0.5f * (l + r), side = 0.5f * (l - r) * widthAmount.getNext();
        buffer.setSample (0, i, mid + side);
        buffer.setSample (1, i, mid - side);
    }
}

//==============================================================================
float GalleryProcessor::curveAt (double x) const
{
    const double at = (x - std::floor (x)) * (double) (curveTable.size() - 1);
    const auto i = juce::jmin ((size_t) at, curveTable.size() - 2);
    const float a = curveTable[i].load (std::memory_order_relaxed), b = curveTable[i + 1].load (std::memory_order_relaxed);
    return a + (b - a) * (float) (at - (double) i);
}

void GalleryProcessor::hearCurve (const crv::Curve& c)
{
    for (size_t i = 0; i < curveTable.size(); ++i) curveTable[i].store ((float) c.at ((double) i / (double) (curveTable.size() - 1)), std::memory_order_relaxed);
}

void GalleryProcessor::setCurve (const crv::Curve& c)
{
    curve = c;
    hearCurve (c);
    if (restoring) return;
    uiState.setProperty ("curve", crv::encode (c), nullptr);
    changedInWindow();
}

void GalleryProcessor::editCurve (const crv::Curve& before, const crv::Curve& after)
{
    setCurve (after);
    edit::juceRecorder (undoManager) ("Curve", edit::assign<crv::Curve> (before, after, [this] (const crv::Curve& c) { setCurve (c); }), {});
}

/** Something of uiState that counts for the sound: the host should ask to save. */
void GalleryProcessor::changedInWindow() { updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); }

//==============================================================================
void GalleryProcessor::playMidi (juce::AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();
    for (int left = heardFifo.getNumReady(); left > 0; --left)
    {
        const auto read = heardFifo.read (1);
        if (read.blockSize1 != 1) break;
        const auto& m = heard[(size_t) read.startIndex1];
        synth.midi (m[0], m[1], m[2]);
    }
    if (const auto to = seekTo.exchange (-1.0); to >= 0.0) position = to;
    double from = position, bpm = 100.0;
    bool on = playing;
    const med::Player::Loop loop { loopOn, loopStart, loopEnd };
    if (auto* head = getPlayHead())
        if (const auto now = head->getPosition(); now && now->getIsPlaying() && now->getPpqPosition())
        {   // the host's time counts, wrapped into our loop
            on = true;
            bpm = now->getBpm().orFallback (100.0);
            from = juce::jmax (0.0, *now->getPpqPosition() * (double) med::ppq);
            if (loop.on && loop.end > loop.start && from >= loop.end) from = loop.start + std::fmod (from - loop.start, loop.end - loop.start);
        }
    running = on;
    tempo = bpm;
    blockStart = from;
    int done = 0;
    const double ticks = (double) n / rate * bpm / 60.0 * (double) med::ppq;
    position = player.process (from, ticks, n, on, loop, [&] (int sample, int status, int a, int b)
    {
        synth.render (buffer, done, sample - done);
        done = sample;
        synth.midi (status, a, b);
    });
    synth.render (buffer, done, n - done);
}

void GalleryProcessor::audition (int pitch, int velocity, int channel)
{
    const auto write = heardFifo.write (1);
    if (write.blockSize1 == 1) heard[(size_t) write.startIndex1] = { (velocity > 0 ? 0x90 : 0x80) | channel, pitch, velocity };
}

/** Message thread: the notes of a session, unless we have them already. */
void GalleryProcessor::takeClip (const juce::ValueTree& window)
{
    const auto text = window["clip"].toString();
    if (text.isEmpty() || text == med::encode (clip.get())) return;
    if (auto c = med::decode (text))
    {
        const juce::ScopedValueSetter<bool> flag (restoring, true);
        clip.replace (std::move (*c));
    }
}

void GalleryProcessor::takeCurve (const juce::ValueTree& window)
{
    const auto c = crv::decode (window["curve"].toString());
    if (! c) return;
    const juce::ScopedValueSetter<bool> flag (restoring, true);
    setCurve (*c);
}

void GalleryProcessor::stateRestored() { takeClip (uiState); takeCurve (uiState); }

/** Any thread. A host that renders right after loading doesn't wait for the message thread, so the sound gets its notes here. */
void GalleryProcessor::takeFromSession (const juce::ValueTree& window)
{
    if (window.hasProperty ("loopEnd")) { loopOn = window["loopOn"]; loopStart = (double) window["loopStart"]; loopEnd = (double) window["loopEnd"]; }
    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        takeClip (window);
        takeCurve (window);
        const juce::ScopedValueSetter<bool> flag (restoring, true);
        midiLearn.load (window);
        return;
    }
    if (const auto c = med::decode (window["clip"].toString())) player.set (*c);
    if (const auto c = crv::decode (window["curve"].toString())) hearCurve (*c);
    midiLearn.load (window);
}

/** A few bars to begin with. */
med::Content GalleryProcessor::demo()
{
    med::Content c;
    constexpr med::Tick s = med::ppq / 4;
    c.length = 64 * s;
    const int roots[] { 45, 41, 48, 43 }, chords[][4] { { 57, 60, 64, 67 }, { 53, 57, 60, 64 }, { 55, 60, 64, 71 }, { 55, 59, 62, 65 } };
    const int tune[][3] { { 0, 76, 3 }, { 3, 74, 1 }, { 4, 72, 4 }, { 10, 69, 2 }, { 12, 71, 2 }, { 14, 72, 2 } };
    for (int bar = 0; bar < 4; ++bar)
    {
        const med::Tick at = bar * 16 * s;
        for (int i : { 0, 3, 6, 8, 11, 14 }) c.notes.push_back ({ 0, at + i * s, s * (i == 0 ? 3 : 2) - 40, roots[bar] + (i == 11 ? 12 : 0), i == 0 ? 118 : 74 + i * 2 });
        for (int k = 0; k < 4; ++k) c.notes.push_back ({ 0, at + (k > 0 ? 2 : 0) * s, 12 * s, chords[bar][k], 48 + k * 5 });
        for (const auto& t : tune) if (bar != 3 || t[0] < 10) c.notes.push_back ({ 0, at + t[0] * s, t[2] * s - 30, t[1] + (bar == 1 ? -2 : bar == 2 ? 3 : 0), 84 + (t[0] * 5 + bar * 7) % 40 });
    }
    for (int i = 0; i <= 64; ++i) c.points.push_back ({ 0, i * s, 74, 30 + (int) (40.0 * (1.0 - std::cos (i * 0.19635))) });
    return c;
}

juce::AudioProcessorEditor* GalleryProcessor::createEditor() { return new GalleryEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GalleryProcessor(); }
