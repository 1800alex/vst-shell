#pragma once
#include <st_shell/st_shell.h>
#include <midi_editor/midi_editor.h>
#include <edit_history/juce_recorder.h>
#include "Synth.h"

/** A small saturator, so that knobs, meters and displays have something real to do. */
class GalleryProcessor : public st::ProcessorBase
{
public:
    GalleryProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    void stateRestored() override;
    void takeFromSession (const juce::ValueTree& window) override;

    // The MIDI page. The clip belongs to the message thread, the rest is for either.
    med::Clip clip;
    std::atomic<bool> playing { false };
    std::atomic<double> position { 0.0 };               // where the audio thread is, in ticks
    std::atomic<double> seekTo { -1.0 };                // a place for it to go
    std::atomic<bool> loopOn { true };
    std::atomic<double> loopStart { 0.0 }, loopEnd { 0.0 };
    /** Plays a note from the message thread (clicks in the editor); velocity 0 ends it. */
    void audition (int pitch, int velocity, int channel);
    std::atomic<double> tempo { 100.0 };                // ours, or the host's while it plays
    std::atomic<bool> running { false };                // sounding: started here or by the host
    static med::Content demo();

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    /** The rendered pages' own meter feed: reading a MeterSource resets its peaks, so it can't be shared with st::LevelMeter. */
    st::MeterSource rackMeter;

private:
    void takeClip (const juce::ValueTree& window);
    void playMidi (juce::AudioBuffer<float>&);
    med::Player player;
    Synth synth;
    edit::Connection clipChanged;
    juce::AbstractFifo heardFifo { 128 };               // audition(): message thread in, audio thread out
    std::array<std::array<int, 3>, 128> heard {};
    double rate = 48000.0;
    bool restoring = false;

    st::params::Ref drive, tone, width, output, mix, power, boost;
    st::dsp::LinearSmoother driveGain, outGain, mixAmount, widthAmount;
    st::dsp::TiltFilter tilt;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
};
