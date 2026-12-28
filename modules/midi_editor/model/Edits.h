#pragma once
#include "Clip.h"
#include <array>

/** What can be done to notes. Plain functions on a Content: use them inside Clip::edit(). `ids` says which notes. */
namespace med
{

/** Where notes snap to. */
struct Grid
{
    Tick step = ppq / 4;
    double swing = 0.0;                                 // 0..1: every second line comes late, at 1 by half a step
    bool on = true;

    Tick line (Tick index) const noexcept { return index * step + ((index & 1) != 0 ? (Tick) std::llround (swing * (double) step * 0.5) : 0); }
    /** The line at or before `t`, and its number. */
    Tick floorIndex (Tick t) const noexcept;
    Tick floor (Tick t) const noexcept { return on ? line (floorIndex (t)) : t; }
    Tick snap (Tick t) const noexcept;
};

struct Meter
{
    int beats = 4, unit = 4;
    Tick beat() const noexcept { return ppq * 4 / unit; }
    Tick bar() const noexcept { return beat() * beats; }
};

/** Twelve bits, bit 0 is the root. */
struct Scale
{
    const char* name;
    unsigned mask;
};
const std::vector<Scale>& scales();                     // the first one is Chromatic: everything fits

struct Key
{
    int root = 0, scale = 0;                            // 0 = C; index into scales()
    bool contains (int pitch) const noexcept;
    bool isRoot (int pitch) const noexcept { return (pitch + 120 - root) % 12 == 0; }
    /** The nearest pitch that fits, the lower one if two are as near. */
    int nearest (int pitch) const noexcept;
    /** So many scale steps up or down. A pitch that doesn't fit goes to the nearest that does first. */
    int step (int pitch, int steps) const noexcept;
};

std::string pitchName (int pitch);                      // 60 = C4

namespace edits
{
/** All notes keep their distances: the group stops as a whole at the edges. */
void move (Content&, const Ids&, Tick ticks, int semitones);
void moveInKey (Content&, const Ids&, int steps, const Key&);
void fitToKey (Content&, const Ids&, const Key&);
/** By moving the end or the start. No note gets shorter than `shortest`. */
void resizeEnds (Content&, const Ids&, Tick by, Tick shortest = ppq / 32);
void resizeStarts (Content&, const Ids&, Tick by, Tick shortest = ppq / 32);
void setVelocity (Content&, const Ids&, int velocity);
void addVelocity (Content&, const Ids&, int by);
void erase (Content&, const Ids&);
void toggleMute (Content&, const Ids&);
/** `strength` 0..1 of the way to the grid. With `ends` the ends go to it, too. */
void quantize (Content&, const Ids&, Grid, double strength = 1.0, bool ends = false);
/** Random shifts of up to so much. The same seed gives the same result. */
void humanize (Content&, const Ids&, Tick time, int velocity, unsigned seed);
/** Every note lasts until the next one (chords stay together). */
void legato (Content&, const Ids&);
void split (Content&, const Ids&, Tick at);
/** Touching or overlapping notes of one pitch become one. */
void join (Content&, const Ids&);
void reverse (Content&, const Ids&);
void invert (Content&, const Ids&);
/** Time times `factor`, from the first note on. */
void stretch (Content&, const Ids&, double factor);
/** Notes in `keep` win over others of the same pitch and channel: those are cut or go. Overlaps between others stay as they are. */
void clearOverlaps (Content&, const Ids& keep);
/** Copies, placed `by` later. Gives their ids. */
Ids duplicate (Content&, const Ids&, Tick by, Id& lastId);

/** A controller's course from (a, from) to (b, to), one point every `step`, in place of what was there. */
void drawPoints (Content&, int controller, Tick a, int from, Tick b, int to, Tick step);
void erasePoints (Content&, int controller, Tick a, Tick b);
int valueAt (const Content&, int controller, Tick);
}

/** First start and last end. */
std::optional<std::pair<Tick, Tick>> extent (const Content&, const Ids&);
/** The name of a chord, from its pitches: "Am7", "C/E". Empty if it is none we know. */
std::string chordName (std::vector<int> pitches);

} // namespace med
