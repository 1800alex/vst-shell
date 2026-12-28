#pragma once

namespace med
{

/** The whole editor: tool bar, ruler, keys, notes, a lane for velocity or a controller, and a line of help. Any size from
    about 480 x 220. It draws what the Session holds and gives the mouse to its Gestures; the clip outlives it. */
class PianoRoll : public juce::Component,
                  public juce::FileDragAndDropTarget
{
public:
    explicit PianoRoll (Clip&);
    ~PianoRoll() override;

    Session& session() noexcept { return desk; }
    Gestures& gestures() noexcept { return mouse; }

    void setTheme (const Theme&);
    const Theme& getTheme() const noexcept { return look->theme; }
    /** Another way to draw. It gets the present theme. */
    void setLook (std::unique_ptr<Look>);

    /** Undo and redo for the buttons and keys. */
    struct UndoLink { std::function<void()> undo, redo; std::function<bool()> canUndo, canRedo; };
    void setUndo (UndoLink l) { undoLink = std::move (l); refreshButtons(); }
    void setUndo (edit::History&);
    /** When the history can change without the clip (a plug-in's own list): looks again whether there is something to undo. */
    void refreshUndo() { refreshButtons(); }

    /** Called by the space bar. Without it the key goes to the host. */
    std::function<void()> onPlay;
    /** The user has clicked in the ruler: a player should go there. */
    std::function<void (Tick)> onSeek;
    /** A button goes down in the note area, on a note or on none. True: it is yours, and the editor does nothing until the button
        is up. For what only your app knows, such as Alt-click for the next tag. */
    std::function<bool (const juce::MouseEvent&, const Note*)> onNotePress;
    /** Tempo for exported files. */
    std::function<double()> tempo = [] { return 120.0; };

    /** Once per display frame while playing. */
    void setPlayhead (double tick, bool playing);
    void setFollow (bool b) { follow = b; }
    /** Keys shown as held: what comes in or sounds. */
    void setHeldKeys (const std::set<int>&);
    /** Other clips behind this one, to play along with. */
    void setGhosts (std::vector<Content>);
    void setToolbarVisible (bool);
    void setLaneHeight (int);

    bool importMidi (juce::InputStream&, Tick at, const juce::String& name);
    /** The commands of the menu, by name; the tests press every one. */
    juce::PopupMenu createMenu();
    juce::PopupMenu createLaneMenu();

    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

    /** The note area in this component's coordinates. */
    juce::Rectangle<int> getNoteArea() const;

private:
    class Notes;
    class Overlay;
    class Keys;
    class Ruler;
    class Lane;
    class Bar;
    class Button;
    class Toolbar;
    struct MenuLook;

    void wheel (const juce::MouseEvent&, const juce::MouseWheelDetails&, juce::Point<float> inNotes);
    void refresh();
    void refreshButtons();
    void hoverKey (int pitch);
    void setHint (const juce::String&);
    Pointer pointer (const juce::MouseEvent&) const;
    void drawGhosts (juce::Graphics&);
    juce::String labelFor (int pitch) const;
    juce::Rectangle<int> footer() const;
    void showMenu (juce::PopupMenu, juce::Component* target);

    Session desk;
    Gestures mouse;
    UndoLink undoLink;                                  // (all of these before the parts below, which read them from the start)
    std::set<int> held;
    std::vector<Content> ghosts;
    juce::String hint;
    double playhead = -1.0;
    int laneHeight = 84;
    bool follow = true, fitted = false;
    std::unique_ptr<Look> look = std::make_unique<Look>();
    std::unique_ptr<MenuLook> menuLook;
    std::unique_ptr<Notes> notes;
    std::unique_ptr<Overlay> overlay;
    std::unique_ptr<Keys> keys;
    std::unique_ptr<Ruler> ruler;
    std::unique_ptr<Lane> lane;
    std::unique_ptr<Bar> across, down;
    std::unique_ptr<Toolbar> toolbar;
    edit::Connection clipChanged, deskChanged, historyChanged;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRoll)
};

} // namespace med
