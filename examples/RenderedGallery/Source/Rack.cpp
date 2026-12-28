// Included by Editor.cpp.

rui::Knob& RackPage::knob (const juce::String& item, const juce::String& param, juce::Point<int> c, int size, const juce::String& caption)
{
    auto& k = add<rui::Knob> (juce::Rectangle<int> (size, size).withCentre (c), kit, item);
    knobs.push_back (&k);
    k.setMouseDragSensitivity (220);
    sliderAttachments.push_back (std::make_unique<APVTS::SliderAttachment> (proc.apvts, param, k));
    auto& p = proc.param (param);
    k.setDoubleClickReturnValue (true, p.convertFrom0to1 (p.getDefaultValue()));
    k.setPopupDisplayEnabled (true, false, this);
    if (caption.isNotEmpty()) label (caption, c.translated (0, size / 2 + 6));
    return k;
}

rui::Button& RackPage::button (const juce::String& item, const juce::String& param, juce::Point<int> c, int width, const juce::String& caption)
{
    const auto it = kit.get (item);
    const auto n = it != nullptr ? it->naturalSize() : juce::Point<float> (1.0f, 1.0f);
    const int height = juce::roundToInt ((float) width * n.y / n.x);
    auto& b = add<rui::Button> (juce::Rectangle<int> (width, height).withCentre (c), kit, item, caption);
    buttons.push_back (&b);
    if (param.isNotEmpty()) buttonAttachments.push_back (std::make_unique<APVTS::ButtonAttachment> (proc.apvts, param, b));
    b.advance (10.0);                                   // start where it is, without a movement
    if (caption.isNotEmpty()) label (caption, c.translated (0, height / 2 + 6));
    return b;
}

rui::Fader& RackPage::fader (const juce::String& param, juce::Rectangle<int> area, const juce::String& caption)
{
    auto& f = add<rui::Fader> (area, kit);
    sliderAttachments.push_back (std::make_unique<APVTS::SliderAttachment> (proc.apvts, param, f));
    f.setPopupDisplayEnabled (true, false, this);
    label (caption, { area.getCentreX(), area.getBottom() + 8 });
    return f;
}

void RackPage::label (const juce::String& text, juce::Point<int> centre, float height) { labels.push_back ({ text, centre, height }); }

void RackPage::advance (const Live& live)
{
    for (auto* k : knobs) { k->setTint (live.tint); k->setGlow (live.glow); }
    for (auto* b : buttons) { b->setGlow (live.glow); b->advance (live.dt); }
}

//==============================================================================
st::SpectrumAnalyzerOptions Trace::options()
{
    st::SpectrumAnalyzerOptions o;
    o.nonConsuming = true;
    o.lowestShownDb = -78.0f;
    return o;
}

Trace::Trace (st::AnalyzerSource& s) : analyser (s, options()) { setInterceptsMouseClicks (false, false); }

void Trace::advance (double dt) { if (analyser.update (dt)) repaint(); }

void Trace::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.reduceClipRegion (getLocalBounds());
    g.setColour (colour.withAlpha (0.10f * juce::jmin (1.0f, glow)));
    for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        g.fillRect (r.getX() + r.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f), r.getY(), 1.0f, r.getHeight());
    for (int i = 1; i < 6; ++i) g.fillRect (r.getX(), r.getY() + r.getHeight() * (float) i / 6.0f, r.getWidth(), 1.0f);

    const auto fill = analyser.createPath (r, -78.0f, 0.0f, 20.0f, 20000.0f, true), line = analyser.createPath (r, -78.0f, 0.0f, 20.0f, 20000.0f, false);
    const float a = juce::jlimit (0.0f, 1.0f, glow);
    g.setGradientFill ({ colour.withAlpha (0.42f * a), 0.0f, r.getY(), colour.withAlpha (0.02f * a), 0.0f, r.getBottom(), false });
    g.fillPath (fill);
    for (const auto& [width, alpha] : { std::pair { 9.0f, 0.07f }, { 5.0f, 0.14f }, { 2.6f, 0.35f } })
    {
        g.setColour (colour.withAlpha (alpha * a));
        g.strokePath (line, juce::PathStrokeType (width, juce::PathStrokeType::curved));
    }
    g.setColour (colour.interpolatedWith (juce::Colours::white, 0.65f).withAlpha (a));
    g.strokePath (line, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
}
