#pragma once

namespace med
{

/** Draws the parts. The base class does it from a Theme; override what should look different (a note as a rendered
    picture, keys of a drum machine) and hand it to PianoRoll::setLook(). */
class Look
{
public:
    virtual ~Look() = default;
    Theme theme;

    struct NoteState { int pitch = 60, velocity = 100; bool selected = false, hovered = false, muted = false, black = false; juce::String label; int tag = 0; };
    struct KeyState { int pitch = 60; bool black = false, down = false, hovered = false, root = false; juce::String label; };
    enum class Icon { none, pointer, pencil, eraser, knife, undo, redo, bin, magnet, fit, loop, grip };
    struct ButtonState { juce::String text; Icon icon = Icon::none; bool on = false, over = false, down = false, enabled = true, menu = false; };

    virtual void drawRows (juce::Graphics&, juce::Rectangle<int> area, const Session&);
    virtual void drawLines (juce::Graphics&, juce::Rectangle<int> area, const Session&);
    virtual void drawNoteGlow (juce::Graphics&, juce::Rectangle<float>, const NoteState&);
    virtual void drawNote (juce::Graphics&, juce::Rectangle<float>, const NoteState&);
    /** After drawNote(), for notes with a tag that has a colour. */
    virtual void drawTag (juce::Graphics&, juce::Rectangle<float>, const NoteState&, juce::Colour);
    virtual void drawGhost (juce::Graphics&, juce::Rectangle<float>);
    virtual void drawKey (juce::Graphics&, juce::Rectangle<float>, const KeyState&);
    virtual void drawRuler (juce::Graphics&, juce::Rectangle<int> area, const Session&);
    virtual void drawVelocity (juce::Graphics&, float x, float y, float bottom, const NoteState&);
    virtual void drawPlayhead (juce::Graphics&, juce::Rectangle<float>);
    virtual void drawMarquee (juce::Graphics&, juce::Rectangle<float>);
    virtual void drawButton (juce::Graphics&, juce::Rectangle<float>, const ButtonState&);
    /** An icon in a unit square. */
    static juce::Path icon (Icon);

protected:
    /** Calls back for every grid line in view with its strength: 0 step, 1 beat, 2 bar. Steps too close together are left out. */
    static void lines (const Session&, const std::function<void (float x, int strength, Tick)>&);
};

inline bool isBlackKey (int pitch) noexcept { return ((0x54a >> (pitch % 12)) & 1) != 0; }

} // namespace med
