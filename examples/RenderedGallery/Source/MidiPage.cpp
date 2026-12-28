// The MIDI editor behind glass, in every theme. Included by Editor.cpp.

namespace
{
class MidiPage : public RackPage
{
public:
    MidiPage (GalleryProcessor& p, rui::Kit& k) : RackPage (p, k), roll (p.clip)
    {
        add<rui::Panel> ({ 0, 0, 1080, 636 }, k, "panel_black").setScrews (false);
        auto& window = add<rui::GlassDisplay> ({ 10, 4, 1060, 498 }, k, "display_panel");
        window.setReflection (0.35f);
        window.addAndMakeVisible (roll);
        roll.setBounds (window.getWindow());
        roll.tempo = [this] { return proc.tempo.load(); };
        roll.onPlay = [this] { togglePlay(); };
        roll.onSeek = [this] (med::Tick t) { proc.seekTo = (double) t; };
        roll.setUndo (med::PianoRoll::UndoLink { [this] { proc.undoLastStep(); }, [this] { proc.redoLastStep(); }, [this] { return proc.undoManager.canUndo(); }, [this] { return proc.undoManager.canRedo(); } });
        auto& s = roll.session();
        s.audition = [this] (int pitch, int velocity, int channel) { proc.audition (pitch, velocity, channel); };
        if (! proc.uiState.hasProperty ("loopEnd")) { proc.uiState.setProperty ("loopOn", true, nullptr); proc.uiState.setProperty ("loopEnd", (juce::int64) p.clip.get().length, nullptr); }
        s.set ([this] (med::Settings& o)
        {
            o.key = { 9, 2 };
            o.loopOn = proc.uiState["loopOn"];
            o.loopStart = (juce::int64) proc.uiState["loopStart"];
            o.loopEnd = (juce::int64) proc.uiState["loopEnd"];
            o.lane = proc.uiState.getProperty ("lane", -1);
        });
        deskChanged = s.changed.connect ([this] { keep(); });
        keep();

        for (const auto& t : med::Theme::presets())
        {
            auto* b = themes.add (new st::PillButton (t.name));
            b->setClickingTogglesState (false);
            b->onClick = [this, name = t.name] { proc.uiState.setProperty ("midiTheme", name, nullptr); useTheme(); };
            addAndMakeVisible (b);
            b->setBounds (440 + (themes.size() - 1) * 84, 552, 80, 26);
        }
        label ("Theme", { 648, 594 });

        knob ("knob_halo", "drive", { 76, 556 }, 108, "Drive");
        knob ("knob_halo", "tone", { 186, 556 }, 108, "Tone");
        knob ("knob_crystal", "glow", { 296, 556 }, 108, "Glow");
        play = &button ("button_metal", {}, { 392, 556 }, 72, "Play");
        play->onClick = [this] { togglePlay(); };
        play->setTint (juce::Colour (0xff2dff62));
        for (int i = 0; i < 2; ++i) vu[(size_t) i] = &add<rui::VuMeter> ({ 872 + i * 98, 520, 96, 65 }, k);
        label ("Out", { 969, 606 });
        addAndMakeVisible (printing);
        useTheme();
    }

    void advance (const Live& live) override
    {
        RackPage::advance (live);
        const bool on = proc.running;
        play->setToggleState (on, juce::dontSendNotification);
        roll.setPlayhead (proc.position, on);
        std::set<int> held;
        if (on)
        {
            const auto now = (med::Tick) proc.position.load();
            for (const auto& n : proc.clip.get().notes) { if (n.start > now) break; if (n.end() > now && ! n.muted) held.insert (n.pitch); }
        }
        roll.setHeldKeys (held);
        roll.refreshUndo();
        for (size_t i = 0; i < 2; ++i) { vu[i]->setLevel (live.vuDb[i]); vu[i]->advance (live.dt); if (std::abs (shownGlow - live.glow) > 0.004f) vu[i]->setLamp (juce::Colour (0xffffb050), live.glow); }
        shownGlow = live.glow;
        if (live.tint != tint) { tint = live.tint; if (proc.uiState["midiTheme"].toString().isEmpty() || proc.uiState["midiTheme"].toString() == "Graphite") useTheme(); }
    }

private:
    void togglePlay()
    {
        if (! proc.playing) proc.seekTo = (double) roll.session().cursor();
        proc.playing = ! proc.playing;
    }
    void keep()
    {
        const auto& o = roll.session().settings();
        proc.loopOn = o.loopOn; proc.loopStart = (double) o.loopStart; proc.loopEnd = (double) o.loopEnd;
        proc.uiState.setProperty ("loopOn", o.loopOn, nullptr);
        proc.uiState.setProperty ("loopStart", (juce::int64) o.loopStart, nullptr);
        proc.uiState.setProperty ("loopEnd", (juce::int64) o.loopEnd, nullptr);
        proc.uiState.setProperty ("lane", o.lane, nullptr);
    }
    void useTheme()
    {
        auto t = med::Theme::preset (proc.uiState["midiTheme"].toString());
        for (auto* b : themes) b->setToggleState (b->getButtonText() == t.name, juce::dontSendNotification);
        if (t.name == "Graphite") t = t.withAccent (tint);          // follows the "Colour" parameter
        t.font = [] (float h, bool bold) { return st::fonts::make (h, bold ? st::fonts::Weight::semibold : st::fonts::Weight::medium); };
        roll.setTheme (t);
    }

    med::PianoRoll roll;
    juce::OwnedArray<st::PillButton> themes;
    rui::Button* play = nullptr;
    std::array<rui::VuMeter*, 2> vu {};
    juce::Colour tint { 0xff25b8ff };
    float shownGlow = -1.0f;
    edit::Connection deskChanged;
    Printing printing { *this };
};
}

std::unique_ptr<Page> makeMidiPage (GalleryProcessor& p, rui::Kit& k) { return std::make_unique<MidiPage> (p, k); }
