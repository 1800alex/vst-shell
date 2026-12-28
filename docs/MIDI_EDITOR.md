# The MIDI editor: `midi_editor`

![MIDI editor](images/gallery-midi-neon.png)

```cmake
target_link_libraries(MyPlugin PRIVATE st::midi_editor)
```

```cpp
med::Clip clip;  edit::History history;                      // in the processor: they outlive the window
clip.record = history.recorder();                            // or edit::juceRecorder (undoManager)
med::Player player;
auto c = clip.changed().connect ([&] { player.set (clip.get()); });

med::PianoRoll roll { clip };                                // in the editor
roll.setUndo (history);
roll.setTheme (med::Theme::preset ("Neon"));
roll.session().audition = [&] (int pitch, int velocity, int channel) { ... };   // velocity 0 = off
roll.setPlayhead (tick, playing);                            // once per display frame

pos = player.process (pos, ticksInBlock, samples, playing, loop, [&] (int sample, int status, int a, int b) { ... });  // audio thread
```

`Source/MidiPage.cpp` and `Source/Processor.cpp` in `examples/RenderedGallery` are a complete example with session state, host sync and a synth.

## Parts

| Part | Knows about |
|---|---|
| `model/Clip`, `Edits` | notes, controllers, what can be done to them. 960 ticks per quarter note |
| `model/Session` | selection, tools, grid, key, view, every command |
| `model/Gestures` | what the mouse does, in pixels, without a window |
| `model/Player` | the audio thread: no locks, no allocation; ends every note on stop, jump and loop |
| `view/PianoRoll`, `Theme`, `Look` | JUCE |
| `io/MidiFiles` | `.mid` in and out, `encode()`/`decode()` for a plug-in's state |

## Themes

- A `Theme` is colours plus four numbers (corners, glow, shine, depth) and a font function. Five presets: Graphite, Neon, Paper,
  Tape, Phosphor.
- `theme.withAccent (colour)` recolours one. `toJson()` / `fromJson (json, base)`: a file may name only what it changes.
- For other shapes, derive from `Look`, override e.g. `drawNote`, and pass it to `roll.setLook()`.
- `theme.tags`: a colour for each tag. Such notes get a stripe (`Look::drawTag`).
- Tests hold every preset to 4.5:1 contrast for text, and selected notes to a clear difference in any accent.

## Mouse and keys

The comment on `class Gestures` (`model/Gestures.h`) lists them. Worth knowing:

- Cmd/Ctrl+Shift-drag copies, since Alt erases. The wheel scrolls, Cmd/Ctrl zooms time, with Shift or Alt the rows.
- Notes put down win: older ones of the same pitch and channel are cut or removed, in the same undo step. Overlaps between notes one didn't touch stay.
- Esc takes back a drag that is going on. Unknown keys go to the host, space too unless `onPlay` is set.

## What only your app knows about a note

`Note::tag` is a number of yours (0: none): a role, an articulation, an index into a list. It goes with the note through moves, copies,
splits, undo and `encode()`; a MIDI file has no place for it. Change it like anything else:

```cpp
roll.onNotePress = [&] (const juce::MouseEvent& e, const med::Note* note)     // true: the click is yours
{
    if (note == nullptr || ! e.mods.isAltDown()) return false;                // Alt would erase
    clip.edit ("Role", [id = note->id] (med::Content& c) { for (auto& n : c.notes) if (n.id == id) n.tag = (n.tag + 1) % 3; });
    return true;
};
```

## Traps

- `Clip::preview()` starts from the content at `begin()` every time, so a drag gives its whole distance, not the last bit.
- Members that the constructor's children read must be declared before those children (a crash the normal build didn't always
  show; the address sanitizer does, see QUALITY.md).
- ST Shell calls `stateRestored()` from the message loop, later than `setStateInformation()`: notes come back in `takeFromSession()`.
