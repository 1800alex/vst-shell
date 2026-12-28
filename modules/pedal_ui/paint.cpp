namespace ped
{
using juce::Colour;
using juce::ColourGradient;
using juce::Graphics;
using juce::Rectangle;

namespace
{
juce::Font bold (float size, float spacing = 0.0f) { return juce::Font (juce::FontOptions (size, juce::Font::bold)).withExtraKerningFactor (spacing); }

/** Dark with CLIP, or red with the overage. */
void clipLamp (Graphics& g, Rectangle<float> r, float overDb, const Palette& p)
{
    const bool lit = overDb > 0.0f;
    g.setColour (Colour (lit ? 0xffd9452f : 0xff141619));
    g.fillRoundedRectangle (r, 4);
    g.setColour (lit ? Colour (0xffff8a70) : p.dim.withAlpha (0.35f));
    g.drawRoundedRectangle (r, 4, 1.0f);
    g.setColour (lit ? p.text : p.dim.withAlpha (0.7f));
    g.setFont (bold (lit ? 10.0f : 8.0f, lit ? 0.0f : 0.1f));
    g.drawText (lit ? "+" + juce::String (overDb, overDb < 0.1f ? 2 : 1) : juce::String ("CLIP"), r, juce::Justification::centred);
}
}

namespace paint
{
void body (Graphics& g, Rectangle<float> box, Colour top, Colour bottom, Colour face, Colour rim)
{
    juce::DropShadow (Colour (0xaa000000), 20, { 0, 6 }).drawForRectangle (g, box.toNearestInt());
    g.setGradientFill (ColourGradient::vertical (top, box.getY(), bottom, box.getBottom()));
    g.fillRoundedRectangle (box, 20);
    g.setColour (face);
    g.fillRoundedRectangle (box.reduced (12), 12);
    g.setColour (rim.withAlpha (0.8f));
    g.drawRoundedRectangle (box.reduced (12), 12, 1.6f);
}

void text (Graphics& g, const juce::String& s, float cx, float cy, float size, Colour c, float spacing)
{
    g.setColour (c);
    g.setFont (bold (size, spacing));
    g.drawText (s, Rectangle<float> (cx - 150, cy - size, 300, size * 2), juce::Justification::centred);
}

void lamp (Graphics& g, float x, float y, bool lit, Colour colour)
{
    if (lit)
    {
        g.setGradientFill ({ colour.withAlpha (0.9f), x, y, colour.withAlpha (0.0f), x + 30, y, true });
        g.fillEllipse (x - 30, y - 30, 60, 60);
    }
    g.setColour (Colour (0xff9fb0b3));
    g.fillEllipse (x - 12, y - 12, 24, 24);
    g.setColour (lit ? colour : Colour (0xff22292c));
    g.fillEllipse (x - 9, y - 9, 18, 18);
    if (lit)
    {
        g.setGradientFill ({ juce::Colours::white, x - 1, y - 2, colour.brighter (0.6f).withAlpha (0.0f), x + 6, y - 2, true });
        g.fillEllipse (x - 8, y - 8, 14, 14);
    }
}

void footswitch (Graphics& g, Rectangle<float> box, bool down)
{
    const auto c = box.getCentre();
    const float r = juce::jmin (box.getWidth(), box.getHeight()) * 0.5f - 3.0f, q = r * (down ? 0.62f : 0.68f);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillEllipse (c.x - r, c.y - r + 3, 2 * r, 2 * r);
    g.setGradientFill (ColourGradient::vertical (Colour (0xffe9eeee), c.y - r, Colour (0xff7d8a8d), c.y + r));
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setGradientFill (ColourGradient::vertical (Colour (0xffc5ced0), c.y - q, Colour (0xfff4f7f7), c.y + q));
    g.fillEllipse (c.x - q, c.y - q, 2 * q, 2 * q);
    g.setColour (Colour (0xff5d696c));
    g.drawEllipse (c.x - q, c.y - q, 2 * q, 2 * q, 1.2f);
}

Rectangle<float> clipLamps (Rectangle<float> box)
{
    const auto face = box.reduced (10);
    return { face.getX() + 2, face.getY() + 40, face.getWidth() - 4, 24 };
}

void meters (Graphics& g, Rectangle<float> box, const Display& d, Clips clips, const Palette& p)
{
    juce::DropShadow (Colour (0xaa000000), 20, { 0, 6 }).drawForRectangle (g, box.toNearestInt());
    g.setGradientFill (ColourGradient::vertical (Colour (0xff3b3f45), box.getY(), Colour (0xff1b1d21), box.getBottom()));
    g.fillRoundedRectangle (box, 20);
    const auto face = box.reduced (10);
    g.setColour (Colour (0xff25282d));
    g.fillRoundedRectangle (face, 12);
    g.setColour (p.accent.withAlpha (0.8f));
    g.drawRoundedRectangle (face, 12, 1.6f);

    const auto words = [&g] (const juce::String& s, float cx, float cy, float size, Colour c, float spacing)
    {
        g.setColour (c);
        g.setFont (bold (size, spacing));
        g.drawText (s, Rectangle<float> (cx - 40, cy - size, 80, size * 2), juce::Justification::centred);
    };
    const float cx = box.getCentreX();
    words ("LEVEL", cx, face.getY() + 24, 12, p.text, 0.12f);

    constexpr float lo = -48, hi = 6, half = 8;
    const float top = face.getY() + 76, bottom = face.getBottom() - 70;
    const auto y = [&] (float db) { return bottom - (bottom - top) * (juce::jlimit (lo, hi, db) - lo) / (hi - lo); };
    for (float db : { 0.0f, -6.0f, -12.0f, -24.0f, -48.0f })
    {
        g.setColour (p.dim.withAlpha (0.9f));
        g.setFont (juce::Font (juce::FontOptions (9)));
        g.drawText (juce::String ((int) db), Rectangle<float> (cx - 11, y (db) - 5, 22, 10), juce::Justification::centred);
    }
    const float xs[2] = { cx - 22, cx + 22 }, values[2] = { d.inDb, d.outDb }, overs[2] = { clips.inDb, clips.outDb };
    const char* labels[2] = { "IN", "OUT" };
    for (int i = 0; i < 2; ++i)
    {
        clipLamp (g, Rectangle<float> (30, 16).withCentre ({ xs[i] + (i == 0 ? 2.0f : -2.0f), clipLamps (box).getCentreY() }), overs[i], p);
        const Rectangle<float> track (xs[i] - half, top, 2 * half, bottom - top);
        g.setColour (Colour (0xff141619));
        g.fillRoundedRectangle (track, 4);
        g.setColour (p.dim.withAlpha (0.35f));
        g.drawRoundedRectangle (track, 4, 1.0f);
        const auto inner = track.reduced (3);
        if (values[i] > lo)
        {
            g.setGradientFill (ColourGradient::vertical (p.text, top, p.accent, bottom));
            g.fillRoundedRectangle (inner.withTop (juce::jmax (inner.getY(), y (values[i]))), 2);
        }
        g.setColour (p.text.withAlpha (0.5f));
        g.drawHorizontalLine ((int) y (0), track.getX() + 2, track.getRight() - 2);
        words (labels[i], xs[i], bottom + 18, 11, p.text, 0.08f);
        words (values[i] <= floorDb + 1 ? juce::String ("-inf") : juce::String (std::abs (values[i]) < 0.05f ? 0.0f : values[i], 1), xs[i], bottom + 38, 11, p.accent, 0.0f);
    }
}
} // namespace paint

//==============================================================================
static const juce::Identifier styleProperty ("pedalStyle");
void setStyle (juce::Button& b, Style s) { b.getProperties().set (styleProperty, (int) s); b.repaint(); }

void Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&)
{
    skin->knob (g, Rectangle<int> (x, y, w, h).toFloat(), pos, a0, a1, palette);
}

void Look::drawToggleButton (Graphics& g, juce::ToggleButton& b, bool, bool)
{
    skin->toggle (g, b.getLocalBounds().toFloat(), (Style) (int) b.getProperties().getWithDefault (styleProperty, (int) Style::small), b.getToggleState(), b.isDown(), b.getButtonText(), palette);
}

//==============================================================================
void Classic::body (Graphics& g, const Pedal& p, const Palette& palette) { paint::body (g, p.box, p.top, p.bottom, p.face, palette.accent); }
void Classic::lamp (Graphics& g, float x, float y, bool lit, Colour colour, const Palette&) { paint::lamp (g, x, y, lit, colour); }
void Classic::meters (Graphics& g, Rectangle<float> box, const Display& d, Clips clips, const Palette& palette) { paint::meters (g, box, d, clips, palette); }

void Classic::knob (Graphics& g, Rectangle<float> area, float pos, float a0, float a1, const Palette& palette)
{
    const auto c = area.getCentre();
    const float outer = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 2.0f, r = outer * 0.76f, q = r * 0.78f, angle = a0 + pos * (a1 - a0);
    for (int i = 0; i <= 20; ++i)                       // the ring is lit up to the knob's position
    {
        const float t = (float) i / 20.0f, a = a0 + t * (a1 - a0);
        g.setColour (t <= pos + 0.001f ? palette.accent : palette.dim.withAlpha (0.55f));
        g.drawLine ({ c.getPointOnCircumference (outer - 6, a), c.getPointOnCircumference (outer, a) }, i % 5 == 0 ? 2.4f : 1.4f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillEllipse (c.x - r, c.y - r + 4, 2 * r, 2 * r);
    g.setGradientFill (ColourGradient::vertical (Colour (0xfffbf5e9), c.y - r, Colour (0xffb9ab93), c.y + r));
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setGradientFill (ColourGradient::vertical (Colour (0xffd9ccb5), c.y - q, Colour (0xfff6eedf), c.y + q));
    g.fillEllipse (c.x - q, c.y - q, 2 * q, 2 * q);
    g.setColour (palette.pointer);
    g.drawLine ({ c.getPointOnCircumference (r * 0.3f, angle), c.getPointOnCircumference (r * 0.95f, angle) }, 4.0f);
}

void Classic::toggle (Graphics& g, Rectangle<float> area, Style style, bool isOn, bool down, const juce::String& words, const Palette& palette)
{
    const auto c = area.getCentre();
    switch (style)
    {
        case Style::foot:
            paint::footswitch (g, area, down);
            break;

        case Style::slide:
        {
            const Rectangle<float> slot (c.x - 11, c.y - 24, 22, 48);
            const float ky = isOn ? slot.getY() + 11 : slot.getBottom() - 11;
            g.setColour (Colour (0xff0d2127));
            g.fillRoundedRectangle (slot, 11);
            g.setColour (palette.dim);
            g.drawRoundedRectangle (slot, 11, 1.2f);
            g.setGradientFill (ColourGradient::vertical (Colour (0xfffbf5e9), ky - 9, Colour (0xffb9ab93), ky + 9));
            g.fillEllipse (c.x - 9, ky - 9, 18, 18);
            break;
        }
        case Style::number:
        {
            const auto r = area.reduced (3);
            g.setColour (isOn ? palette.accent : palette.switchOff);
            g.fillRoundedRectangle (r, 8);
            g.setColour (isOn ? palette.pointer : palette.dim);
            g.setFont (bold (17));
            g.drawText (words, r, juce::Justification::centred);
            break;
        }
        case Style::small:
        {
            const Rectangle<float> track (c.x - 17, c.y - 9, 34, 18);
            g.setColour (isOn ? palette.accent : palette.switchOff);
            g.fillRoundedRectangle (track, 9);
            g.setColour (isOn ? palette.text : palette.dim);
            g.fillEllipse (isOn ? track.getRight() - 16 : track.getX() + 2, c.y - 7, 14, 14);
            break;
        }
    }
}

} // namespace ped
