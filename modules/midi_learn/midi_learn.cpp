#include "midi_learn.h"

namespace learn
{

static std::vector<juce::RangedAudioParameter*> find (juce::AudioProcessor& p, const juce::StringArray& ids)
{
    std::vector<juce::RangedAudioParameter*> all;
    for (auto* parameter : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (parameter); r != nullptr && (ids.isEmpty() || ids.contains (r->paramID))) all.push_back (r);
    jassert (ids.isEmpty() || (int) all.size() == ids.size());      // an id that doesn't exist
    return all;
}

MidiLearn::MidiLearn (juce::AudioProcessor& p, const juce::StringArray& ids) : processor (p), parameters (find (p, ids)), bindings ((int) parameters.size()) { startTimerHz (60); }
MidiLearn::~MidiLearn() { stopTimer(); }

void MidiLearn::process (const juce::MidiBuffer& midi)
{
    bool moved = false;
    for (const auto m : midi)
        if (m.numBytes == 3 && (m.data[0] & 0xf0) == 0xb0) moved = bindings.controller (m.data[1], m.data[2]) || moved;
    if (moved && processor.isNonRealtime()) deliver();              // the timer knows nothing of the time in a render
}

void MidiLearn::deliver()
{
    bindings.take ([this] (int target, int value)
    {
        auto& p = *parameters[(std::size_t) target];
        const float v = p.convertTo0to1 (p.convertFrom0to1 ((float) value / 127.0f));     // to its steps
        if (juce::approximatelyEqual (v, p.getValue())) return;
        p.beginChangeGesture();
        p.setValueNotifyingHost (v);
        p.endChangeGesture();
    });
}

void MidiLearn::timerCallback()
{
    deliver();
    const int now = bindings.armed();
    if (std::exchange (wasArmed, now) != now && now < 0) tell();    // learnt on the audio thread
}

int MidiLearn::indexOf (const juce::String& id) const
{
    for (std::size_t i = 0; i < parameters.size(); ++i) if (parameters[i]->paramID == id) return (int) i;
    return -1;
}

void MidiLearn::learn (const juce::String& id)
{
    bindings.arm (indexOf (id));
    wasArmed = bindings.armed();
    tell();
}

juce::String MidiLearn::learning() const
{
    const int i = bindings.armed();
    return i < 0 ? juce::String() : parameters[(std::size_t) i]->paramID;
}

//==============================================================================
void MidiLearn::save (juce::ValueTree& state) const
{
    state.removeChild (state.getChildWithName ("MidiLearn"), nullptr);
    juce::ValueTree all ("MidiLearn");
    for (std::size_t i = 0; i < parameters.size(); ++i)
        if (const int cc = bindings.controllerOf ((int) i); cc >= 0) all.appendChild ({ "Controller", { { "parameter", parameters[i]->paramID }, { "cc", cc } } }, nullptr);
    state.appendChild (all, nullptr);
}

void MidiLearn::load (const juce::ValueTree& state)
{
    const auto all = state.getChildWithName ("MidiLearn");
    if (! all.isValid()) return;
    std::vector<int> cc (parameters.size(), -1);
    for (const auto& c : all)
        if (const int i = indexOf (c["parameter"].toString()); i >= 0) cc[(std::size_t) i] = c.getProperty ("cc", -1);
    for (std::size_t i = 0; i < cc.size(); ++i) bindings.bind ((int) i, cc[i]);
    if (juce::MessageManager::existsAndIsCurrentThread()) tell();   // some hosts load a state on another thread
}

//==============================================================================
void MidiLearn::addTo (juce::PopupMenu& menu, const juce::String& id)
{
    if (indexOf (id) < 0) return;
    if (learning() == id) menu.addItem ("Stop waiting for a controller", [this] { cancel(); });
    else menu.addItem ("MIDI Learn", [this, id] { learn (id); });
    if (const int cc = controllerOf (id); cc >= 0) menu.addItem ("Forget CC " + juce::String (cc), [this, id] { bind (id, -1); });
}

void MidiLearn::showMenu (const juce::String& id, juce::Component& control)
{
    juce::PopupMenu menu;
    addTo (menu, id);
    // with the control as the parent of its callbacks: a menu that is open when the window closes does nothing
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (control).withDeletionCheck (control));
}

} // namespace learn
