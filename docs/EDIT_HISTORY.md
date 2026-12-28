# Undo and redo: `edit_history`

`modules/edit_history`, namespace `edit`: one header, standard library only (C++20). Link `st::edit_history`, or outside JUCE add
`modules/` to the include path. A plug-in on `st::ProcessorBase` already has an undo list (`undoManager`); there this module is the way
to put changes to *other* models into that same list (last point below).

```cpp
edit::History history;                                       // one per document, on the thread that edits
history.perform ("Volume", edit::assign<float> (old, now, [&] (float v) { doc.setVolume (v); }), "volume");
history.perform ("Rename", edit::change ([&] { back(); }, [&] { forth(); }));

{ edit::Group g (history, "Paste");  a(); b(); }             // one step; g.cancel() takes all of it back
history.undo();  history.jump (-3);  history.undoName();  history.names();  history.position();
history.markSaved();  history.isSaved();                     // for the * in a title bar
auto connection = history.changed.connect ([&] { refreshButtons(); });      // lives as long as `connection`
```

- **perform or record:** `perform()` makes the change, `record()` keeps one that has already been made (a drag that was visible
  all along). Record a drag once, at its end.
- **Joining:** the same non-empty key within 0.8 s makes one step (arrow keys, wheel). Never across an undo or a save. A step
  that ends where it began goes away.
- **Big documents:** don't copy them. Write a `Change` that keeps the difference: `Clip::Patch` in `midi_editor/model/Clip.cpp`.
- **Lifetime:** a change must not outlive what it points to. Hold the model weakly (as `Clip::Patch` does), or `clear()` first.
- **While undoing**, `record()` does nothing, so a model may write back without spoiling the list.
- **Exceptions:** a step happens as a whole or not at all, and the position stays right.
- **clear()** also forgets the saved state: call `markSaved()` after loading a file.
- **Plug-ins that already have a `juce::UndoManager`** (st-shell, an APVTS): `clip.record = edit::juceRecorder (undoManager)`.
  Edits and knob moves are then in one list. A model that writes to an `edit::Recorder` doesn't notice the difference.
