#pragma once
#include "Session.h"

namespace med
{

/** A mouse event, in the coordinates of the Viewport (or of the lane below, from its top left). */
struct Pointer
{
    double x = 0.0, y = 0.0;
    bool command = false, shift = false, alt = false;   // command: Cmd on a Mac, Ctrl elsewhere
    bool right = false;
    int clicks = 1;
};

enum class Cursor { normal, move, start, end, pencil, eraser, knife, level };

/** What the mouse does to the notes. It is REAPER's map:
      empty space   click adds a note, drag selects, Shift-drag paints a run, Alt-drag erases
      a note        click selects, Cmd/Ctrl-click adds to the selection, drag moves, the edges change the length,
                    Shift-drag up or down changes the velocity, Cmd/Ctrl+Shift-drag drags a copy, double-click deletes
      Cmd/Ctrl      while placing, moving or resizing: off the grid
      right drag    selects, also when it begins on a note
    A gesture is one step of undo, and cancel() (Esc) takes it back. */
class Gestures
{
public:
    explicit Gestures (Session& s) : session (s) {}

    void down (const Pointer&);
    void drag (const Pointer&);
    void up (const Pointer&);
    void cancel();
    bool isActive() const noexcept { return mode != Mode::none; }
    /** A right click that didn't become a drag: the window opens its menu. */
    bool wantsMenu() const noexcept { return menu; }

    Cursor cursorAt (const Pointer&) const;
    const Note* noteAt (double x, double y) const;
    struct Box { double from, to, top, bottom; };       // ticks and rows
    std::optional<Box> marquee() const;
    /** What is going on, for a line of help. */
    const std::string& hint() const noexcept { return words; }

    // the lane below: velocities or a controller, in a box of `height`
    void laneDown (const Pointer&, double height);
    void laneDrag (const Pointer&, double height);
    void laneUp();

private:
    enum class Mode { none, press, marquee, move, copy, start, end, velocity, paint, draw, erase, laneFree, laneMove, laneLine };
    enum class Edge { none, start, end };
    Edge edgeAt (const Note&, double x) const;
    Tick snapped (double x, bool free) const;
    void select (const Note&, bool keep);
    void addNote (Content&, Tick start, Tick length, int pitch);
    void eraseAlong (const Pointer&);
    void moveBy (const Pointer&);
    void sound (int pitch, int velocity, int channel);
    void freehand (const Pointer&, double height);
    int laneValue (double y, double height) const;
    void finish (const std::string& name);

    Session& session;
    Mode mode = Mode::none;
    Pointer first, last;
    double firstTick = 0.0, firstRow = 0.0;
    std::optional<Note> pressed;                        // as it was
    Ids grabbed, before, painted, erased;
    std::optional<Box> box;
    std::map<Tick, int> drawnValues;                    // freehand in the lane
    Id made = 0;                                        // by the last click
    int sounding = -1, soundingChannel = 0;
    bool moved = false, menu = false;
    std::string words;
};

} // namespace med
