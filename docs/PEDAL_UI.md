# Pedal boards: `pedal_ui`

`modules/pedal_ui`, namespace `ped`: the window of a plug-in with one or more stomp boxes next to each other. Vector drawing, JUCE 8 or 9,
nothing from `st_shell` (so no AGPL). The six `stomp-*` plug-ins in `playground/vst` are built on it.

```cmake
include (<vst-shell>/cmake/OptionalModules.cmake)      # after JUCE; not needed in a project on the whole shell
target_link_libraries (MyPedal PRIVATE st::pedal_ui)
```
```cpp
struct Editor : ped::Board
{
    Editor (Processor& p) : Board (p, p.state, p.levels, makeOptions())       // size, pedals, colours, "order" parameter, meters
    {
        knob ("drive", "DRIVE", 100, 104);                                    // by the middle; attached to the parameter
        button ("on", "Fuzz engage", 140, 520, 84);                           // ped::Style::small, slide, number for the others
    }
    void paintPedal (juce::Graphics& g, int pedal) override;                  // on the body, under the knobs' words
};
```

- **Inside another window** (a tab, a page): derive from `ped::BoardPanel` instead. The rest is the same, but it is a plain component.
  `examples/RenderedGallery/Source/PedalsPage.cpp` is one, with a rendered footswitch and MIDI Learn.
- **Positions** are those of the pedals as built, without the order strip (36 px). The board moves what lies on a pedal with it. Other
  components: `place (component, bounds)`; you own them.
- **Order:** `Options::orderParameter` names a choice parameter made of `chain::names ({ "Delay", "Reverb" })`. The strip, its arrows and
  dragging come with it. The processor runs `chain::order (n, index)`. Up to five pedals or so: the choices are all n! orders.
- **Meters:** a `LevelMeter` in the processor, `input()` and `output()` each block. The clip lamps hold until they are clicked.
- **`isLit (id)`** dims a knob's words, **`valueText (id)`** replaces its value, **`rightClick (id, control)`** takes right clicks (MIDI_LEARN.md).
- `LevelMeter.h` and `ChainOrder.h` need no JUCE: include them alone in a processor and its tests.
- For a rendered switch in place of the drawn one: `rui::Button (kit, "footswitch")` (RENDERED_UI.md) with `place()`,
  in a `ped::RightClickable<rui::Button>` if right clicks are for a menu.

## Traps

- The base class' constructor sets the size, before your members exist: that is why controls are placed when they are added.
- `Board::options` hides a free function of that name in your file.
- The same picture as before is a good test for a change here: draw every plug-in's editor to PNG and compare.
