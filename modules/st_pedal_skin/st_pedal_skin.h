#pragma once
#include <pedal_ui/pedal_ui.h>
#include <st_shell/st_shell.h>

/** Pedals in ST Shell's look, classic or silk as the theme is. For plug-ins on the shell that also link st::pedal_ui. It draws with
    st_shell, so the shell's licence (AGPL) goes for whatever includes it: that is why it isn't in pedal_ui. */
namespace st
{

class PedalSkin : public ped::Skin
{
public:
    PedalSkin() { font = [] (float size, float spacing) { return fonts::make (size, fonts::Weight::semibold, spacing); }; }

    juce::String name() const override { return "ST Shell"; }
    float corner() const override { return 12.0f; }
    juce::Colour menuFill (const ped::Pedal&) const override { return Theme::get().bg3; }

    ped::Palette onPedal (const ped::Palette& p) const override
    {
        const auto& t = Theme::get();
        auto q = p;
        q.text = t.text; q.dim = t.textFaint; q.accent = t.accent2; q.lamp = t.accent; q.switchOff = t.bg4;
        return q;
    }

    void body (juce::Graphics& g, const ped::Pedal& p, const ped::Palette&) override
    {
        const auto& t = Theme::get();
        paint::softShadow (g, p.box, corner());
        if (t.isSilk()) paint::smokedPanel (g, p.box, corner());
        else            paint::panel (g, p.box, corner(), t.bg2.interpolatedWith (p.top, 0.12f));
        // which pedal it is: a light of its colour along the upper edge
        paint::fadedLine (g, { p.box.getX() + 24, p.box.getY() + 1.5f }, { p.box.getRight() - 24, p.box.getY() + 1.5f }, p.top.withMultipliedBrightness (1.7f), 2.0f, 0.35f);
    }

    void knob (juce::Graphics& g, juce::Rectangle<float> area, float position, float from, float to, const ped::Palette& p) override
    {
        const auto& t = Theme::get();
        const auto c = area.getCentre();
        const float outer = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 6.0f, r = outer * 0.78f, angle = from + position * (to - from);
        const auto arc = [&] (float end) { juce::Path a; a.addCentredArc (c.x, c.y, outer, outer, 0, from, end, true); return a; };
        g.setColour (t.isSilk() ? t.silkTick : t.bg4);
        g.strokePath (arc (to), juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (position > 0.001f) paint::glowStroke (g, arc (angle), p.accent, 2.4f, 5.0f);
        if (! t.isSilk()) return paint::knobDisc (g, c, r, angle, false);
        g.setGradientFill (juce::ColourGradient::vertical (t.silkFaceTop, c.y - r, t.silkFace, c.y + r));
        g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
        g.setColour (t.silkOutline);
        g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 1.2f);
        g.setColour (t.silkMark);
        g.drawLine ({ c.getPointOnCircumference (r * 0.55f, angle), c.getPointOnCircumference (r * 0.88f, angle) }, 2.6f);
    }

    void toggle (juce::Graphics& g, juce::Rectangle<float> area, ped::Style style, bool on, bool down, const juce::String& words, const ped::Palette& p) override
    {
        const auto& t = Theme::get();
        const auto c = area.getCentre();
        const auto face = [&] (juce::Rectangle<float> r, float radius, bool lit)
        {
            if (t.isSilk()) paint::liftedTab (g, r, radius, down, lit ? p.accent : juce::Colour());
            else            paint::greyButton (g, r, radius, false, down, lit);
        };
        switch (style)
        {
            case ped::Style::foot:
            {
                const auto r = area.reduced (8);
                paint::softShadow (g, r, r.getWidth() * 0.5f, 8.0f, 0.35f);
                face (r, r.getWidth() * 0.5f, false);
                g.setColour (on ? p.accent : t.stroke);
                g.drawEllipse (area.reduced (4), 1.6f);
                break;
            }
            case ped::Style::number:
                face (area.reduced (3), t.radius, on);
                text (g, words, c.x, c.y, 15, on ? t.text : t.textDim, 0.0f);
                break;
            case ped::Style::small:
            case ped::Style::slide:
            {
                const bool across = style == ped::Style::small;
                const auto slot = (across ? juce::Rectangle<float> (36, 18) : juce::Rectangle<float> (18, 46)).withCentre (c);
                paint::well (g, slot, 9);
                if (on && across) { g.setColour (p.accent.withAlpha (0.55f)); g.fillRoundedRectangle (slot.reduced (1.5f), 7.5f); }
                paint::pillHandle (g, (across ? slot.withWidth (18).translated (on ? 18.0f : 0.0f, 0) : slot.withHeight (20).translated (0, on ? 0.0f : 26.0f)).reduced (2), false, on);
                break;
            }
        }
    }

    void lamp (juce::Graphics& g, float x, float y, bool lit, juce::Colour, const ped::Palette& p) override
    {
        if (lit)
        {
            g.setGradientFill ({ p.accent.withAlpha (0.5f), x, y, p.accent.withAlpha (0.0f), x + 18, y, true });
            g.fillEllipse (x - 18, y - 18, 36, 36);
        }
        paint::connectorDot (g, { x, y }, 7.0f, lit ? p.accent : Theme::get().textFaint);
    }

    void window (juce::Graphics& g, juce::Rectangle<float> r, const ped::Palette&) override { paint::well (g, r, 8); }

protected:
    void meterBar (juce::Graphics& g, juce::Rectangle<float> track, float y, float zero, const ped::Palette& p) override
    {
        const auto& t = Theme::get();
        paint::well (g, track, 3);
        if (y < track.getBottom())
        {
            g.setGradientFill (juce::ColourGradient::vertical (t.accent2, track.getY(), t.accent, track.getBottom()));
            g.fillRoundedRectangle (track.reduced (2).withTop (juce::jmax (track.getY() + 2, y)), 2);
        }
        g.setColour (p.text.withAlpha (0.4f));
        g.fillRect (track.withY (zero).withHeight (1.0f));
    }
};

} // namespace st
