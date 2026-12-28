namespace med
{

void Look::lines (const Session& s, const std::function<void (float, int, Tick)>& f)
{
    const auto& v = s.view;
    const auto& o = s.settings();
    const Tick beat = std::max<Tick> (1, o.meter.beat()), bar = std::max<Tick> (1, o.meter.bar());
    const Tick from = (Tick) std::floor (v.left), to = (Tick) std::ceil (v.tick (v.width));
    if (o.grid.step > 0 && (double) o.grid.step / v.ticksPerPixel >= 6.0)
        for (Tick i = o.grid.floorIndex (from); o.grid.line (i) <= to; ++i)
            if (const auto t = o.grid.line (i); t % beat != 0) f ((float) v.x ((double) t), 0, t);
    if ((double) beat / v.ticksPerPixel >= 7.0)
        for (Tick t = from / beat * beat; t <= to; t += beat) if (t % bar != 0) f ((float) v.x ((double) t), 1, t);
    Tick every = bar;
    while ((double) every / v.ticksPerPixel < 7.0) every *= 2;
    for (Tick t = from / every * every; t <= to; t += every) f ((float) v.x ((double) t), 2, t);
}

void Look::drawRows (juce::Graphics& g, juce::Rectangle<int> area, const Session& s)
{
    const auto& v = s.view;
    const auto& key = s.settings().key;
    const auto clip = g.getClipBounds();
    g.setColour (theme.rowDark);
    g.fillRect (area);
    for (int r = std::max (0, (int) std::floor (v.row (clip.getY()))); r < (int) v.rows.size(); ++r)
    {
        const auto y = (float) (area.getY() + v.y (r));
        if (y > (float) clip.getBottom()) break;
        const int pitch = v.rows[(size_t) r];
        const bool light = key.scale > 0 ? key.contains (pitch) : ! isBlackKey (pitch);
        g.setColour (key.scale > 0 && key.isRoot (pitch) ? theme.rowRoot : light ? theme.rowLight : theme.rowDark);
        g.fillRect ((float) area.getX(), y, (float) area.getWidth(), (float) v.rowHeight);
        g.setColour (pitch % 12 == 0 ? theme.lineBeat : theme.rowLine);
        g.fillRect ((float) area.getX(), y + (float) v.rowHeight - 1.0f, (float) area.getWidth(), 1.0f);
    }
}

void Look::drawLines (juce::Graphics& g, juce::Rectangle<int> area, const Session& s)
{
    lines (s, [&] (float x, int strength, Tick)
    {
        g.setColour (strength == 2 ? theme.lineBar : strength == 1 ? theme.lineBeat : theme.lineStep);
        g.fillRect ((float) area.getX() + x, (float) area.getY(), 1.0f, (float) area.getHeight());
    });
}

void Look::drawNoteGlow (juce::Graphics& g, juce::Rectangle<float> r, const NoteState& n)
{
    if (theme.glow <= 0.0f || n.muted) return;
    const auto c = theme.note (n.velocity, n.selected);
    const float strength = theme.glow * (n.selected ? 1.0f : 0.35f + 0.65f * (float) n.velocity / 127.0f);
    for (const auto& [grow, alpha] : { std::pair { 7.0f, 0.05f }, { 4.5f, 0.08f }, { 2.5f, 0.14f } })
    {
        g.setColour (c.withAlpha (alpha * strength));
        g.fillRoundedRectangle (r.expanded (grow), theme.noteRadius + grow);
    }
}

void Look::drawTag (juce::Graphics& g, juce::Rectangle<float> r, const NoteState& n, juce::Colour c)
{
    if (n.muted) return;
    g.setColour (c);
    g.fillRect (r.withTrimmedRight (1.0f).withHeight (juce::jmin (4.0f, r.getHeight() * 0.4f)));
}

void Look::drawNote (juce::Graphics& g, juce::Rectangle<float> r, const NoteState& n)
{
    auto c = theme.note (n.velocity, n.selected);
    if (n.hovered) c = c.brighter (0.15f);
    const float radius = juce::jmin (theme.noteRadius, r.getHeight() * 0.5f, r.getWidth() * 0.5f);
    if (n.muted)
    {
        g.setColour (c.withAlpha (0.18f));
        g.fillRoundedRectangle (r, radius);
        g.setColour (c.withAlpha (0.6f));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
        return;
    }
    if (theme.depth > 0.0f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f * theme.depth));
        g.fillRoundedRectangle (r.translated (0.0f, 1.5f), radius);
    }
    g.setColour (theme.noteEdge);
    g.fillRoundedRectangle (r, radius);
    const auto body = r.reduced (juce::jmin (1.0f, r.getWidth() * 0.2f), 1.0f);
    if (theme.shine > 0.0f)
        g.setGradientFill ({ c.brighter (0.5f * theme.shine), 0.0f, body.getY(), c.darker (0.45f * theme.shine), 0.0f, body.getBottom(), false });
    else g.setColour (c);
    g.fillRoundedRectangle (body, radius);
    if (theme.shine > 0.0f && body.getHeight() > 6.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.35f * theme.shine));
        g.fillRect (body.getX() + radius * 0.6f, body.getY(), juce::jmax (0.0f, body.getWidth() - radius * 1.2f), 1.0f);
    }
    if (n.label.isNotEmpty() && body.getWidth() > 24.0f && body.getHeight() >= 10.0f)
    {
        g.setColour (theme.noteText.withAlpha (0.85f));
        g.setFont (theme.makeFont (juce::jmin (11.5f, body.getHeight() * 0.86f), true));
        g.drawText (n.label, body.reduced (4.0f, 0.0f), juce::Justification::centredLeft, false);
    }
}

void Look::drawGhost (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (theme.ghost);
    g.fillRoundedRectangle (r, juce::jmin (theme.noteRadius, r.getHeight() * 0.5f, r.getWidth() * 0.5f));
}

void Look::drawKey (juce::Graphics& g, juce::Rectangle<float> r, const KeyState& k)
{
    auto c = k.down ? theme.keyDown : k.black ? theme.keyBlack : theme.keyWhite;
    if (k.hovered && ! k.down) c = k.black ? c.brighter (0.2f) : c.darker (0.06f);
    if (theme.shine > 0.0f)
        g.setGradientFill (k.black ? juce::ColourGradient (c.brighter (0.25f * theme.shine), 0.0f, r.getY(), c.darker (0.4f), 0.0f, r.getBottom(), false)
                                   : juce::ColourGradient (c.darker (0.25f * theme.shine), r.getX(), 0.0f, c, r.getX() + 24.0f, 0.0f, false));
    else g.setColour (c);
    juce::Path shape;
    const float round = juce::jmin (2.5f, r.getHeight() * 0.3f);
    shape.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), round, round, false, true, false, true);
    if (k.black && theme.depth > 0.0f)
    {
        juce::Graphics::ScopedSaveState state (g);
        g.setColour (juce::Colours::black.withAlpha (0.4f * theme.depth));
        g.fillPath (shape, juce::AffineTransform::translation (2.0f, 1.5f));
    }
    g.fillPath (shape);
    if (! k.black) { g.setColour (theme.keyLine); g.fillRect (r.getX(), r.getBottom() - 1.0f, r.getWidth(), 1.0f); }
    if (k.root) { g.setColour (theme.accent); g.fillRect (r.getX(), r.getY() + 1.0f, 3.0f, r.getHeight() - 2.0f); }
    if (k.label.isNotEmpty())
    {
        g.setColour (k.down ? (theme.keyDown.getPerceivedBrightness() > 0.5f ? juce::Colours::black : juce::Colours::white).withAlpha (0.8f) : k.black ? theme.keyBlack.contrasting (0.65f) : theme.keyText);
        g.setFont (theme.makeFont (juce::jmin (11.0f, r.getHeight() * 0.9f), true));
        g.drawText (k.label, r.reduced (5.0f, 0.0f), juce::Justification::centredRight, true);
    }
}

void Look::drawRuler (juce::Graphics& g, juce::Rectangle<int> area, const Session& s)
{
    const auto& o = s.settings();
    const auto& v = s.view;
    const auto f = area.toFloat();
    g.setColour (theme.ruler);
    g.fillRect (area);
    if (o.loopEnd > o.loopStart)
    {
        const float a = (float) v.x ((double) o.loopStart), b = (float) v.x ((double) o.loopEnd);
        g.setColour (theme.loop.withAlpha (o.loopOn ? 0.30f : 0.10f));
        g.fillRect (f.getX() + a, f.getY(), b - a, f.getHeight());
        g.setColour (theme.loop.withAlpha (o.loopOn ? 1.0f : 0.4f));
        g.fillRect (f.getX() + a, f.getY(), b - a, 3.0f);
    }
    const Tick bar = o.meter.bar(), beat = o.meter.beat();
    float free = -100.0f;
    g.setFont (theme.makeFont (11.0f, true));
    lines (s, [&] (float x, int strength, Tick t)
    {
        const float h = strength == 2 ? 9.0f : strength == 1 ? 5.0f : 3.0f;
        g.setColour (strength == 2 ? theme.rulerText : theme.rulerText.withAlpha (0.4f));
        g.fillRect (f.getX() + x, f.getBottom() - h, 1.0f, h);
        if (strength != 2 || x < free) return;
        g.setColour (theme.rulerText);
        g.drawText (juce::String (t / bar + 1), juce::Rectangle<float> (f.getX() + x + 4.0f, f.getY() + 3.0f, 40.0f, f.getHeight() - 5.0f), juce::Justification::centredLeft, false);
        free = x + 30.0f;
    });
    if ((double) beat / v.ticksPerPixel >= 34.0)        // room for 1.2, 1.3 ...
    {
        g.setFont (theme.makeFont (9.5f));
        g.setColour (theme.rulerText.withAlpha (0.65f));
        for (Tick t = (Tick) v.left / beat * beat; (double) t < v.tick (v.width); t += beat)
            if (t % bar != 0) g.drawText (juce::String (t / bar + 1) + "." + juce::String (t % bar / beat + 1), juce::Rectangle<float> (f.getX() + (float) v.x ((double) t) + 4.0f, f.getY() + 4.0f, 34.0f, f.getHeight() - 6.0f), juce::Justification::centredLeft, false);
    }
}

void Look::drawVelocity (juce::Graphics& g, float x, float y, float bottom, const NoteState& n)
{
    const auto c = theme.note (n.velocity, n.selected).withMultipliedAlpha (n.muted ? 0.35f : 1.0f);
    if (theme.glow > 0.0f) { g.setColour (c.withMultipliedAlpha (0.18f * theme.glow)); g.fillRoundedRectangle (x - 3.0f, y - 3.0f, 9.0f, bottom - y + 3.0f, 3.0f); }
    g.setColour (c.withMultipliedAlpha (0.85f));
    g.fillRect (x, y, 3.0f, bottom - y);
    g.setColour (c);
    g.fillEllipse (x - 2.5f, y - 4.0f, 8.0f, 8.0f);
    if (n.selected) { g.setColour (theme.text); g.drawEllipse (x - 2.5f, y - 4.0f, 8.0f, 8.0f, 1.0f); }
}

void Look::drawPlayhead (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (theme.playhead.withAlpha (0.12f + 0.2f * theme.glow));
    g.fillRect (r.withSizeKeepingCentre (5.0f, r.getHeight()));
    g.setColour (theme.playhead);
    g.fillRect (r.withSizeKeepingCentre (1.4f, r.getHeight()));
}

void Look::drawMarquee (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (theme.accent.withAlpha (0.14f));
    g.fillRect (r);
    g.setColour (theme.accent.withAlpha (0.9f));
    g.drawRect (r, 1.0f);
}

juce::Path Look::icon (Icon i)
{
    juce::Path p, o;
    const auto stroke = [&] (float w = 0.1f) { juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (o, p); return o; };
    switch (i)
    {
        case Icon::pointer:
            p.startNewSubPath (0.26f, 0.10f); p.lineTo (0.26f, 0.82f); p.lineTo (0.43f, 0.66f); p.lineTo (0.55f, 0.92f); p.lineTo (0.67f, 0.86f); p.lineTo (0.56f, 0.61f); p.lineTo (0.78f, 0.60f); p.closeSubPath();
            return p;
        case Icon::pencil:
            p.startNewSubPath (0.14f, 0.86f); p.lineTo (0.20f, 0.62f); p.lineTo (0.68f, 0.14f); p.lineTo (0.86f, 0.32f); p.lineTo (0.38f, 0.80f); p.closeSubPath(); p.startNewSubPath (0.57f, 0.25f); p.lineTo (0.75f, 0.43f);
            return stroke();
        case Icon::eraser:
            p.startNewSubPath (0.14f, 0.62f); p.lineTo (0.58f, 0.18f); p.lineTo (0.86f, 0.46f); p.lineTo (0.50f, 0.82f); p.lineTo (0.34f, 0.82f); p.closeSubPath(); p.startNewSubPath (0.36f, 0.40f); p.lineTo (0.64f, 0.68f);
            return stroke();
        case Icon::knife:
            p.startNewSubPath (0.5f, 0.08f); p.lineTo (0.5f, 0.92f); p.startNewSubPath (0.36f, 0.32f); p.lineTo (0.10f, 0.32f); p.lineTo (0.10f, 0.68f); p.lineTo (0.36f, 0.68f); p.startNewSubPath (0.64f, 0.32f); p.lineTo (0.90f, 0.32f); p.lineTo (0.90f, 0.68f); p.lineTo (0.64f, 0.68f);
            return stroke();
        case Icon::undo:
        case Icon::redo:
            p.startNewSubPath (0.34f, 0.16f); p.lineTo (0.14f, 0.36f); p.lineTo (0.34f, 0.56f); p.startNewSubPath (0.14f, 0.36f); p.lineTo (0.60f, 0.36f); p.cubicTo (0.94f, 0.36f, 0.94f, 0.82f, 0.60f, 0.82f); p.lineTo (0.36f, 0.82f);
            if (i == Icon::redo) p.applyTransform (juce::AffineTransform::scale (-1.0f, 1.0f).translated (1.0f, 0.0f));
            return stroke();
        case Icon::bin:
            p.startNewSubPath (0.14f, 0.26f); p.lineTo (0.86f, 0.26f); p.startNewSubPath (0.38f, 0.24f); p.lineTo (0.38f, 0.12f); p.lineTo (0.62f, 0.12f); p.lineTo (0.62f, 0.24f); p.startNewSubPath (0.24f, 0.28f); p.lineTo (0.29f, 0.88f); p.lineTo (0.71f, 0.88f); p.lineTo (0.76f, 0.28f); p.startNewSubPath (0.42f, 0.42f); p.lineTo (0.42f, 0.72f); p.startNewSubPath (0.58f, 0.42f); p.lineTo (0.58f, 0.72f);
            return stroke (0.09f);
        case Icon::magnet:
            p.startNewSubPath (0.24f, 0.44f); p.lineTo (0.24f, 0.54f); p.cubicTo (0.24f, 0.92f, 0.76f, 0.92f, 0.76f, 0.54f); p.lineTo (0.76f, 0.44f);
            juce::PathStrokeType (0.2f, juce::PathStrokeType::curved, juce::PathStrokeType::butt).createStrokedPath (o, p);
            o.addRectangle (0.14f, 0.12f, 0.2f, 0.2f); o.addRectangle (0.66f, 0.12f, 0.2f, 0.2f);      // the poles
            return o;
        case Icon::fit:
            for (int k = 0; k < 4; ++k) { juce::Path q; q.startNewSubPath (0.12f, 0.36f); q.lineTo (0.12f, 0.12f); q.lineTo (0.36f, 0.12f); p.addPath (q, juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi * (float) k, 0.5f, 0.5f)); }
            p.addRectangle (0.34f, 0.40f, 0.32f, 0.20f);
            return stroke();
        case Icon::loop:
            p.startNewSubPath (0.16f, 0.52f); p.lineTo (0.16f, 0.40f); p.quadraticTo (0.16f, 0.28f, 0.30f, 0.28f); p.lineTo (0.84f, 0.28f); p.startNewSubPath (0.70f, 0.12f); p.lineTo (0.86f, 0.28f); p.lineTo (0.70f, 0.44f);
            { auto q = p; q.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi, 0.5f, 0.5f)); p.addPath (q); }
            return stroke();
        case Icon::grip:
            p.startNewSubPath (0.5f, 0.10f); p.lineTo (0.5f, 0.62f); p.startNewSubPath (0.28f, 0.42f); p.lineTo (0.5f, 0.64f); p.lineTo (0.72f, 0.42f); p.startNewSubPath (0.14f, 0.66f); p.lineTo (0.14f, 0.88f); p.lineTo (0.86f, 0.88f); p.lineTo (0.86f, 0.66f);
            return stroke();
        case Icon::none: break;
    }
    return p;
}

void Look::drawButton (juce::Graphics& g, juce::Rectangle<float> r, const ButtonState& b)
{
    auto c = b.on ? theme.buttonOn : theme.button;
    if (b.enabled && b.over) c = c.contrasting (0.07f);
    if (b.enabled && b.down) c = c.contrasting (0.14f);
    r = r.reduced (0.5f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (b.on ? theme.accent.withAlpha (0.8f) : c.contrasting (0.10f));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    const auto ink = theme.text.withMultipliedAlpha (b.enabled ? 1.0f : 0.35f);
    g.setColour (ink);
    if (b.icon != Icon::none)
    {
        const auto side = juce::jmin (r.getWidth(), r.getHeight()) - 9.0f;
        const auto box = b.text.isEmpty() ? r.withSizeKeepingCentre (side, side) : r.withWidth (r.getHeight()).withSizeKeepingCentre (side, side);
        g.fillPath (icon (b.icon), juce::AffineTransform::scale (side).translated (box.getX(), box.getY()));
        if (b.text.isNotEmpty()) r.removeFromLeft (r.getHeight() - 6.0f);
    }
    if (b.menu)
    {
        auto a = r.removeFromRight (15.0f).withSizeKeepingCentre (6.0f, 3.5f);
        juce::Path p;
        p.addTriangle (a.getX(), a.getY(), a.getRight(), a.getY(), a.getCentreX(), a.getBottom());
        g.setColour (theme.textDim);
        g.fillPath (p);
        g.setColour (ink);
        r.removeFromLeft (6.0f);
    }
    if (b.text.isNotEmpty())
    {
        g.setFont (theme.makeFont (12.0f, true));
        g.drawText (b.text, r, b.menu ? juce::Justification::centredLeft : juce::Justification::centred, true);
    }
}

} // namespace med
