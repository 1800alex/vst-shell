#pragma once
#include "Edits.h"
#include <map>

namespace med
{

/** Which part of the clip is seen, in pixels from the top left of the note area. */
struct Viewport
{
    double left = 0.0, ticksPerPixel = 4.0;             // tick at x = 0
    double top = 40.0, rowHeight = 16.0;                // row at y = 0
    double width = 800.0, height = 400.0;
    std::vector<int> rows;                              // the pitch of each row, from the top

    double x (double tick) const noexcept { return (tick - left) / ticksPerPixel; }
    double tick (double px) const noexcept { return left + px * ticksPerPixel; }
    double y (int row) const noexcept { return ((double) row - top) * rowHeight; }
    double row (double py) const noexcept { return top + py / rowHeight; }
    /** The row of a pitch, -1 if it is folded away. */
    int rowOf (int pitch) const noexcept;
    /** The pitch under y: beyond the ends it is that of the first or last row. */
    int pitchAt (double py) const noexcept;

    void clamp (Tick length);
    void zoomTime (double factor, double atX, Tick length);
    void zoomRows (double factor, double atY, Tick length);
};

enum class Tool { pointer, draw, erase, split };
/** Which rows there are: every pitch, those with notes, those of the key, or those that have a name (drums). */
enum class Rows { all, used, inKey, named };

struct Settings
{
    Grid grid;
    Meter meter;
    Key key;
    Rows rows = Rows::all;
    Tool tool = Tool::pointer;
    Tick brushLength = 0;                               // of new notes; 0 = one grid step
    int brushVelocity = 100, channel = 0;
    int lane = -1;                                      // under the notes: -1 velocity, else a controller
    std::map<int, std::string> rowNames;                // instead of C3...: "Kick"
    bool loopOn = false;
    Tick loopStart = 0, loopEnd = 4 * ppq;
};

/** One editor's working state on a clip: selection, tools, view, and every command. The window only draws it, and tests
    drive it without one. Message thread. */
class Session
{
public:
    explicit Session (Clip&);

    Clip& clip;
    Viewport view;
    /** Selection, settings or view are different. (Notes: clip.changed().) */
    edit::Signal changed;
    /** Plays a note while one clicks or drags; velocity 0 ends it. */
    std::function<void (int pitch, int velocity, int channel)> audition;

    const Settings& settings() const noexcept { return options; }
    template <typename F> void set (F&& f) { f (options); updateRows(); changed(); }

    const Ids& selection() const noexcept { return selected; }
    void select (Ids);
    void selectAll();
    bool isSelected (Id id) const noexcept { return selected.contains (id); }

    /** Where paste goes and playing starts. */
    Tick cursor() const noexcept { return cursorAt; }
    void setCursor (Tick t) { cursorAt = std::max<Tick> (0, t); changed(); }
    Tick brushLength() const noexcept { return options.brushLength > 0 ? options.brushLength : options.grid.step; }

    // the commands; all of them work on the selection, and those that change timing keep one note per pitch and moment
    void erase();
    void copy() const;
    void cut();
    void paste();
    void duplicate();
    void nudge (int gridSteps, int semitones);
    void nudgeInKey (int steps);
    void nudgeLength (int gridSteps);
    void quantize (double strength = 1.0, bool ends = false);
    void humanize();
    void legato();
    void join();
    void reverse();
    void invert();
    void stretch (double factor);
    void fitToKey();
    void toggleMute();
    void splitAt (Tick);
    void addVelocity (int by);

    /** Everything in view (or the selection only). */
    void zoomToFit (bool selectionOnly = false);
    void updateRows();
    /** "3 notes, Am" */
    std::string describe() const;

    static bool canPaste() { return ! clipboard().notes.empty(); }

private:
    template <typename F> void apply (const std::string& name, F&& f, const std::string& key = {});
    static Content& clipboard() { static Content c; return c; }

    Settings options;
    Ids selected;
    Tick cursorAt = 0;
    edit::Connection listening;
};

} // namespace med
