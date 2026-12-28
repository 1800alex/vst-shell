namespace ped
{

juce::Font Skin::makeFont (float size, float spacing) const { return font != nullptr ? font (size, spacing) : bold (size, spacing); }

void Skin::text (Graphics& g, const juce::String& s, float cx, float cy, float size, Colour c, float spacing)
{
    g.setColour (c);
    g.setFont (makeFont (size, spacing));
    g.drawText (s, Rectangle<float> (cx - 150, cy - size, 300, size * 2), juce::Justification::centred);
}

void Skin::window (Graphics& g, Rectangle<float> r, const Palette& p)
{
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r, 10);
    g.setColour (p.accent.withAlpha (0.5f));
    g.drawRoundedRectangle (r, 10, 1.2f);
}

void Skin::meterBar (Graphics& g, Rectangle<float> track, float y, float zero, const Palette& p)
{
    g.setColour (p.text.withAlpha (0.16f));
    g.fillRect (track);
    g.setColour (p.text);
    g.fillRect (track.withTop (juce::jlimit (track.getY(), track.getBottom(), y)));
    g.fillRect (track.expanded (3, 0).withY (zero - 0.5f).withHeight (1.0f));
}

void Skin::meters (Graphics& g, Rectangle<float> box, const Display& d, Clips clips, const Palette& p)
{
    body (g, { "Level", box, Colour (0xff4a4f55), Colour (0xff24272b), Colour (0xff32363b) }, p);
    const float cx = box.getCentreX(), top = box.getY() + 86, bottom = box.getBottom() - 80;
    constexpr float lo = -48, hi = 6;
    const auto y = [&] (float db) { return bottom - (bottom - top) * (juce::jlimit (lo, hi, db) - lo) / (hi - lo); };
    text (g, "LEVEL", cx, box.getY() + 30, 12, p.text, 0.12f);
    for (float db : { 0.0f, -6.0f, -12.0f, -24.0f, -48.0f }) text (g, juce::String ((int) db), cx, y (db), 9, p.dim, 0.0f);
    const float values[] { d.inDb, d.outDb }, overs[] { clips.inDb, clips.outDb };
    for (int i = 0; i < 2; ++i)
    {
        const float x = cx + (i == 0 ? -22.0f : 22.0f);
        const auto lamps = Rectangle<float> (30, 16).withCentre ({ x + (i == 0 ? 2.0f : -2.0f), paint::clipLamps (box).getCentreY() });
        const bool over = overs[i] > 0.0f;
        g.setColour (over ? Colour (0xffd9452f) : p.text.withAlpha (0.12f));
        g.fillRoundedRectangle (lamps, 3);
        text (g, over ? "+" + juce::String (overs[i], overs[i] < 0.1f ? 2 : 1) : juce::String ("CLIP"), lamps.getCentreX(), lamps.getCentreY(), over ? 10.0f : 8.0f, over ? juce::Colours::white : p.dim, 0.04f);
        meterBar (g, Rectangle<float> (x - 6, top, 12, bottom - top), y (values[i]), y (0), p);
        text (g, i == 0 ? "IN" : "OUT", x, bottom + 18, 11, p.text, 0.08f);
        text (g, values[i] <= floorDb + 1 ? juce::String ("-inf") : juce::String (std::abs (values[i]) < 0.05f ? 0.0f : values[i], 1), x, bottom + 38, 11, p.accent, 0.0f);
    }
}

//==============================================================================
Colour Flat::colourOf (const Pedal& p) { return p.top.withMultipliedSaturation (1.1f).withMultipliedBrightness (1.25f); }
Colour Flat::menuFill (const Pedal& p) const { return colourOf (p).darker (0.35f); }

Palette Flat::onPedal (const Palette& p) const
{
    auto q = p;
    q.accent = p.text;                                  // one ink: an accent would fight with the body's colour
    q.dim = p.text.withAlpha (0.5f);
    q.switchOff = p.text.withAlpha (0.25f);
    return q;
}

void Flat::body (Graphics& g, const Pedal& p, const Palette&)
{
    g.setColour (colourOf (p));
    g.fillRoundedRectangle (p.box, corner());
}

void Flat::knob (Graphics& g, Rectangle<float> area, float pos, float a0, float a1, const Palette& p)
{
    const auto c = area.getCentre();
    const float outer = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 4.0f, r = outer * 0.74f, angle = a0 + pos * (a1 - a0);
    const auto arc = [&] (float to, Colour colour)
    {
        juce::Path path;
        path.addCentredArc (c.x, c.y, outer, outer, 0, a0, to, true);
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    arc (a1, p.text.withAlpha (0.22f));
    if (pos > 0.001f) arc (angle, p.text);
    g.setColour (p.text);
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    juce::Path hand;
    hand.startNewSubPath (c.getPointOnCircumference (r * 0.42f, angle));
    hand.lineTo (c.getPointOnCircumference (r * 0.8f, angle));
    g.setColour (p.pointer);
    g.strokePath (hand, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void Flat::toggle (Graphics& g, Rectangle<float> area, Style style, bool on, bool down, const juce::String& words, const Palette& p)
{
    const auto c = area.getCentre();
    const auto pill = [&] (Rectangle<float> r, Rectangle<float> dot)
    {
        g.setColour (on ? p.text : p.switchOff);
        g.fillRoundedRectangle (r, 9);
        g.setColour (on ? p.pointer : p.text);
        g.fillEllipse (dot);
    };
    switch (style)
    {
        case Style::foot:
        {
            const float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 4.0f, q = r * (down ? 0.66f : 0.76f);
            g.setColour (p.text);
            g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 3.0f);
            g.fillEllipse (c.x - q, c.y - q, 2 * q, 2 * q);
            break;
        }
        case Style::small:
            pill (Rectangle<float> (34, 18).withCentre (c), Rectangle<float> (12, 12).withCentre (c.translated (on ? 8.0f : -8.0f, 0)));
            break;
        case Style::slide:                              // a choice of two, neither is off
            g.setColour (p.switchOff);
            g.fillRoundedRectangle (Rectangle<float> (20, 46).withCentre (c), 10);
            g.setColour (p.text);
            g.fillEllipse (Rectangle<float> (14, 14).withCentre (c.translated (0, on ? -13.0f : 13.0f)));
            break;
        case Style::number:
            g.setColour (on ? p.text : p.switchOff);
            g.fillRoundedRectangle (area.reduced (3), 6);
            text (g, words, c.x, c.y, 17, on ? p.pointer : p.text, 0.0f);
            break;
    }
}

void Flat::lamp (Graphics& g, float x, float y, bool lit, Colour, const Palette& p)
{
    g.setColour (lit ? p.text : p.dim);
    if (lit) g.fillEllipse (x - 7, y - 7, 14, 14);
    else     g.drawEllipse (x - 6, y - 6, 12, 12, 2.0f);
}

} // namespace ped
