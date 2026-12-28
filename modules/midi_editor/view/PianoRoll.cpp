namespace med
{

namespace
{
constexpr int toolbarHeight = 34, rulerHeight = 24, keysWidth = 72, barSize = 12, footerHeight = 20, dividerHeight = 6;

juce::String laneName (int lane)
{
    static const std::map<int, const char*> names { { -1, "Velocity" }, { 1, "Modulation" }, { 2, "Breath" }, { 7, "Volume" }, { 10, "Pan" }, { 11, "Expression" },
        { 64, "Sustain" }, { 71, "Resonance" }, { 74, "Cutoff" }, { pitchBend, "Pitch bend" }, { channelPressure, "Pressure" } };
    const auto it = names.find (lane);
    return it != names.end() ? juce::String (it->second) : "CC " + juce::String (lane);
}

struct GridChoice { const char* name; Tick step; };
const std::vector<GridChoice>& gridChoices()
{
    static const std::vector<GridChoice> all { { "1/1", 4 * ppq }, { "1/2", 2 * ppq }, { "1/4", ppq }, { "1/8", ppq / 2 }, { "1/16", ppq / 4 }, { "1/32", ppq / 8 }, { "1/64", ppq / 16 },
        { "1/4 T", ppq * 2 / 3 }, { "1/8 T", ppq / 3 }, { "1/16 T", ppq / 6 }, { "1/32 T", ppq / 12 }, { "1/8 D", ppq * 3 / 4 }, { "1/16 D", ppq * 3 / 8 } };
    return all;
}
juce::String gridName (Tick step)
{
    for (const auto& c : gridChoices()) if (c.step == step) return c.name;
    return juce::String ((double) step / (double) ppq, 2) + " beats";
}

const char* const noteNames[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
}

struct PianoRoll::MenuLook : juce::LookAndFeel_V4
{
    void use (const Theme& t)
    {
        theme = t;
        setColour (juce::PopupMenu::backgroundColourId, t.bar);
        setColour (juce::PopupMenu::textColourId, t.text);
        setColour (juce::PopupMenu::headerTextColourId, t.textDim);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, t.buttonOn);
        setColour (juce::PopupMenu::highlightedTextColourId, t.text);
    }
    juce::Font getPopupMenuFont() override { return theme.makeFont (14.0f); }
    Theme theme;
};

//==============================================================================
/** The note area. */
class PianoRoll::Notes : public juce::Component
{
public:
    explicit Notes (PianoRoll& r) : roll (r) { setOpaque (true); setTitle ("Notes"); }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds();
        const auto& v = roll.desk.view;
        const auto& c = roll.desk.clip.get();
        roll.look->drawRows (g, area, roll.desk);
        roll.look->drawLines (g, area, roll.desk);
        roll.drawGhosts (g);
        const auto clip = g.getClipBounds().toFloat().expanded (10.0f);

        struct Shown { juce::Rectangle<float> box; Look::NoteState state; };
        std::vector<Shown> shown;
        for (const auto& n : c.notes)
        {
            const float x = (float) v.x ((double) n.start), right = (float) v.x ((double) n.end());
            if (x > clip.getRight()) break;                         // sorted by start
            const int row = v.rowOf (n.pitch);
            const float y = (float) v.y (row), h = (float) v.rowHeight - 1.0f;
            if (right < clip.getX() || row < 0 || y > clip.getBottom() || y + h < clip.getY()) continue;
            shown.push_back ({ { x, y, juce::jmax (3.0f, right - x), h },
                               { n.pitch, n.velocity, roll.desk.isSelected (n.id), n.id == hovered, n.muted, isBlackKey (n.pitch),
                                 right - x > 24.0f && h >= 11.0f ? roll.labelFor (n.pitch) : juce::String(), n.tag } });
        }
        if (roll.look->theme.glow > 0.0f) for (const auto& s : shown) roll.look->drawNoteGlow (g, s.box, s.state);
        for (const bool selected : { false, true })                 // the selected ones on top
            for (const auto& s : shown)
            {
                if (s.state.selected != selected) continue;
                roll.look->drawNote (g, s.box, s.state);
                const auto& tags = roll.look->theme.tags;
                if (s.state.tag > 0 && s.state.tag <= (int) tags.size()) roll.look->drawTag (g, s.box, s.state, tags[(std::size_t) s.state.tag - 1]);
            }

        if (const auto end = v.x ((double) c.length); end < (double) getWidth())
        {
            g.setColour (roll.look->theme.outside);
            g.fillRect (juce::Rectangle<float> ((float) end, 0.0f, (float) getWidth(), (float) getHeight()));
        }
        if (const auto at = (float) v.x ((double) roll.desk.cursor()); at >= 0.0f)
        {
            g.setColour (roll.look->theme.cursor.withAlpha (0.7f));
            g.fillRect (at, 0.0f, 1.0f, (float) getHeight());
        }
        if (const auto m = roll.mouse.marquee())
            roll.look->drawMarquee (g, juce::Rectangle<float>::leftTopRightBottom ((float) v.x (m->from), (float) ((m->top - v.top) * v.rowHeight), (float) v.x (m->to), (float) ((m->bottom - v.top) * v.rowHeight)));
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto* n = roll.mouse.noteAt (e.position.x, e.position.y);
        if (const Id id = n != nullptr ? n->id : 0; id != hovered) { hovered = id; repaint(); }
        roll.hoverKey (roll.desk.view.pitchAt (e.position.y));
        showCursor (e);
        roll.setHint (n != nullptr ? juce::String (pitchName (n->pitch)) + "   vel " + juce::String (n->velocity) + "   ch " + juce::String (n->channel + 1)
                                   : juce::String ("Click: add   Drag: select   Shift-drag: paint   Alt-drag: erase   Ctrl: off the grid").replace ("Ctrl", isMac ? "Cmd" : "Ctrl"));
    }
    void mouseExit (const juce::MouseEvent&) override { hovered = 0; roll.hoverKey (-1); roll.setHint ({}); repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        roll.grabKeyboardFocus();
        if (e.mods.isMiddleButtonDown()) { pan = std::pair (roll.desk.view.left, roll.desk.view.top); return; }
        taken = roll.onNotePress && roll.onNotePress (e, roll.mouse.noteAt (e.position.x, e.position.y));
        if (taken) { repaint(); return; }
        roll.mouse.down (roll.pointer (e));
        beginDragAutoRepeat (30);                                   // goes on scrolling while the mouse rests outside
        after (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto& v = roll.desk.view;
        if (pan)
        {
            v.left = pan->first - e.getOffsetFromDragStart().x * v.ticksPerPixel;
            v.top = pan->second - e.getOffsetFromDragStart().y / v.rowHeight;
            v.clamp (roll.desk.clip.get().length);
            roll.refresh();
            return;
        }
        if (taken || ! roll.mouse.isActive()) return;
        const auto beyond = [] (float p, int size) { return p < 0.0f ? p : p > (float) size ? p - (float) size : 0.0f; };
        const float dx = juce::jlimit (-40.0f, 40.0f, beyond (e.position.x, getWidth())), dy = juce::jlimit (-24.0f, 24.0f, beyond (e.position.y, getHeight()));
        if (! juce::approximatelyEqual (dx, 0.0f) || ! juce::approximatelyEqual (dy, 0.0f))
        {
            v.left += dx * 0.5 * v.ticksPerPixel;
            v.top += dy * 0.15 / v.rowHeight * 4.0;
            v.clamp (roll.desk.clip.get().length);
            roll.refresh();
        }
        roll.mouse.drag (roll.pointer (e));
        after (e);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (pan) { pan.reset(); return; }
        if (std::exchange (taken, false)) return;
        roll.mouse.up (roll.pointer (e));
        roll.setHint ({});
        after (e);
        if (roll.mouse.wantsMenu() && e.mods.isPopupMenu()) roll.showMenu (roll.createMenu(), nullptr);
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { roll.wheel (e, w, e.position); }
    void mouseMagnify (const juce::MouseEvent& e, float scale) override { roll.desk.view.zoomTime (1.0 / juce::jmax (0.1f, scale), e.position.x, roll.desk.clip.get().length); roll.refresh(); }
    void modifierKeysChanged (const juce::ModifierKeys&) override { if (isMouseOver()) setCursorFor (roll.mouse.cursorAt (current())); }

private:
    Pointer current() const
    {
        const auto p = getMouseXYRelative();
        const auto m = juce::ModifierKeys::getCurrentModifiers();
        return { (double) p.x, (double) p.y, m.isCommandDown(), m.isShiftDown(), m.isAltDown() };
    }
    void showCursor (const juce::MouseEvent& e) { setCursorFor (roll.mouse.cursorAt (roll.pointer (e))); }
    void setCursorFor (Cursor c)
    {
        using M = juce::MouseCursor;
        switch (c)
        {
            case Cursor::normal: setMouseCursor (M::NormalCursor); break;
            case Cursor::move:   setMouseCursor (M::DraggingHandCursor); break;
            case Cursor::start:  setMouseCursor (M::LeftEdgeResizeCursor); break;
            case Cursor::end:    setMouseCursor (M::RightEdgeResizeCursor); break;
            case Cursor::pencil: setMouseCursor (M::CopyingCursor); break;
            case Cursor::eraser: setMouseCursor (M::CrosshairCursor); break;
            case Cursor::knife:  setMouseCursor (M::IBeamCursor); break;
            case Cursor::level:  setMouseCursor (M::UpDownResizeCursor); break;
        }
    }
    void after (const juce::MouseEvent&) { if (const auto& h = roll.mouse.hint(); ! h.empty()) roll.setHint (h); repaint(); }

    static constexpr bool isMac =
       #if JUCE_MAC
        true;
       #else
        false;
       #endif
    PianoRoll& roll;
    Id hovered = 0;
    std::optional<std::pair<double, double>> pan;
    bool taken = false;                                 // by onNotePress, until the button is up
};

/** Only the playhead: so the notes aren't painted again as a whole for every frame. */
class PianoRoll::Overlay : public juce::Component
{
public:
    explicit Overlay (PianoRoll& r) : roll (r) { setInterceptsMouseClicks (false, false); }
    void moveTo (double tick)
    {
        const int now = tick >= 0.0 ? juce::roundToInt (roll.desk.view.x (tick)) : -100;
        if (now == at) return;
        for (int x : { at, now }) if (x > -10 && x < getWidth() + 10) repaint (x - 4, 0, 9, getHeight());
        at = now;
    }
    void paint (juce::Graphics& g) override { if (at > -10 && at < getWidth() + 10) roll.look->drawPlayhead (g, juce::Rectangle<int> (at - 4, 0, 9, getHeight()).toFloat()); }

private:
    PianoRoll& roll;
    int at = -100;
};

//==============================================================================
class PianoRoll::Keys : public juce::Component
{
public:
    explicit Keys (PianoRoll& r) : roll (r) { setOpaque (true); setTitle ("Keys"); }

    void paint (juce::Graphics& g) override
    {
        const auto& v = roll.desk.view;
        const auto& o = roll.desk.settings();
        const auto& t = roll.look->theme;
        g.fillAll (t.keyLine);
        const bool piano = (int) v.rows.size() == 128, names = ! o.rowNames.empty();
        const float w = (float) getWidth();
        const auto state = [&] (int pitch)
        {
            juce::String label;
            if (names || ! piano || pitch % 12 == 0 || pitch == hovered) label = roll.labelFor (pitch);
            return Look::KeyState { pitch, isBlackKey (pitch), roll.held.contains (pitch), pitch == hovered, o.key.scale > 0 && o.key.isRoot (pitch), v.rowHeight >= (piano && ! names && pitch % 12 == 0 ? 5.5 : 8.0) ? label : juce::String() };
        };
        for (const bool black : { false, true })                    // on a piano the black ones lie on top of the white ones
            for (int r = 0; r < (int) v.rows.size(); ++r)
            {
                const int pitch = v.rows[(size_t) r];
                if (isBlackKey (pitch) != black) continue;
                juce::Rectangle<float> k (0.0f, (float) v.y (r), w - 1.0f, (float) v.rowHeight);
                if (piano && black) k.setWidth (names ? w * 0.8f : w * 0.62f);
                if (piano && ! black)                               // a white key reaches half under its black neighbours
                {
                    if (pitch < 127 && isBlackKey (pitch + 1)) k.setTop (k.getY() - (float) v.rowHeight * 0.5f);
                    if (pitch > 0 && isBlackKey (pitch - 1)) k.setBottom (k.getBottom() + (float) v.rowHeight * 0.5f);
                }
                if (! k.intersects (g.getClipBounds().toFloat())) continue;
                roll.look->drawKey (g, k, state (pitch));
            }
        if (t.depth > 0.0f)
        {
            g.setGradientFill ({ juce::Colours::black.withAlpha (0.35f * t.depth), w, 0.0f, juce::Colours::transparentBlack, w - 7.0f, 0.0f, false });
            g.fillRect (w - 7.0f, 0.0f, 7.0f, (float) getHeight());
        }
    }

    void repaintHover (int pitch) { if (pitch != hovered) { hovered = pitch; repaint(); } }
    void mouseMove (const juce::MouseEvent& e) override { repaintHover (roll.desk.view.pitchAt (e.position.y)); roll.setHint ("Click: listen   Double-click: select the row"); }
    void mouseExit (const juce::MouseEvent&) override { repaintHover (-1); roll.setHint ({}); }
    void mouseDown (const juce::MouseEvent& e) override { roll.grabKeyboardFocus(); play (e); }
    void mouseDrag (const juce::MouseEvent& e) override { play (e); }
    void mouseUp (const juce::MouseEvent&) override { stop(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        Ids ids = e.mods.isCommandDown() ? roll.desk.selection() : Ids {};
        for (const auto& n : roll.desk.clip.get().notes) if (n.pitch == roll.desk.view.pitchAt (e.position.y)) ids.insert (n.id);
        roll.desk.select (std::move (ids));
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { roll.wheel (e, w, { 0.0f, e.position.y }); }

private:
    void play (const juce::MouseEvent& e)
    {
        const int pitch = roll.desk.view.pitchAt (e.position.y);
        if (pitch == sounding) return;
        stop();
        sounding = pitch;
        repaintHover (pitch);
        // further out is harder, as on many a drum pad
        if (roll.desk.audition) roll.desk.audition (pitch, juce::jlimit (30, 127, juce::roundToInt (40.0f + 87.0f * e.position.x / (float) getWidth())), roll.desk.settings().channel);
    }
    void stop() { if (sounding >= 0 && roll.desk.audition) roll.desk.audition (sounding, 0, roll.desk.settings().channel); sounding = -1; }

    PianoRoll& roll;
    int hovered = -1, sounding = -1;
};

//==============================================================================
/** Bars, the loop and the end of the clip. Click: cursor. Drag: loop. Double-click: loop on or off. */
class PianoRoll::Ruler : public juce::Component
{
public:
    explicit Ruler (PianoRoll& r) : roll (r) { setOpaque (true); setTitle ("Time"); }

    void paint (juce::Graphics& g) override
    {
        roll.look->drawRuler (g, getLocalBounds(), roll.desk);
        const auto& v = roll.desk.view;
        const auto& t = roll.look->theme;
        const float h = (float) getHeight(), end = (float) v.x ((double) roll.desk.clip.get().length), at = (float) v.x ((double) roll.desk.cursor());
        juce::Path p;
        p.addTriangle (end, h, end, h - 11.0f, end - 9.0f, h);
        g.setColour (t.rulerText);
        g.fillPath (p);
        p.clear();
        p.addTriangle (at - 5.0f, h - 8.0f, at + 5.0f, h - 8.0f, at, h);
        g.setColour (t.cursor);
        g.fillPath (p);
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (onEnd (e) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        roll.setHint (onEnd (e) ? "Drag: length of the clip" : "Click: play from here   Drag: loop   Double-click: loop on or off");
    }
    void mouseExit (const juce::MouseEvent&) override { roll.setHint ({}); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        roll.grabKeyboardFocus();
        start = tick (e);
        ending = onEnd (e);
        if (ending) roll.desk.clip.begin();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto now = tick (e);
        if (ending)
        {
            const auto least = std::max<Tick> (1, roll.desk.settings().grid.step);
            roll.desk.clip.preview ([&] (Content& c) { c.length = std::max (least, now); });
        }
        else if (e.mouseWasDraggedSinceMouseDown())
            roll.desk.set ([&] (Settings& s) { if (now != start) { s.loopOn = true; s.loopStart = std::min (start, now); s.loopEnd = std::max (start, now); } });
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (std::exchange (ending, false)) { roll.desk.clip.commit ("Clip length"); return; }
        if (e.mouseWasDraggedSinceMouseDown()) return;
        roll.desk.setCursor (start);
        if (roll.onSeek) roll.onSeek (roll.desk.cursor());
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { roll.desk.set ([] (Settings& s) { s.loopOn = ! s.loopOn; }); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { roll.wheel (e, w, { e.position.x, 0.0f }); }

private:
    Tick tick (const juce::MouseEvent& e) const
    {
        const auto t = std::max<Tick> (0, (Tick) std::llround (roll.desk.view.tick (e.position.x)));
        return e.mods.isCommandDown() ? t : roll.desk.settings().grid.snap (t);
    }
    bool onEnd (const juce::MouseEvent& e) const { const auto d = e.position.x - (float) roll.desk.view.x ((double) roll.desk.clip.get().length); return d > -10.0f && d < 4.0f && e.position.y > (float) getHeight() - 13.0f; }

    PianoRoll& roll;
    Tick start = 0;
    bool ending = false;
};

//==============================================================================
/** Velocities or a controller. Its upper edge can be dragged. */
class PianoRoll::Lane : public juce::Component
{
public:
    explicit Lane (PianoRoll& r) : roll (r) { setOpaque (true); setTitle ("Lane"); }
    static constexpr int margin = 5;

    void paint (juce::Graphics& g) override
    {
        const auto& t = roll.look->theme;
        const auto& v = roll.desk.view;
        const auto& c = roll.desk.clip.get();
        const auto area = getLocalBounds();
        const float top = (float) (dividerHeight + margin), h = (float) inner(), bottom = top + h;
        g.fillAll (t.lane);
        roll.look->drawLines (g, area, roll.desk);
        g.setColour (t.lineBeat.withMultipliedAlpha (0.6f));
        for (float f : { 0.25f, 0.5f, 0.75f }) g.fillRect (0.0f, top + h * f, (float) getWidth(), 1.0f);
        const int lane = roll.desk.settings().lane;
        if (lane < 0)
        {
            for (const bool selected : { false, true })
                for (const auto& n : c.notes)
                    if (const float x = (float) v.x ((double) n.start); x > -8.0f && x < (float) getWidth() + 8.0f && roll.desk.isSelected (n.id) == selected)
                        roll.look->drawVelocity (g, x, bottom - h * (float) n.velocity / 127.0f, bottom, { n.pitch, n.velocity, selected, false, n.muted, false, {} });
        }
        else
        {
            const auto y = [&] (int value) { return bottom - h * (float) value / (float) controllerMax (lane); };
            float last = y (edits::valueAt (c, lane, (Tick) std::floor (v.left)));
            juce::Path line;
            line.startNewSubPath (-4.0f, last);
            for (const auto& p : c.points)
            {
                if (p.controller != lane || (double) p.at <= v.left) continue;
                const float x = (float) v.x ((double) p.at);
                if (x > (float) getWidth()) break;
                line.lineTo (x, last);
                last = y (p.value);
                line.lineTo (x, last);
            }
            line.lineTo ((float) getWidth() + 4.0f, last);
            auto fill = line;
            const float base = lane == pitchBend ? y (8192) : bottom;
            fill.lineTo ((float) getWidth() + 4.0f, base);
            fill.lineTo (-4.0f, base);
            fill.closeSubPath();
            g.setColour (t.accent.withAlpha (0.25f));
            g.fillPath (fill);
            if (t.glow > 0.0f) { g.setColour (t.accent.withAlpha (0.2f * t.glow)); g.strokePath (line, juce::PathStrokeType (6.0f)); }
            g.setColour (t.accent);
            g.strokePath (line, juce::PathStrokeType (1.6f));
        }
        g.setColour (t.bar);
        g.fillRect (0, 0, getWidth(), dividerHeight);
        g.setColour (t.textDim.withAlpha (0.7f));
        g.fillRoundedRectangle (area.toFloat().removeFromTop ((float) dividerHeight).withSizeKeepingCentre (36.0f, 2.0f), 1.0f);
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (e.y < dividerHeight ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
        roll.setHint (e.y < dividerHeight ? "Drag: height" : roll.desk.settings().lane < 0 ? "Drag: draw velocities   Shift: a straight line   On the head of a selected note: all selected ones" : "Drag: draw   Shift: a straight line   Alt: erase");
    }
    void mouseExit (const juce::MouseEvent&) override { roll.setHint ({}); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        roll.grabKeyboardFocus();
        sizing = e.y < dividerHeight ? roll.laneHeight : 0;
        if (sizing == 0) { roll.mouse.laneDown (inside (e), inner()); after(); }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (sizing > 0) { roll.setLaneHeight (sizing - (e.getScreenY() - e.getMouseDownScreenY())); return; }
        if (roll.mouse.isActive()) { roll.mouse.laneDrag (inside (e), inner()); after(); }
    }
    void mouseUp (const juce::MouseEvent&) override { if (sizing == 0) roll.mouse.laneUp(); sizing = 0; roll.setHint ({}); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { if (e.mods.isCommandDown() || e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY)) roll.wheel (e, w, { e.position.x, 0.0f }); }

private:
    double inner() const { return juce::jmax (1, getHeight() - dividerHeight - 2 * margin); }
    Pointer inside (const juce::MouseEvent& e) const { auto p = roll.pointer (e); p.y -= dividerHeight + margin; return p; }
    void after() { roll.setHint (roll.mouse.hint()); }
    PianoRoll& roll;
    int sizing = 0;
};

//==============================================================================
/** A scroll bar whose ends zoom. */
class PianoRoll::Bar : public juce::Component
{
public:
    Bar (PianoRoll& r, bool v) : roll (r), upright (v) { setTitle (v ? "Scroll up and down" : "Scroll in time"); }
    void paint (juce::Graphics& g) override
    {
        const auto& t = roll.look->theme;
        g.fillAll (t.bar);
        auto r = thumb();
        g.setColour (t.textDim.withAlpha (isMouseOverOrDragging() ? 0.75f : 0.45f));
        g.fillRoundedRectangle (r.reduced (2.5f), 3.5f);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); roll.setHint ({}); }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int side = endAt (e.position);
        setMouseCursor (side == 0 ? juce::MouseCursor::NormalCursor : upright ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::LeftRightResizeCursor);
        roll.setHint (side == 0 ? "Drag: scroll   Double-click: show everything" : "Drag: zoom");
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        end = endAt (e.position);
        if (! thumb().contains (e.position)) { const auto s = shown(); go (along (e.position) / length() * all() - (s.second - s.first) * 0.5, s.second - s.first); }
        held = shown();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const double by = along (e.position - e.mouseDownPosition) / length() * all();
        const double least = 1.0e-3 * all();
        if (end < 0)      go (juce::jmin (held.first + by, held.second - least), held.second - juce::jmin (held.first + by, held.second - least));
        else if (end > 0) go (held.first, juce::jmax (least, held.second + by - held.first));
        else              go (held.first + by, held.second - held.first);
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { roll.desk.zoomToFit(); roll.refresh(); }

private:
    double along (juce::Point<float> p) const { return upright ? p.y : p.x; }
    double length() const { return juce::jmax (1, upright ? getHeight() : getWidth()); }
    double all() const { return juce::jmax (1.0, upright ? (double) roll.desk.view.rows.size() : (double) roll.desk.clip.get().length * 1.25); }
    std::pair<double, double> shown() const
    {
        const auto& v = roll.desk.view;
        return upright ? std::pair (v.top, v.top + v.height / v.rowHeight) : std::pair (v.left, v.tick (v.width));
    }
    juce::Rectangle<float> thumb() const
    {
        const auto s = shown();
        const double a = juce::jlimit (0.0, 1.0, s.first / all()), b = juce::jlimit (0.0, 1.0, s.second / all());
        const auto size = (float) juce::jmax (22.0, (b - a) * length()), from = juce::jmin ((float) (a * length()), (float) length() - size);
        return upright ? juce::Rectangle<float> (0.0f, from, (float) getWidth(), size) : juce::Rectangle<float> (from, 0.0f, size, (float) getHeight());
    }
    int endAt (juce::Point<float> p) const
    {
        const auto t = thumb();
        const double a = upright ? t.getY() : t.getX(), b = upright ? t.getBottom() : t.getRight();
        return std::abs (along (p) - a) < 6.0 ? -1 : std::abs (along (p) - b) < 6.0 ? 1 : 0;
    }
    void go (double from, double size)
    {
        auto& v = roll.desk.view;
        if (upright) { if (end != 0) v.rowHeight = v.height / size; v.top = from; }
        else         { if (end != 0) v.ticksPerPixel = size / juce::jmax (1.0, v.width); v.left = from; }
        v.clamp (roll.desk.clip.get().length);
        roll.refresh();
    }
    PianoRoll& roll;
    const bool upright;
    int end = 0;
    std::pair<double, double> held;
};

//==============================================================================
class PianoRoll::Button : public juce::Button
{
public:
    Button (PianoRoll& r, const juce::String& title, Look::Icon i, bool opensMenu = false) : juce::Button (title), roll (r), icon (i), menu (opensMenu)
    {
        setTooltip (title);
        setTitle (title.upToFirstOccurrenceOf (" (", false, false));
        setWantsKeyboardFocus (false);                              // the keys stay with the notes
        setMouseClickGrabsKeyboardFocus (false);
    }
    void setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }
    void paintButton (juce::Graphics& g, bool over, bool isDown) override { roll.look->drawButton (g, getLocalBounds().toFloat(), { text, icon, getToggleState(), over, isDown, isEnabled(), menu }); }

private:
    PianoRoll& roll;
    Look::Icon icon;
    bool menu;
    juce::String text;
};

class PianoRoll::Toolbar : public juce::Component
{
public:
    explicit Toolbar (PianoRoll& r) : roll (r)
    {
        using I = Look::Icon;
        const char* names[] { "Pointer", "Draw", "Erase", "Split" };
        const I icons[] { I::pointer, I::pencil, I::eraser, I::knife };
        for (int i = 0; i < 4; ++i)
        {
            tools[(size_t) i] = &add (names[i], icons[i], 28, i == 0 ? 0 : 2);
            tools[(size_t) i]->onClick = [this, i] { roll.desk.set ([i] (Settings& s) { s.tool = (Tool) i; }); };
        }
        undo = &add ("Undo (Ctrl+Z)", I::undo, 28, 12);
        redo = &add ("Redo (Ctrl+Shift+Z)", I::redo, 28, 2);
        bin = &add ("Delete the selected notes (Del)", I::bin, 28, 2);
        undo->onClick = [this] { if (roll.undoLink.undo) roll.undoLink.undo(); };
        redo->onClick = [this] { if (roll.undoLink.redo) roll.undoLink.redo(); };
        bin->onClick = [this] { roll.desk.erase(); };
        snap = &add ("Snap to the grid", I::magnet, 28, 12);
        snap->onClick = [this] { roll.desk.set ([] (Settings& s) { s.grid.on = ! s.grid.on; }); };
        grid = &add ("Grid", I::none, 74, 2, true);
        grid->onClick = [this] { gridMenu(); };
        key = &add ("Key", I::none, 118, 6, true);
        key->onClick = [this] { keyMenu(); };
        rows = &add ("Rows", I::none, 82, 6, true);
        rows->onClick = [this] { rowsMenu(); };
        quantize = &add ("Quantize (Q)", I::none, 72, 12);
        quantize->setText ("Quantize");
        quantize->onClick = [this] { roll.desk.quantize(); };
        edit = &add ("Edit", I::none, 58, 2, true);
        edit->setText ("Edit");
        edit->onClick = [this] { roll.showMenu (roll.createMenu(), edit); };
        fit = &add ("Show everything (F)", I::fit, 28, 12);
        fit->onClick = [this] { roll.desk.zoomToFit(); roll.refresh(); };
        loop = &add ("Loop", I::loop, 28, 2);
        loop->onClick = [this] { roll.desk.set ([] (Settings& s) { s.loopOn = ! s.loopOn; }); };
        file = &add ("Drag to a track: the clip as a MIDI file", I::grip, 28, 2);
        file->addMouseListener (this, false);
        refresh();
    }

    void refresh()
    {
        const auto& s = roll.desk.settings();
        for (int i = 0; i < 4; ++i) tools[(size_t) i]->setToggleState ((int) s.tool == i, juce::dontSendNotification);
        snap->setToggleState (s.grid.on, juce::dontSendNotification);
        loop->setToggleState (s.loopOn, juce::dontSendNotification);
        grid->setText (gridName (s.grid.step) + (s.grid.swing > 0.0 ? "~" : ""));
        key->setText (s.key.scale == 0 ? juce::String ("Chromatic") : juce::String (noteNames[s.key.root]) + " " + scales()[(size_t) s.key.scale].name);
        const char* names[] { "All rows", "Used", "In key", "Named" };
        rows->setText (names[(int) s.rows]);
        const bool some = ! roll.desk.selection().empty();
        for (auto* b : { bin, quantize }) b->setEnabled (some);
        undo->setEnabled (roll.undoLink.canUndo && roll.undoLink.canUndo());
        redo->setEnabled (roll.undoLink.canRedo && roll.undoLink.canRedo());
    }

    void paint (juce::Graphics& g) override { g.fillAll (roll.look->theme.bar); }
    void resized() override
    {
        // when it gets narrow the least important ones go first; what they do is in the Edit menu or on a key
        std::vector<Button*> order { file, loop, quantize, rows, fit, key, bin };
        int needed = 8;
        for (const auto& i : items) needed += i.gap + i.width;
        std::set<Button*> hidden;
        for (auto* b : order)
        {
            if (needed <= getWidth()) break;
            hidden.insert (b);
            for (const auto& i : items) if (i.button.get() == b) needed -= i.gap + i.width;
        }
        int x = 4;
        for (auto& i : items)
        {
            i.button->setVisible (! hidden.contains (i.button.get()));
            if (hidden.contains (i.button.get())) continue;
            x += i.gap;
            i.button->setBounds (x, 4, i.width, getHeight() - 8);
            x += i.width;
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != file || dragging || e.getDistanceFromDragStart() < 6) return;
        dragging = true;
        const auto target = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("midi-editor").getChildFile ("Clip.mid");
        target.getParentDirectory().createDirectory();
        const auto data = writeMidi ({ roll.desk.clip.get(), roll.tempo(), roll.desk.settings().meter });
        if (target.replaceWithData (data.getData(), data.getSize()))
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ target.getFullPathName() }, false, file);
    }
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }

    void gridMenu()
    {
        const auto& s = roll.desk.settings();
        juce::PopupMenu m, swing, length;
        int i = 0;
        for (const auto& c : gridChoices())
        {
            if (i == 7 || i == 11) m.addSeparator();
            m.addItem (c.name, true, s.grid.step == c.step, [this, step = c.step] { roll.desk.set ([step] (Settings& o) { o.grid.step = step; }); });
            ++i;
        }
        for (int p : { 0, 15, 33, 50, 66, 100 }) swing.addItem (juce::String (p) + "%", true, juce::roundToInt (s.grid.swing * 100.0) == p, [this, p] { roll.desk.set ([p] (Settings& o) { o.grid.swing = p * 0.01; }); });
        length.addItem ("As the grid", true, s.brushLength == 0, [this] { roll.desk.set ([] (Settings& o) { o.brushLength = 0; }); });
        for (const auto& c : gridChoices()) length.addItem (c.name, true, s.brushLength == c.step, [this, step = c.step] { roll.desk.set ([step] (Settings& o) { o.brushLength = step; }); });
        m.addSeparator();
        m.addSubMenu ("Swing", swing);
        m.addSubMenu ("New notes", length);
        roll.showMenu (m, grid);
    }
    void keyMenu()
    {
        const auto& s = roll.desk.settings();
        juce::PopupMenu m, root;
        for (int i = 0; i < 12; ++i) root.addItem (noteNames[i], true, s.key.root == i, [this, i] { roll.desk.set ([i] (Settings& o) { o.key.root = i; if (o.key.scale == 0) o.key.scale = 1; }); });
        m.addSubMenu ("Root: " + juce::String (noteNames[s.key.root]), root);
        m.addSeparator();
        for (int i = 0; i < (int) scales().size(); ++i) m.addItem (scales()[(size_t) i].name, true, s.key.scale == i, [this, i] { roll.desk.set ([i] (Settings& o) { o.key.scale = i; }); });
        roll.showMenu (m, key);
    }
    void rowsMenu()
    {
        const auto& s = roll.desk.settings();
        juce::PopupMenu m;
        const char* names[] { "All rows", "Only used ones", "Only those in the key", "Only named ones" };
        for (int i = 0; i < 4; ++i) m.addItem (names[i], i != 3 || ! s.rowNames.empty(), (int) s.rows == i, [this, i] { roll.desk.set ([i] (Settings& o) { o.rows = (Rows) i; }); });
        roll.showMenu (m, rows);
    }

private:
    Button& add (const juce::String& title, Look::Icon i, int width, int gap, bool menu = false)
    {
        items.push_back ({ std::make_unique<Button> (roll, title, i, menu), width, gap });
        addAndMakeVisible (*items.back().button);
        return *items.back().button;
    }
    struct Item { std::unique_ptr<Button> button; int width, gap; };
    PianoRoll& roll;
    std::vector<Item> items;
    std::array<Button*, 4> tools {};
    Button *undo, *redo, *bin, *snap, *grid, *key, *rows, *quantize, *edit, *fit, *loop, *file;
    bool dragging = false;
};

//==============================================================================
PianoRoll::PianoRoll (Clip& c)
    : desk (c), mouse (desk), menuLook (std::make_unique<MenuLook>()), notes (std::make_unique<Notes> (*this)), overlay (std::make_unique<Overlay> (*this)),
      keys (std::make_unique<Keys> (*this)), ruler (std::make_unique<Ruler> (*this)), lane (std::make_unique<Lane> (*this)),
      across (std::make_unique<Bar> (*this, false)), down (std::make_unique<Bar> (*this, true)), toolbar (std::make_unique<Toolbar> (*this))
{
    setWantsKeyboardFocus (true);
    setTitle ("MIDI editor");
    setOpaque (true);
    for (juce::Component* child : std::initializer_list<juce::Component*> { notes.get(), overlay.get(), keys.get(), ruler.get(), lane.get(), across.get(), down.get(), toolbar.get() })
        addAndMakeVisible (child);
    menuLook->use (look->theme);
    clipChanged = c.changed().connect ([this] { refresh(); });
    deskChanged = desk.changed.connect ([this] { refresh(); });
}

PianoRoll::~PianoRoll() { mouse.cancel(); }

void PianoRoll::setTheme (const Theme& t)
{
    look->theme = t;
    menuLook->use (t);
    sendLookAndFeelChange();
    refresh();
    repaint();
}

void PianoRoll::setLook (std::unique_ptr<Look> l)
{
    jassert (l != nullptr);
    l->theme = look->theme;
    look = std::move (l);
    refresh();
    repaint();
}

void PianoRoll::setUndo (edit::History& h)
{
    historyChanged = h.changed.connect ([this] { refreshButtons(); });
    setUndo (UndoLink { [&h] { h.undo(); }, [&h] { h.redo(); }, [&h] { return h.canUndo(); }, [&h] { return h.canRedo(); } });
}

void PianoRoll::refreshButtons() { toolbar->refresh(); }

void PianoRoll::refresh()
{
    refreshButtons();
    for (juce::Component* child : std::initializer_list<juce::Component*> { notes.get(), keys.get(), ruler.get(), lane.get(), across.get(), down.get() }) child->repaint();
    overlay->moveTo (playhead);
    repaint (footer());
}

void PianoRoll::setPlayhead (double tick, bool playing)
{
    playhead = playing ? tick : -1.0;
    auto& v = desk.view;
    if (playing && follow && ! mouse.isActive())
        if (const double x = v.x (tick); x < 0.0 || x > v.width * 0.95)      // turns the page
        {
            const double was = v.left;
            v.left = tick - v.width * 0.05 * v.ticksPerPixel;
            v.clamp (desk.clip.get().length);
            if (! juce::approximatelyEqual (was, v.left)) refresh();
        }
    overlay->moveTo (playhead);
}

void PianoRoll::setHeldKeys (const std::set<int>& k) { if (k != held) { held = k; keys->repaint(); } }
void PianoRoll::setGhosts (std::vector<Content> g) { ghosts = std::move (g); notes->repaint(); }
void PianoRoll::setToolbarVisible (bool b) { toolbar->setVisible (b); resized(); }

void PianoRoll::setLaneHeight (int h)
{
    laneHeight = juce::jlimit (0, juce::jmax (0, getHeight() / 2), h < 24 ? 0 : h);
    laneHeight = juce::jmax (laneHeight, dividerHeight);    // closed: only the edge to pull it up again
    resized();
}

void PianoRoll::hoverKey (int pitch) { keys->repaintHover (pitch); }
void PianoRoll::setHint (const juce::String& h) { if (h != hint) { hint = h; repaint (footer()); } }

juce::Rectangle<int> PianoRoll::footer() const { return getLocalBounds().removeFromBottom (footerHeight); }
juce::Rectangle<int> PianoRoll::getNoteArea() const { return notes->getBounds(); }

void PianoRoll::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom (footerHeight);
    if (toolbar->isVisible()) toolbar->setBounds (r.removeFromTop (toolbarHeight));
    down->setBounds (r.removeFromRight (barSize).withTrimmedTop (rulerHeight).withTrimmedBottom (barSize + laneHeight));
    across->setBounds (r.removeFromBottom (barSize).withTrimmedLeft (keysWidth));
    lane->setBounds (r.removeFromBottom (laneHeight).withTrimmedLeft (keysWidth));
    ruler->setBounds (r.removeFromTop (rulerHeight).withTrimmedLeft (keysWidth));
    keys->setBounds (r.removeFromLeft (keysWidth));
    notes->setBounds (r);
    overlay->setBounds (r);
    auto& v = desk.view;
    const double middle = v.row (v.height * 0.5);
    v.width = juce::jmax (1, r.getWidth());
    v.height = juce::jmax (1, r.getHeight());
    v.top = middle - v.height * 0.5 / v.rowHeight;
    v.clamp (desk.clip.get().length);
    if (! fitted && r.getWidth() > 50 && r.getHeight() > 50) { fitted = true; desk.zoomToFit(); }
    refresh();
}

void PianoRoll::paint (juce::Graphics& g)
{
    const auto& t = look->theme;
    g.fillAll (t.bar);
    // left of the ruler: the beat; left of the lane: what it shows
    const auto corner = juce::Rectangle<int> (0, ruler->getY(), keysWidth, rulerHeight);
    g.setColour (t.ruler);
    g.fillRect (corner);
    g.setColour (t.textDim);
    g.setFont (t.makeFont (11.0f, true));
    g.drawText (juce::String (desk.settings().meter.beats) + "/" + juce::String (desk.settings().meter.unit), corner, juce::Justification::centred, false);
    if (laneHeight > 30)
    {
        const auto box = juce::Rectangle<int> (0, lane->getY(), keysWidth, laneHeight);
        g.setColour (t.text);
        g.drawFittedText (laneName (desk.settings().lane), box.withTrimmedTop (dividerHeight + 4).removeFromTop (18).reduced (5, 0), juce::Justification::centredLeft, 1);
        g.setColour (t.textDim);
        g.setFont (t.makeFont (9.5f));
        g.drawText ("click to change", box.withTrimmedTop (dividerHeight + 21).removeFromTop (12).reduced (5, 0), juce::Justification::centredLeft, true);
    }
    auto f = footer().reduced (8, 0);
    g.setFont (t.makeFont (11.5f));
    g.setColour (t.text);
    g.drawText (juce::String::fromUTF8 (desk.describe().c_str()), f.removeFromRight (190), juce::Justification::centredRight, true);
    g.setColour (t.textDim);
    g.drawText (hint, f, juce::Justification::centredLeft, true);
}

void PianoRoll::drawGhosts (juce::Graphics& g)
{
    const auto& v = desk.view;
    for (const auto& c : ghosts)
        for (const auto& n : c.notes)
            if (const int row = v.rowOf (n.pitch); row >= 0)
            {
                const juce::Rectangle<float> r ((float) v.x ((double) n.start), (float) v.y (row), juce::jmax (2.0f, (float) ((double) n.length / v.ticksPerPixel)), (float) v.rowHeight - 1.0f);
                if (r.intersects (g.getClipBounds().toFloat())) look->drawGhost (g, r);
            }
}

juce::String PianoRoll::labelFor (int pitch) const
{
    const auto& names = desk.settings().rowNames;
    const auto it = names.find (pitch);
    return juce::String::fromUTF8 ((it != names.end() ? it->second : pitchName (pitch)).c_str());
}

Pointer PianoRoll::pointer (const juce::MouseEvent& e) const
{
    return { e.position.x, e.position.y, e.mods.isCommandDown(), e.mods.isShiftDown(), e.mods.isAltDown(), e.mods.isRightButtonDown(), e.getNumberOfClicks() };
}

void PianoRoll::wheel (const juce::MouseEvent& e, const juce::MouseWheelDetails& w, juce::Point<float> at)
{
    auto& v = desk.view;
    const auto length = desk.clip.get().length;
    const double most = std::abs (w.deltaY) >= std::abs (w.deltaX) ? w.deltaY : w.deltaX;
    if (e.mods.isCommandDown() && (e.mods.isShiftDown() || e.mods.isAltDown())) v.zoomRows (std::exp (-most * 1.2), at.y, length);
    else if (e.mods.isCommandDown()) v.zoomTime (std::exp (-most * 1.2), at.x, length);
    else
    {
        const double dx = e.mods.isShiftDown() ? most : w.deltaX, dy = e.mods.isShiftDown() ? 0.0 : w.deltaY;
        v.left -= dx * 0.6 * v.width * v.ticksPerPixel;
        v.top -= dy * 10.0;
        v.clamp (length);
    }
    refresh();
}

//==============================================================================
void PianoRoll::showMenu (juce::PopupMenu m, juce::Component* target)
{
    m.setLookAndFeel (menuLook.get());
    auto o = juce::PopupMenu::Options().withParentComponent (getTopLevelComponent());
    o = target != nullptr ? o.withTargetComponent (target) : o.withMousePosition();
    m.showMenuAsync (o);
}

juce::PopupMenu PianoRoll::createMenu()
{
    juce::PopupMenu m, more;
    const bool some = ! desk.selection().empty(), key = desk.settings().key.scale > 0;
    const auto add = [] (juce::PopupMenu& to, const char* name, const char* keyName, bool on, std::function<void()> f)
    {
        juce::PopupMenu::Item i (name);
        i.shortcutKeyDescription = keyName;
        i.itemID = to.getNumItems() + 1000;
        i.isEnabled = on;
        i.action = std::move (f);
        to.addItem (std::move (i));
    };
    add (m, "Cut", "Ctrl+X", some, [this] { desk.cut(); });
    add (m, "Copy", "Ctrl+C", some, [this] { desk.copy(); });
    add (m, "Paste at the cursor", "Ctrl+V", Session::canPaste(), [this] { desk.paste(); });
    add (m, "Duplicate", "Ctrl+D", some, [this] { desk.duplicate(); });
    add (m, "Delete", "Del", some, [this] { desk.erase(); });
    add (m, "Select all", "Ctrl+A", true, [this] { desk.selectAll(); });
    m.addSeparator();
    add (m, "Quantize", "Q", some, [this] { desk.quantize(); });
    add (m, "Quantize by half", "Shift+Q", some, [this] { desk.quantize (0.5); });
    add (m, "Quantize starts and ends", "", some, [this] { desk.quantize (1.0, true); });
    add (m, "Humanize", "H", some, [this] { desk.humanize(); });
    add (m, "Legato", "L", some, [this] { desk.legato(); });
    m.addSeparator();
    add (m, "Split at the cursor", "S", some, [this] { desk.splitAt (desk.cursor()); });
    add (m, "Join", "J", some, [this] { desk.join(); });
    add (m, "Mute", "M", some, [this] { desk.toggleMute(); });
    add (more, "Reverse", "R", some, [this] { desk.reverse(); });
    add (more, "Turn upside down", "I", some, [this] { desk.invert(); });
    add (more, "Double speed", "", some, [this] { desk.stretch (0.5); });
    add (more, "Half speed", "", some, [this] { desk.stretch (2.0); });
    add (more, "Octave up", "Shift+Up", some, [this] { desk.nudge (0, 12); });
    add (more, "Octave down", "Shift+Down", some, [this] { desk.nudge (0, -12); });
    add (more, "Fit to the key", "K", some && key, [this] { desk.fitToKey(); });
    m.addSubMenu ("Transform", more);
    m.addSeparator();
    add (m, "Zoom to the selection", "Z", some, [this] { desk.zoomToFit (true); refresh(); });
    add (m, "Show everything", "F", true, [this] { desk.zoomToFit(); refresh(); });
    return m;
}

juce::PopupMenu PianoRoll::createLaneMenu()
{
    std::set<int> choices { -1, 1, 7, 10, 11, 64, 74, pitchBend, channelPressure }, used;
    for (const auto& p : desk.clip.get().points) { used.insert (p.controller); choices.insert (p.controller); }
    juce::PopupMenu m, others;
    for (int c : choices)
        m.addItem (laneName (c) + (used.contains (c) ? " *" : ""), true, desk.settings().lane == c, [this, c] { desk.set ([c] (Settings& s) { s.lane = c; }); repaint(); });
    for (int c = 0; c < 128; ++c) others.addItem ("CC " + juce::String (c), true, desk.settings().lane == c, [this, c] { desk.set ([c] (Settings& s) { s.lane = c; }); repaint(); });
    m.addSeparator();
    m.addSubMenu ("Others", others);
    return m;
}

void PianoRoll::mouseDown (const juce::MouseEvent& e)
{
    if (e.x < keysWidth && e.y >= lane->getY() + dividerHeight && e.y < lane->getBottom()) showMenu (createLaneMenu(), nullptr);
}

bool PianoRoll::keyPressed (const juce::KeyPress& k)
{
    using K = juce::KeyPress;
    const auto mods = k.getModifiers();
    const bool command = mods.isCommandDown(), shift = mods.isShiftDown(), alt = mods.isAltDown();
    const int code = k.getKeyCode();
    const auto letter = (char) (code > 0 && code < 128 ? std::toupper (code) : 0);

    if (code == K::escapeKey)
    {
        if (mouse.isActive()) { mouse.cancel(); return true; }
        if (desk.settings().tool != Tool::pointer) { desk.set ([] (Settings& s) { s.tool = Tool::pointer; }); return true; }
        if (desk.selection().empty()) return false;
        desk.select ({});
        return true;
    }
    if (mouse.isActive()) return true;                              // nothing else in the middle of a drag
    if (code == K::spaceKey) { if (! onPlay) return false; onPlay(); return true; }
    if (code == K::deleteKey || code == K::backspaceKey) { desk.erase(); return true; }

    if (command)
    {
        const auto call = [] (const std::function<void()>& f) { if (! f) return false; f(); return true; };
        switch (letter)
        {
            case 'Z': return call (shift ? undoLink.redo : undoLink.undo);
            case 'Y': return call (undoLink.redo);
            case 'A': desk.selectAll(); return true;
            case 'C': desk.copy(); return true;
            case 'X': desk.cut(); return true;
            case 'V': desk.paste(); return true;
            case 'D': desk.duplicate(); return true;
            default: break;
        }
    }
    const bool some = ! desk.selection().empty();
    const int across1 = code == K::leftKey ? -1 : code == K::rightKey ? 1 : 0, up = code == K::upKey ? 1 : code == K::downKey ? -1 : 0;
    if (across1 != 0 && some)
    {
        const auto& s = desk.settings();
        const int steps = shift ? (int) std::max<Tick> (1, s.meter.bar() / std::max<Tick> (1, s.grid.on ? s.grid.step : ppq / 32)) : 1;
        if (alt) desk.nudgeLength (across1 * steps); else desk.nudge (across1 * steps, 0);
        return true;
    }
    if (up != 0 && some)
    {
        if (alt) desk.addVelocity (up * (shift ? 10 : 1));
        else if (command && desk.settings().key.scale > 0) desk.nudgeInKey (up);
        else desk.nudge (0, up * (shift ? 12 : 1));
        return true;
    }
    if (command || alt) return false;
    switch (letter)
    {
        case 'Q': desk.quantize (shift ? 0.5 : 1.0); return true;
        case 'H': desk.humanize(); return true;
        case 'L': desk.legato(); return true;
        case 'S': desk.splitAt (desk.cursor()); return true;
        case 'J': desk.join(); return true;
        case 'M': desk.toggleMute(); return true;
        case 'R': desk.reverse(); return true;
        case 'I': desk.invert(); return true;
        case 'K': if (desk.settings().key.scale > 0) desk.fitToKey(); return true;
        case 'Z': if (some) desk.zoomToFit (true); refresh(); return true;
        case 'F': desk.zoomToFit(); refresh(); return true;
        case 'G': desk.set ([] (Settings& s) { s.grid.on = ! s.grid.on; }); return true;
        case '1': case '2': case '3': case '4':
            desk.set ([letter] (Settings& s) { s.tool = (Tool) (letter - '1'); });
            return true;
        default: return false;
    }
}

//==============================================================================
bool PianoRoll::importMidi (juce::InputStream& in, Tick at, const juce::String& name)
{
    auto song = readMidi (in);
    if (! song || (song->content.notes.empty() && song->content.points.empty())) { setHint ("There is no music in that file"); return false; }
    Ids made;
    desk.clip.edit (("Import " + name).toStdString(), [&] (Content& c)
    {
        Id last = 0;
        for (const auto& n : c.notes) last = std::max (last, n.id);
        for (auto n : song->content.notes) { n.id = ++last; n.start += at; made.insert (n.id); c.notes.push_back (n); }
        for (auto p : song->content.points) { p.id = 0; p.at += at; c.points.push_back (p); }
        c.length = std::max (c.length, at + song->content.length);
        edits::clearOverlaps (c, made);
    });
    desk.select (std::move (made));
    desk.zoomToFit();
    refresh();
    return true;
}

bool PianoRoll::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files) if (juce::File (f).hasFileExtension ("mid;midi;smf")) return true;
    return false;
}

void PianoRoll::filesDropped (const juce::StringArray& files, int x, int)
{
    const auto bar = desk.settings().meter.bar();
    Tick at = std::max<Tick> (0, (Tick) desk.view.tick (x - notes->getX())) / bar * bar;
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("mid;midi;smf"))
        {
            juce::FileInputStream in { juce::File (f) };
            if (in.openedOk()) importMidi (in, at, juce::File (f).getFileNameWithoutExtension());
        }
}

} // namespace med
