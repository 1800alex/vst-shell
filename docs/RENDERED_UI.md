# Rendered controls: `rendered_ui`

Knobs, buttons, switches, a fader, lamps, 7-segment digits, nixies, VU meters, glass displays and panels, modelled and rendered
in Blender. Every lamp was rendered separately in white, so a plug-in can give it any colour and brightness, with real spill onto
the metal round it. All of them on five pages: `examples/RenderedGallery`.

![Vintage](images/gallery-vintage.png)
![Modern](images/gallery-modern.png)

**This is a second look, for plug-ins that want hardware.** The house style (DESIGN.md) is drawn, and stays the default: nothing in
`st_shell` uses this module, and a plug-in that doesn't ask for it carries none of it.

## Use it

```cmake
st_add_rendered_kit(STThing ITEMS knob_brass button_metal vu_meter)      # after st_add_plugin()
```

This links `st::rendered_ui` and puts the pictures of those items into every bundle (`Contents/Resources/kit`; a folder `kit` beside a
standalone program on Windows and Linux, and beside test programs, which need the call too). Without `ITEMS` it ships all of them, 34 MB: the
128-frame knobs are 3 to 6 MB each, everything else together is small. An unknown name stops CMake with the list.

```cpp
struct SharedKit { rui::Kit kit { rui::Kit::folder (rui::Kit::findFolder()) }; };
juce::SharedResourcePointer<SharedKit> shared;                 // one set of pictures for all instances

rui::Knob drive { shared->kit, "knob_brass" };                 // a juce::Slider: SliderAttachment works
rui::Button power { shared->kit, "button_metal" };             // a juce::Button: ButtonAttachment works
drive.setTint (juce::Colours::orange); drive.setGlow (0.8f);   // lamps: any colour, any brightness
```

- **Per frame:** call `Button::advance (dt)` and `VuMeter::advance (dt)` from one clock (VBlankAttachment or
  `st::FrameClock`). Everything else repaints itself when its value changes.
- **Displays:** `GlassDisplay` takes any size (nine-slice). Put children at `getWindow()`; the glass is painted over them.
- **Size:** a sprite has a margin for shadow and glow, so give the component the sprite's size, not the knob's.
  `Item::naturalSize()` is what it was rendered for at 2x. The body is about 74% of the width for knobs.
- **Memory:** a 128-frame knob is about 29 MB decoded, plus 7 MB for a light strip, once per process.
- **Thread:** message thread only.
- A missing item draws a magenta box with its name instead of crashing.
- The module is independent of `st_shell`, and must stay so: no includes from there.

## Making and changing items

The pictures in `resources/rendered` come out of `tools/blender/items.py`. Never retouch them; change the item and render it (Linux x64):

```bash
tools/blender/get-blender.sh                                # once: the pinned Blender into .tools/ (1.2 GB)
tools/blender/preview.sh knob_brass                         # seconds: build-blender/preview.png
tools/blender/render.sh resources/rendered knob_brass       # final; without names all of them, about 30 minutes
RENDERED_KIT_DIR=$PWD/resources/rendered <standalone>       # try it without a rebuild (gallery: "Reload assets")
.tools/blender/5.2/python/bin/python3.13 tools/blender/packing_test.py
```

They are in plain git, not LFS: GitHub takes no new LFS files in public forks, and FetchContent and CI get them without setup.
Every new version of a knob adds its 3 to 6 MB to the history for good, so commit final renders only.

### The idea

Every item is rendered with the lamps on and its own lights off (**base**), then once per light with the studio dark and one
white emitter on (**light**). Light is additive, so the plug-in tints and sums those at run time. The spill onto bezels,
the glow through cut glass and the bloom are all rendered, and still any colour and brightness is possible.

### Add an item

1. In `tools/blender/items.py` write a function with `@item`. Model it on z=0, +Z to the camera, +Y up, a knob about 1 unit in radius.
2. `studio = job.start(w, h, px)`: frame size in units and pixels per unit, at **twice** the design size.
3. Shoot with `rk.shoot_base` / `rk.shoot_light` and finish with `job.save(name, meta, base=..., lights=...)`.
4. `tools/blender/preview.sh name`, look at `build-blender/preview.png`, repeat. Then `tools/blender/render.sh resources/rendered name`.
5. In the running gallery, "Reload assets" shows it without a rebuild.

### Measured (22 cores, CPU only, 64 samples)

About 2 to 6 s per 238x238 frame, depending on how many threads it gets. A 128-frame knob took 14 min on 4 threads with five
running side by side. It is path tracing, not overhead: 1 sample takes 1.3 s, 64 take 6 s, and the denoiser is 0.6 s of it. For one item
alone use `JOBS=1 THREADS=14 tools/blender/render.sh ...` (halo knob: 6 min). 32 samples look almost the same except on fine knurls.

### What makes it look real

- **Metal shows its surroundings.** A plain grey world gives grey metal. The world gradient (bright behind the top edge, dark
  horizon) and the two strip lights make the edges. `Mat.spun()` (radial tangent + anisotropy) makes the two fans on turned faces.
- **Lamps need a shape.** An evenly bright emitter is a white sticker. Give `Emitter` a `core`, and a strength near 1 to 2:
  above that the tint burns to white.
- **Sides are only visible on a taper.** The camera looks straight down through a long lens (distance 7x). A knurl on a vertical wall
  is invisible.

### Traps

- **Knurls that don't appear:** `lathe(shape=...)` can only move points that exist. It cuts long walls into short steps by
  itself; a hand-made `loft` doesn't.
- **Triangles or rings on a flat face:** z-fighting with the panel at z=0. Lift the face to 0.01 or more.
- **A visible square round a sprite:** shadow or glow reaches the border. `shoot_base(fade=...)`, `fade_edges`, or a bigger frame.
- **Creases along the diagonals of a rounded pad:** corners must grow rounder towards the middle (`rbox` does it).
- **A stray fan on a flat panel:** `Anisotropic` without a Tangent node uses a radial tangent. Brush with stretched noise.
- **White patches on tilted glossy faces** are the key light. Raise roughness or lower the coat.
- **The distribution's Blender has no denoiser.** `get-blender.sh` gets the official one.

## Asset format

`<item>.json`:

```json
{ "name": "knob_crystal", "scale": 2, "type": "knob", "sweep": 270,
  "layers": {
    "base":  { "kind": "base",  "file": "knob_crystal.png", "width": 238, "height": 238, "frames": 128, "cols": 11 },
    "light": { "kind": "light", "file": "knob_crystal.light.png", "peak": 1.93, "...": 0 } } }
```

- Frames lie row by row, `cols` to a row. `scale` = sprite pixels per design pixel.
- **base:** sRGB, straight alpha. The panel's shadow is black with alpha, converted for blending in sRGB.
- **light:** 8-bit grey, `linear = (v / 255)^2 * peak`. Square root, because dark glows would band otherwise.

| type | light frames | extra |
|---|---|---|
| `knob` | none, one per base frame, or with `"ring": true` frame k = the first k lamps lit | |
| `button` | per base frame (up, down) | |
| `switch` | per base frame (off to on) or none | moves with the toggle state |
| `led`, `bar` | one; one per segment from the bottom | |
| `segments` | a b c d e f g point | `pitch`: distance of digits / sprite width |
| `digits` | one per character of `digits` | `pitch` |
| `display` | - | layer `glass` (reflections), `window`: x y w h as fractions |
| `vu` | 1 | layers `needle` (linear in voltage, left to right), `glass` |
| `image`, `panel` | - | |

### Compositing (`Canvas`, and the same in `tools/blender/contact_sheet.py`)

1. `out = base / (1 + 1.5 * light) + tint * light * gain`, in linear light. The division imitates the eye: next to a lamp the
   unlit parts look darker. Without it pale housings wash out the colour.
2. What a channel can't show spills into the others at 25%, so hot cores turn white.
3. `alpha = max (alpha, r, g, b)`. Over nothing, a glow is then a screen blend with what is behind. A true "add" (colour without
   alpha) looks the same on dark panels, but JUCE 9's renderer lets it wrap round on ARGB targets (rainbow edges); JUCE 8 clamps.

Pictures are averaged down to the exact screen size once and cached (`CachedPicture`). JUCE's own scaling skips pixels below half
size, and metal glitters.
