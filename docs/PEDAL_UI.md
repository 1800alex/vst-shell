# Pedal boards: `pedal_ui`

`modules/pedal_ui`, namespace `ped`: the window of a plug-in with one or more stomp boxes next to each other. JUCE 8 or 9,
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
  `examples/RenderedGallery/Source/PedalsPage.cpp` is one, with MIDI Learn and a choice of skins.
- **Positions** are those of the pedals as built, without the order strip (36 px). The board moves what lies on a pedal with it. Other
  components: `place (component, bounds)`; you own them.
- **Order:** `Options::orderParameter` names a choice parameter made of `chain::names ({ "Delay", "Reverb" })`. The strip, its arrows and
  dragging come with it. The processor runs `chain::order (n, index)`. Up to five pedals or so: the choices are all n! orders.
- **Meters:** a `LevelMeter` in the processor, `input()` and `output()` each block. The clip lamps hold until they are clicked.
- **`isLit (id)`** dims a knob's words, **`valueText (id)`** replaces its value, **`rightClick (id, control)`** takes right clicks (MIDI_LEARN.md).
- `LevelMeter.h` and `ChainOrder.h` need no JUCE: include them alone in a processor and its tests.
- One rendered control on a drawn pedal: `ped::RightClickable<rui::Button>` and `place()`.

## Skins

How a board looks is a `ped::Skin`; where things are and what they do is the board's. `options.skin`, or `setSkin()` while it is open.

| Skin | Look | Needs |
|---|---|---|
| `ped::Flat` | the pedals' own, and the default: one colour each, cream ink, no shadows (the `stomp-*` plug-ins) | nothing |
| `ped::Classic` | shaded bodies with a rim, ticks round the knobs, glowing lamps | nothing |
| `ped::RenderedSkin (kit, ped::Finish::vintage())` | brushed silver and brass; `modern()` black with lit rings; `powder()` powder coat in each pedal's colour | `<pedal_ui/rendered_skin.h>`, `st::rendered_ui` and the items a `Finish` names |
| `st::PedalSkin` | ST Shell's look, classic or silk with the theme | `<st_pedal_skin/st_pedal_skin.h>`, `st_shell` (AGPL) |

- A `Finish` is a list of items: make another by changing names (`f.knob = "knob_chickenhead"`). The kit must outlive the skin.
- `skin->font` sets the typeface; without it, the system's bold sans serif.
- In `paintPedal()` draw with the board's `text()`, `lamp()`, `window()` and with `palette`, not with fixed colours or `paint::`: `palette` is then
  the skin's ink (dark on silver), so a drawing works in every skin.
- `Flat` has one ink: `palette.accent` equals `palette.text` there.
- For a skin of your own derive from the nearest one and override what differs.

## Traps

- The base class' constructor sets the size, before your members exist: that is why controls are placed when they are added.
- `Board::options` hides a free function of that name in your file.
- Knobs and switches are painted unclipped, so that a skin's shadow or glow may reach beyond them.
- The same picture as before is a good test for a change here: draw every plug-in's editor to PNG and compare.
