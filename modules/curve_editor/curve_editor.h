/*******************************************************************************
 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 curve_editor
  vendor:             Alex
  version:            0.1.0
  name:               Curve Editor
  description:        A curve drawn with the mouse: automation, envelopes, shapers.
  dependencies:       juce_gui_basics
  minimumCppStandard: 20

 END_JUCE_MODULE_DECLARATION
*******************************************************************************/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Curve.h"

#include <functional>
#include <optional>

/** How to use it: docs/CURVE_EDITOR.md. Nothing from st_shell. */
namespace crv
{

/** A curve as text, for a plug-in's state. decode() takes nothing that is damaged. */
juce::String encode (const Curve&);
std::optional<Curve> decode (const juce::String&);

/** A click adds a point or takes hold of one, a drag moves it, a right click removes it. */
class CurveEditor : public juce::Component
{
public:
    CurveEditor();

    const Curve& get() const noexcept { return curve; }
    /** Ends a drag that is going on. Doesn't call back. */
    void set (Curve);

    /** While a point is moved. */
    std::function<void()> onChange;
    /** Once per edit, when it is complete: one step to undo. `before` is what there was. */
    std::function<void (const Curve& before)> onEdit;

    /** Draws this instead of the curve, without points and mouse: an LFO, or what somebody else computes. */
    void setSource (std::function<double (double x)>);
    /** 0..1; below 0: none. */
    void setPlayhead (double x);
    /** For who derives from this and works it out while painting. */
    virtual double getPlayhead() const { return playhead; }
    /** False draws the line paler: a curve that is switched off. It can still be edited, and is in full colour while it is. */
    void setActive (bool);
    bool isDragging() const noexcept { return held >= 0; }
    /** The end of a drag as if it had never begun. */
    void cancel();

    struct Style
    {
        juce::Colour background { 0xff17191c }, text { 0xffdfe3e8 }, line { 0xff4fb8ee }, point { 0xffffc25a };
        std::function<juce::Font()> font;               // empty: the system's sans serif, 12 px
        juce::BorderSize<int> margins { 8, 65, 24, 12 };        // around the plot: words on the left and below
        int columns = 8;                                // grid lines across, every second one with a word
    };
    void setStyle (Style);

    /** Words at the axes. Any may be empty. */
    struct Labels
    {
        juce::String top, middle, bottom, corner;       // corner: the unit of the x axis
        std::function<juce::String (double x)> x;
        std::function<juce::String (double y)> held;    // at the middle while a point is held
    };
    void setLabels (Labels);

    juce::Rectangle<float> plot() const;
    juce::Point<float> position (Point) const;
    Point pointAt (juce::Point<float>) const;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void changed() { repaint(); if (onChange) onChange(); }
    void finish (const Curve& was) { if (onEdit && ! (was == curve)) onEdit (was); }

    Curve curve, before;
    int held = -1;
    std::function<double (double)> source;
    double playhead = -1;
    bool active = true;
    Style style;
    Labels labels;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveEditor)
};

} // namespace crv
