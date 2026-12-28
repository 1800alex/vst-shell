# MIDI Learn: `midi_learn`

`modules/midi_learn`, namespace `learn`: MIDI controllers for a processor's parameters. JUCE 8 or 9, nothing from `st_shell`.

```cpp
juce::AudioProcessorValueTreeState state { ... };
learn::MidiLearn midiLearn { *this };                         // after the parameters; ids as a second argument: only those

midiLearn.bind ("dly", 4);                                    // constructor: a default
midiLearn.process (midi);                                     // processBlock
auto all = state.copyState();  midiLearn.save (all);          // getStateInformation
state.replaceState (all);      midiLearn.load (all);          // setStateInformation
midiLearn.showMenu (id, control);                             // editor, on a right click: learn, stop, forget
```

The plug-in must take MIDI: `NEEDS_MIDI_INPUT TRUE` in `juce_add_plugin` and `acceptsMidi()`. `learning()` is the parameter that waits, to say
so in the window. In a plug-in on `st_shell`, open the menu with `st::showMenu` after `addTo (menu, id)`.

- **Time:** parameters follow on the message thread within about 20 ms, as gestures, so the host records them. In an offline render they follow at
  the start of the block that has the controller. For sample-exact control read the MIDI yourself.
- **Range:** 0..127 over the whole range; switches are on from 64; choices are spread evenly.
- One controller may move several parameters. Channels are ignored. CC 120 to 127 are never learnt.
- A state without controllers (older than MIDI Learn) leaves the bindings as they are.
- `Bindings.h` is the same without JUCE, for targets that aren't parameters.
