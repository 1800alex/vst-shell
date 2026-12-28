#pragma once
#include "edit_history.h"
#include <juce_data_structures/juce_data_structures.h>

/** The way into a juce::UndoManager, for a plug-in that already has one (st-shell's undo button and history list, an APVTS):
    edits then stand in one list with the parameter moves. Include it where juce_data_structures is linked. */
namespace edit
{

inline Recorder juceRecorder (juce::UndoManager& um, double joinTime = 0.8)
{
    struct Action final : juce::UndoableAction
    {
        explicit Action (ChangePtr c, bool done) : change (std::move (c)), made (done) {}
        bool perform() override { if (! std::exchange (made, false)) change->redo(); return true; }
        bool undo() override { change->undo(); return true; }
        int getSizeInUnits() override { return (int) std::min<std::size_t> (change->bytes() / 16 + 1, 1000000); }
        ChangePtr change;
        bool made;
    };
    // UndoManager joins only what is in one transaction, and a parameter may have written into the last one since: so a repeat
    // absorbs into the action we still know, as long as it is the newest thing in the list.
    struct Last { Action* action = nullptr; std::string key; double time = 0.0; juce::Time made; };
    return [&um, joinTime, last = std::make_shared<Last>()] (const std::string& name, ChangePtr c, const std::string& key)
    {
        if (c == nullptr || c->empty() || um.isPerformingUndoRedo()) return;
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        if (! key.empty() && key == last->key && now - last->time <= joinTime && ! um.canRedo()
            && um.getTimeOfUndoTransaction() == last->made && um.getNumActionsInCurrentTransaction() == 1)
        {
            juce::Array<const juce::UndoableAction*> newest;
            um.getActionsInCurrentTransaction (newest);
            if (newest.getFirst() == last->action && last->action->change->absorb (*c))
            {
                last->time = now;
                um.setCurrentTransactionName (juce::String::fromUTF8 (name.c_str()));
                um.sendChangeMessage();
                return;
            }
        }
        um.beginNewTransaction (juce::String::fromUTF8 (name.c_str()));
        auto* a = new Action (std::move (c), true);
        um.perform (a);
        *last = { a, key, now, um.getTimeOfUndoTransaction() };
    };
}

} // namespace edit
