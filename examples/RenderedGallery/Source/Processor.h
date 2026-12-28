#pragma once
#include <st_shell/st_shell.h>
#include <midi_editor/midi_editor.h>
#include <edit_history/juce_recorder.h>
#include <curve_editor/curve_editor.h>
#include <midi_learn/midi_learn.h>
#include <pedal_ui/ChainOrder.h>
#include <pedal_ui/LevelMeter.h>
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

    // The Pedals page: three stages, in the order of the parameter "order". A right click learns a controller.
    static inline const std::vector<std::string> pedalNames { "Drive", "Width", "Tone" };
    ped::LevelMeter levels;
    learn::MidiLearn midiLearn { *this };
    bool acceptsMidi() const override { return true; }

    // The Curve page: up to "curveDepth" more drive, once round per bar. Message thread, but for curvePosition.
    const crv::Curve& getCurve() const noexcept { return curve; }
    /** Heard at once; for a drag that is going on. */
    void hearCurve (const crv::Curve&);
    /** Without a step in the history. */
    void setCurve (const crv::Curve&);
    void editCurve (const crv::Curve& before, const crv::Curve& after);
    std::atomic<double> curvePosition { 0.0 };          // 0..1 in the bar

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    /** The rendered pages' own meter feed: reading a MeterSource resets its peaks, so it can't be shared with st::LevelMeter. */
    st::MeterSource rackMeter;

private:
    void takeClip (const juce::ValueTree& window);
    void takeCurve (const juce::ValueTree& window);
    void runDrive (juce::AudioBuffer<float>&, double curveFrom, double curvePerSample);
    void runWidth (juce::AudioBuffer<float>&);
    void changedInWindow();
    float curveAt (double) const;
    void playMidi (juce::AudioBuffer<float>&);
    med::Player player;
    Synth synth;
    edit::Connection clipChanged;
    juce::AbstractFifo heardFifo { 128 };               // audition(): message thread in, audio thread out
    std::array<std::array<int, 3>, 128> heard {};
    double rate = 48000.0, blockStart = 0.0;
    bool restoring = false;
    crv::Curve curve { { { 0, 0 }, { 0.5, 1 }, { 1, 0 } }, crv::Shape::sCurve };
    std::array<std::atomic<float>, 257> curveTable {};  // what the sound reads; a value that is a moment old does no harm
    const std::vector<ped::chain::Order> orders = ped::chain::orders (3);

    st::params::Ref drive, tone, width, output, mix, power, boost, driveOn, widthOn, toneOn, order, curveOn, curveDepth;
    st::dsp::LinearSmoother driveGain, outGain, mixAmount, widthAmount;
    st::dsp::TiltFilter tilt;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
};
