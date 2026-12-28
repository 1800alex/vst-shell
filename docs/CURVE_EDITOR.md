# Curves: `curve_editor`

`modules/curve_editor`, namespace `crv`: a line through points, edited with the mouse. JUCE 8 or 9, nothing from `st_shell`.
(`st::ToneCurve` and the LFO and envelope editors belong to the shell's modulation; use those there.)

```cpp
crv::CurveEditor editor;
editor.set ({ { { 0, 0 }, { 0.6, 1 }, { 1, 0 } }, crv::Shape::sCurve });          // x and y are 0..1
editor.onEdit = [&] (const crv::Curve& before) { store (before, editor.get()); };  // once per edit: one step to undo
editor.setLabels ({ "100%", {}, "0%", "BEAT", [] (double x) { return juce::String (x * 4, 1); }, {} });
const double y = curve.at (x);                                                     // no JUCE, no allocation
```

- A click adds a point or takes hold of one, a drag moves it between its neighbours, a right click removes it. The ends keep their x.
- `onChange` while dragging, `cancel()` to take the drag back.
- `setSource (f)` draws a function instead, without points and mouse: an LFO.
- `setPlayhead (x)`, or override `getPlayhead()`. `setStyle()` has colours, font, margins and grid.
- `crv::encode (curve)` and `crv::decode (text)` for the plug-in's state.
- `at()` on the audio thread needs a curve that nobody changes meanwhile: give the engine a copy, or a table of atomics as
  `examples/RenderedGallery` does (its Curve page: drive over a bar, undo, saved with the session).
