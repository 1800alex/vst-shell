#include "curve_editor.h"

#include <utility>

namespace crv
{

juce::String encode (const Curve& c)
{
    juce::String s ("crv1|" + juce::String ((int) c.shape) + "|");
    for (const auto& p : c.points) s << juce::String (p.x, 9) << "," << juce::String (p.y, 9) << ";";
    return s;
}

std::optional<Curve> decode (const juce::String& text)
{
    const auto parts = juce::StringArray::fromTokens (text, "|", {});
    if (parts.size() != 3 || parts[0] != "crv1" || parts[1].length() != 1 || ! parts[1].containsOnly ("0123")) return {};
    Curve c { {}, (Shape) parts[1].getIntValue() };
    for (const auto& row : juce::StringArray::fromTokens (parts[2], ";", {}))
    {
        if (row.isEmpty()) continue;
        const auto xy = juce::StringArray::fromTokens (row, ",", {});
        if (xy.size() != 2) return {};
        for (const auto& v : xy) if (v.isEmpty() || ! v.containsOnly ("0123456789.") || v.getDoubleValue() > 1.0) return {};
        const Point p { xy[0].getDoubleValue(), xy[1].getDoubleValue() };
        if (! c.points.empty() && p.x <= c.points.back().x) return {};
        c.points.push_back (p);
    }
    if (c.points.size() < 2 || c.points.size() > Curve::maxPoints) return {};
    return c;
}

//==============================================================================
static constexpr float reach = 9.0f;                    // from a point's middle, in pixels

CurveEditor::CurveEditor() { setTitle ("Curve"); }

void CurveEditor::set (Curve c) { held = -1; curve = std::move (c); repaint(); }
void CurveEditor::setSource (std::function<double (double)> f) { cancel(); source = std::move (f); repaint(); }
void CurveEditor::setActive (bool b) { if (std::exchange (active, b) != b) repaint(); }
void CurveEditor::setStyle (Style s) { style = std::move (s); repaint(); }
void CurveEditor::setLabels (Labels l) { labels = std::move (l); repaint(); }
void CurveEditor::setPlayhead (double x) { if (! juce::exactlyEqual (std::exchange (playhead, x), x)) repaint(); }

void CurveEditor::cancel()
{
    if (held < 0) return;
    held = -1;
    curve = before;
    changed();
}

//==============================================================================
juce::Rectangle<float> CurveEditor::plot() const { return style.margins.subtractedFrom (getLocalBounds()).toFloat(); }

juce::Point<float> CurveEditor::position (Point p) const
{
    const auto box = plot();
    return { box.getX() + (float) p.x * box.getWidth(), box.getBottom() - (float) p.y * box.getHeight() };
}

Point CurveEditor::pointAt (juce::Point<float> at) const
{
    const auto box = plot();
    return { juce::jlimit (0.0f, 1.0f, (at.x - box.getX()) / box.getWidth()), juce::jlimit (0.0f, 1.0f, (box.getBottom() - at.y) / box.getHeight()) };
}

void CurveEditor::mouseDown (const juce::MouseEvent& e)
{
    if (source || ! plot().expanded (7).contains (e.position)) return;
    before = curve;
    for (int i = 0; i < (int) curve.points.size(); ++i)
    {
        if (position (curve.points[(std::size_t) i]).getDistanceFrom (e.position) >= reach) continue;
        if (! e.mods.isPopupMenu()) { held = i; repaint(); }
        else if (curve.remove (i)) { changed(); finish (before); }
        return;
    }
    if (e.mods.isPopupMenu()) return;
    held = curve.put (pointAt (e.position));
    if (held >= 0) changed();
}

void CurveEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0) return;
    curve.move (held, pointAt (e.position));
    changed();
}

void CurveEditor::mouseUp (const juce::MouseEvent&)
{
    if (std::exchange (held, -1) < 0) return;
    repaint();
    finish (before);
}

//==============================================================================
void CurveEditor::paint (juce::Graphics& g)
{
    const auto box = plot();
    if (box.isEmpty()) return;
    const auto left = juce::Justification::centredLeft;
    g.setColour (style.background);
    g.fillRect (box.expanded (7));
    g.setFont (style.font ? style.font() : juce::Font (juce::FontOptions (12.0f)));

    const int wide = juce::jmax (0, style.margins.getLeft() - 13);
    g.setColour (style.text);
    g.drawText (labels.top, 0, (int) box.getY() - 7, wide, 16, left);
    g.drawText (labels.bottom, 0, (int) box.getBottom() - 9, wide, 16, left);
    const auto middle = juce::Rectangle<int> (0, (int) box.getCentreY() - 8, wide, 16);
    if (held >= 0 && labels.held)
    {
        g.setColour (style.point);
        g.drawText (labels.held (curve.points[(std::size_t) held].y), middle, left);
        g.setColour (style.text);
    }
    else g.drawText (labels.middle, middle, left);

    for (int i = 0; i <= style.columns; ++i)
    {
        const double t = (double) i / style.columns;
        const auto x = position ({ t, 0 }).x;
        g.setColour (style.text.withAlpha (0.18f));
        g.drawVerticalLine (juce::roundToInt (x), box.getY(), box.getBottom());
        if (i % 2 != 0) continue;
        g.drawHorizontalLine (juce::roundToInt (position ({ 0, t }).y), box.getX(), box.getRight());
        g.setColour (style.text.withAlpha (0.8f));
        if (labels.x) g.drawText (labels.x (t), juce::jmin (getWidth() - 58, (int) x - 18), getHeight() - 19, 58, 18, juce::Justification::centred);
    }
    g.setColour (style.text.withAlpha (0.8f));
    g.drawText (labels.corner, 0, getHeight() - 19, juce::jmin (48, wide), 18, left);

    const auto value = [this] (double x) { return source ? source (x) : curve.at (x); };
    juce::Path path;
    path.startNewSubPath (position ({ 0, value (0) }));
    for (int x = 1; x <= (int) box.getWidth(); ++x)
    {
        const double t = x / (double) box.getWidth();
        path.lineTo (position ({ t, value (t) }));
    }
    g.setColour (active || held >= 0 ? style.line : style.text.withAlpha (0.55f));
    g.strokePath (path, juce::PathStrokeType (2.2f));
    if (! source)
    {
        g.setColour (style.point);
        for (const auto& p : curve.points) g.fillEllipse (juce::Rectangle<float> (10, 10).withCentre (position (p)));
    }
    const double head = getPlayhead();
    if (head < 0) return;
    g.setColour (style.text);
    g.drawVerticalLine (juce::roundToInt (position ({ head, 0 }).x), box.getY(), box.getBottom());
}

} // namespace crv
