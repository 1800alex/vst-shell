/*******************************************************************************
 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 midi_learn
  vendor:             Alex
  version:            0.1.0
  name:               MIDI Learn
  description:        MIDI controllers for a plug-in's parameters: learn, forget, save, and a menu.
  dependencies:       juce_audio_processors
  minimumCppStandard: 20

 END_JUCE_MODULE_DECLARATION
*******************************************************************************/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Bindings.h"

#include <functional>

/** How to use it: docs/MIDI_LEARN.md. Nothing from st_shell. Bindings.h alone needs no JUCE. */
namespace learn
{

/** Lives in the processor, which must accept MIDI. A controller's 0..127 goes over the parameter's whole range; a switch is on
    from 64. Controllers of all channels count. */
class MidiLearn : private juce::Timer
{
public:
    /** No ids: every parameter with an id. */
    explicit MidiLearn (juce::AudioProcessor&, const juce::StringArray& parameterIds = {});
    ~MidiLearn() override;

    /** In processBlock(). Parameters follow within about 20 ms, on the message thread and as a gesture, so a host records them.
        In an offline render they follow at once. */
    void process (const juce::MidiBuffer&);

    // the message thread
    void learn (const juce::String& id);
    void cancel() { bindings.arm (-1); tell(); }
    /** The parameter that waits for its controller, or empty. */
    juce::String learning() const;
    /** -1: none. */
    void bind (const juce::String& id, int controller) { bindings.bind (indexOf (id), controller); tell(); }
    int controllerOf (const juce::String& id) const { return bindings.controllerOf (indexOf (id)); }

    /** As a child of the plug-in's state, in getStateInformation(). It takes the place of an older one. */
    void save (juce::ValueTree& state) const;
    /** A state without one, from before there was MIDI Learn, leaves everything as it is. */
    void load (const juce::ValueTree& state);

    /** "MIDI Learn", or "Stop waiting for a controller", and "Forget CC 4". */
    void addTo (juce::PopupMenu&, const juce::String& id);
    /** Just that menu, for a right click on a control. */
    void showMenu (const juce::String& id, juce::Component& control);

    /** Something has been learnt, bound or forgotten, or learning has begun or stopped. */
    std::function<void()> onChange;

private:
    void timerCallback() override;
    void deliver();
    void tell() { if (onChange) onChange(); }
    int indexOf (const juce::String& id) const;

    juce::AudioProcessor& processor;
    std::vector<juce::RangedAudioParameter*> parameters;
    Bindings bindings;
    int wasArmed = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiLearn)
};

} // namespace learn
