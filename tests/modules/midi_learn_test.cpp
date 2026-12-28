// MIDI Learn on a processor's parameters: from a MIDI buffer to the value, in time and offline, saving, and the menu.
#include <midi_learn/midi_learn.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

namespace
{
using namespace juce;

struct Synth : AudioProcessor
{
    Synth()
    {
        addParameter (level = new AudioParameterFloat (ParameterID { "level", 1 }, "Level", -60.0f, 0.0f, -60.0f));
        addParameter (on = new AudioParameterBool (ParameterID { "on", 1 }, "On", false));
        addParameter (wave = new AudioParameterChoice (ParameterID { "wave", 1 }, "Wave", { "a", "b", "c" }, 0));
    }
    const String getName() const override { return "Test"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    using AudioProcessor::processBlock;
    void processBlock (AudioBuffer<float>&, MidiBuffer&) override {}
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; }
    void changeProgramName (int, const String&) override {}
    void getStateInformation (MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
    AudioParameterFloat* level;
    AudioParameterBool* on;
    AudioParameterChoice* wave;
};
struct Gestures : AudioProcessorParameter::Listener
{
    void parameterValueChanged (int, float) override { ++values; }
    void parameterGestureChanged (int, bool begins) override { gestures += begins; }
    int values = 0, gestures = 0;
};
MidiBuffer cc (int number, int value, int channel = 1) { MidiBuffer b; b.addEvent (MidiMessage::controllerEvent (channel, number, value), 0); return b; }
void wait (int ms = 80) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
}

TEST_CASE ("a learnt controller moves its parameter as a gesture")
{
    Synth s;
    learn::MidiLearn m (s);
    Gestures g;
    s.level->addListener (&g);
    int changes = 0;
    m.onChange = [&] { ++changes; };
    m.learn ("level");
    CHECK (m.learning() == "level");
    MidiBuffer note;
    note.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
    m.process (note);
    CHECK (m.learning() == "level");
    m.process (cc (74, 127, 9));
    CHECK (s.level->get() == Catch::Approx (-60.0f));    // not on the audio thread
    wait();
    CHECK (s.level->get() == Catch::Approx (0.0f));
    CHECK (m.controllerOf ("level") == 74);
    CHECK (m.learning().isEmpty());
    CHECK (changes == 2);                                // begun, learnt
    CHECK (g.gestures == 1);
    m.process (cc (74, 127));                            // where it is already
    wait();
    CHECK (g.values == 1);
    s.level->removeListener (&g);
}

TEST_CASE ("switches turn at 64, and choices are spread over the range")
{
    Synth s;
    learn::MidiLearn m (s);
    m.bind ("on", 4);
    m.bind ("wave", 5);
    for (const auto& [value, isOn] : { std::pair { 63, false }, { 64, true }, { 127, true }, { 0, false } })
    {
        m.process (cc (4, value));
        wait (50);
        INFO (value);
        CHECK (s.on->get() == isOn);
    }
    m.process (cc (5, 64));
    wait (50);
    CHECK (s.wave->getIndex() == 1);
}

TEST_CASE ("in an offline render the parameter follows within the block")
{
    Synth s;
    learn::MidiLearn m (s);
    m.bind ("on", 4);
    s.setNonRealtime (true);
    m.process (cc (4, 127));
    CHECK (s.on->get());
}

TEST_CASE ("only the parameters that were asked for")
{
    Synth s;
    learn::MidiLearn m (s, { "on" });
    m.learn ("level");
    CHECK (m.learning().isEmpty());
    PopupMenu menu;
    m.addTo (menu, "level");
    CHECK (menu.getNumItems() == 0);
}

TEST_CASE ("saved with the plug-in's state, and older states leave it alone")
{
    Synth s;
    learn::MidiLearn a (s), b (s);
    a.bind ("on", 4);
    ValueTree state ("STATE");
    a.save (state);
    a.bind ("level", 7);
    a.save (state);
    CHECK (state.getNumChildren() == 1);
    b.bind ("wave", 9);
    b.load (ValueTree ("STATE"));
    CHECK (b.controllerOf ("wave") == 9);
    b.load (ValueTree::fromXml (*state.createXml()));    // as a host gives it back: every value a string
    CHECK (b.controllerOf ("on") == 4);
    CHECK (b.controllerOf ("level") == 7);
    CHECK (b.controllerOf ("wave") == -1);
}

TEST_CASE ("the menu learns, stops and forgets")
{
    Synth s;
    learn::MidiLearn m (s);
    const auto texts = [&] { PopupMenu menu; m.addTo (menu, "on"); StringArray t; for (PopupMenu::MenuItemIterator i (menu); i.next();) t.add (i.getItem().text); return t; };
    const auto choose = [&] (int n) { PopupMenu menu; m.addTo (menu, "on"); PopupMenu::MenuItemIterator i (menu); for (int k = 0; k <= n; ++k) i.next(); i.getItem().action(); };
    CHECK (texts() == StringArray { "MIDI Learn" });
    choose (0);
    CHECK (m.learning() == "on");
    CHECK (texts() == StringArray { "Stop waiting for a controller" });
    choose (0);
    CHECK (m.learning().isEmpty());
    m.bind ("on", 4);
    CHECK (texts() == StringArray { "MIDI Learn", "Forget CC 4" });
    choose (1);
    CHECK (m.controllerOf ("on") == -1);
}
