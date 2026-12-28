"""Shared Blender helpers for the render kit: geometry, materials, the studio, and the render passes.

Everything is modelled lying on the z=0 panel with +Z towards the camera and +Y up on screen. One unit is
roughly one knob radius. All items share one studio (`studio()`), so sprites from different items look lit by
the same lamps when they sit on one panel.

Two kinds of picture come out:
  base    RGBA, lamps on, every emitter off. Shadows on the panel are in the alpha.
  light   grey, lamps off, exactly one emitter on (white). Light adds up linearly, so the plug-in can tint
          and sum these at run time: any colour, any brightness, any combination of segments.
"""

import math
import os
import tempfile

import bpy
import numpy as np
from mathutils import Vector

TAU = math.tau

# ------------------------------------------------------------------ geometry


def mesh_object(name, verts, faces, mat=None, smooth_angle=35):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.validate()
    if smooth_angle:
        me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
        me.set_sharp_from_angle(angle=math.radians(smooth_angle))
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    if mat:
        me.materials.append(mat)
    return ob


def loft(name, rings, mat=None, cap_start=False, cap_end=True, smooth_angle=35):
    """Skin a list of rings (each the same number of 3D points, counter-clockwise from the camera)."""
    n = len(rings[0])
    verts = [p for r in rings for p in r]
    faces = []
    for k in range(len(rings) - 1):
        a, b = k * n, (k + 1) * n
        faces += [(a + i, a + (i + 1) % n, b + (i + 1) % n, b + i) for i in range(n)]
    if cap_start:
        faces.append(tuple(reversed(range(n))))
    if cap_end:
        faces.append(tuple(range((len(rings) - 1) * n, len(rings) * n)))
    return mesh_object(name, verts, faces, mat, smooth_angle)


def round_corners(points, radius, steps=6):
    """Round the inner corners of an open (x, z) profile. `radius` is one number or one per point."""
    out = [points[0]]
    for i in range(1, len(points) - 1):
        r = radius[i] if isinstance(radius, (list, tuple)) else radius
        p, a, b = (Vector(points[i]), Vector(points[i - 1]), Vector(points[i + 1]))
        ea, eb = (a - p), (b - p)
        r = min(r, ea.length * 0.49, eb.length * 0.49)
        if r <= 1e-5:
            out.append(tuple(p))
            continue
        s, e = p + ea.normalized() * r, p + eb.normalized() * r
        for k in range(steps + 1):
            t = k / steps
            q = s * (1 - t) ** 2 + p * 2 * t * (1 - t) + e * t * t
            out.append((q.x, q.y))
    out.append(points[-1])
    return out


def lathe(name, profile, mat=None, seg=256, shape=None, cap_end=True, smooth_angle=35):
    """Turn an (r, z) profile. `shape(theta, r, z)` may return a changed radius (flutes, knurls)."""
    if shape:  # the shape can only move points that exist: cut long walls into short steps
        fine = [profile[0]]
        for (r0, z0), (r1, z1) in zip(profile, profile[1:]):
            steps = max(1, math.ceil(abs(z1 - z0) / 0.03))
            fine += [(r0 + (r1 - r0) * k / steps, z0 + (z1 - z0) * k / steps) for k in range(1, steps + 1)]
        profile = fine
    rings = []
    for r, z in profile:
        ring = []
        for i in range(seg):
            t = TAU * i / seg
            rr = shape(t, r, z) if shape else r
            ring.append((rr * math.cos(t), rr * math.sin(t), z))
        rings.append(ring)
    return loft(name, rings, mat, cap_end=cap_end, smooth_angle=smooth_angle)


def rrect(w, h, r, z, n=10, cx=0.0, cy=0.0):
    r = max(1e-4, min(r, w / 2 - 1e-4, h / 2 - 1e-4))
    pts = []
    for qx, qy, a0 in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        for k in range(n + 1):
            a = math.radians(a0 + 90 * k / n)
            pts.append((cx + qx * (w / 2 - r) + r * math.cos(a), cy + qy * (h / 2 - r) + r * math.sin(a), z))
    return pts


def rbox(name, w, h, z0, z1, r, bevel, mat=None, cx=0.0, cy=0.0, dome=0.0, taper=0.0):
    """A rounded slab standing on z0. `dome` lifts the middle of the top, `taper` narrows it towards the top."""
    prof = [(0.0, z0), (taper, z1 - bevel)]
    prof += [(taper + bevel * (1 - math.cos(a)), z1 - bevel + bevel * math.sin(a)) for a in (math.pi / 2 * k / 6 for k in range(1, 7))]
    if dome:
        half = min(w, h) / 2 - taper - bevel
        for k in range(1, 12):
            t = k / 12
            prof.append((taper + bevel + half * t, z1 + dome * (1 - (1 - t) ** 2)))
    rings = []
    for i, z in prof:
        # inside the bevel the corners grow rounder towards the middle, or a dome shows creases on its diagonals
        t = max(0.0, (i - taper - bevel) / max(1e-6, min(w, h) / 2 - taper - bevel))
        cr = max(r - i, 0.002)
        rings.append(rrect(w - 2 * i, h - 2 * i, cr + (min(w, h) / 2 - i - cr) * min(1.0, 2.5 * t) if t > 0 else cr, z, cx=cx, cy=cy))
    return loft(name, rings, mat)


def rframe(name, w, h, r, profile, mat=None, cx=0.0, cy=0.0):
    """A rounded rectangular bezel: `profile` is (inset from the outer edge, z), outside to inside."""
    rings = [rrect(w - 2 * i, h - 2 * i, max(r - i, 0.004), z, cx=cx, cy=cy) for i, z in profile]
    return loft(name, rings, mat, cap_end=False)


def tube(name, points, radius, mat=None, cyclic=False, resolution=6):
    """A wire through `points`."""
    cu = bpy.data.curves.new(name, "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = radius
    cu.bevel_resolution = resolution
    cu.use_fill_caps = True
    sp = cu.splines.new("POLY")
    sp.points.add(len(points) - 1)
    for p, q in zip(sp.points, points):
        p.co = (*q, 1)
    sp.use_cyclic_u = cyclic
    sp.use_smooth = True
    ob = bpy.data.objects.new(name, cu)
    bpy.context.scene.collection.objects.link(ob)
    if mat:
        cu.materials.append(mat)
    return ob


def text(body, size, loc, mat, align="CENTER", rot=0.0, extrude=0.0):
    cu = bpy.data.curves.new("text", "FONT")
    cu.body = body
    cu.size = size
    cu.align_x, cu.align_y = align, "CENTER"
    cu.extrude = extrude
    font = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "resources", "fonts", "Inter-SemiBold.ttf")
    cu.font = bpy.data.fonts.load(font, check_existing=True)
    ob = bpy.data.objects.new("text", cu)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = loc
    ob.rotation_euler = (0, 0, rot)
    cu.materials.append(mat)
    return ob


def rotor(*objects):
    """Parent objects to an empty at the origin, so one rotation turns them all."""
    e = bpy.data.objects.new("rotor", None)
    bpy.context.scene.collection.objects.link(e)
    for o in objects:
        o.parent = e
    return e


# ------------------------------------------------------------------ materials


def srgb(hexa):
    h = hexa.lstrip("#")
    c = [int(h[i : i + 2], 16) / 255 for i in (0, 2, 4)]
    return (*[x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c], 1.0)


class Mat:
    """A Principled material with a few shortcuts for bump and brushing."""

    def __init__(self, name, color="#808080", rough=0.4, metal=0.0, **sockets):
        self.mat = bpy.data.materials.new(name)
        self.nt = self.mat.node_tree
        self.bsdf = next(n for n in self.nt.nodes if n.type == "BSDF_PRINCIPLED")
        self.set("Base Color", srgb(color) if isinstance(color, str) else color)
        self.set("Roughness", rough)
        self.set("Metallic", metal)
        for k, v in sockets.items():
            self.set(k.replace("_", " "), v)

    def set(self, socket, value):
        self.bsdf.inputs[socket].default_value = value
        return self

    def node(self, kind, **props):
        n = self.nt.nodes.new(kind)
        for k, v in props.items():
            setattr(n, k, v)
        return n

    def link(self, a, b):
        self.nt.links.new(a, b)

    def math(self, op, a, b=0.0):
        n = self.node("ShaderNodeMath", operation=op)
        for sock, v in zip(n.inputs, (a, b)):
            if isinstance(v, (int, float)):
                sock.default_value = v
            else:
                self.link(v, sock)
        return n.outputs[0]

    def polar(self):
        """(radius, angle) of the shading point around the object's Z axis."""
        sep = self.node("ShaderNodeSeparateXYZ")
        self.link(self.node("ShaderNodeTexCoord").outputs["Object"], sep.inputs[0])
        x, y = sep.outputs[0], sep.outputs[1]
        r = self.math("SQRT", self.math("ADD", self.math("MULTIPLY", x, x), self.math("MULTIPLY", y, y)))
        return r, self.math("ARCTAN2", y, x)

    def noise(self, vec_scale, scale=1.0, detail=3.0, vector=None):
        n = self.node("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = detail
        if vector is None:
            m = self.node("ShaderNodeMapping")
            m.inputs["Scale"].default_value = vec_scale
            self.link(self.node("ShaderNodeTexCoord").outputs["Object"], m.inputs[0])
            vector = m.outputs[0]
        self.link(vector, n.inputs["Vector"])
        return n.outputs[0]

    def bump(self, height, strength=0.1, distance=0.01):
        b = self.node("ShaderNodeBump")
        b.inputs["Strength"].default_value = strength
        b.inputs["Distance"].default_value = distance
        self.link(height, b.inputs["Height"])
        self.link(b.outputs[0], self.bsdf.inputs["Normal"])
        return self

    def rough_between(self, fac, lo, hi):
        m = self.node("ShaderNodeMapRange")
        m.inputs["From Min"].default_value, m.inputs["From Max"].default_value = 0.3, 0.7
        m.inputs["To Min"].default_value, m.inputs["To Max"].default_value = lo, hi
        self.link(fac, m.inputs["Value"])
        self.link(m.outputs[0], self.bsdf.inputs["Roughness"])
        return self

    def spun(self, aniso=0.85, lines=90.0, strength=0.12):
        """Lathe-turned: highlights stretch into the two bright fans everybody knows from hi-fi knobs."""
        t = self.node("ShaderNodeTangent", direction_type="RADIAL", axis="Z")
        self.link(t.outputs[0], self.bsdf.inputs["Tangent"])
        self.set("Anisotropic", aniso)
        r, _ = self.polar()
        v = self.node("ShaderNodeCombineXYZ")
        self.link(self.math("MULTIPLY", r, lines), v.inputs[0])
        return self.bump(self.noise(None, detail=6.0, vector=v.outputs[0]), strength, 0.004)


def aluminium(name="aluminium", color="#d3d5d8", rough=0.24):
    return Mat(name, color, rough, 1.0)


def chrome(name="chrome", rough=0.06):
    return Mat(name, "#e2e4e8", rough, 1.0)


def plastic(name, color, rough=0.35, coat=0.0):
    return Mat(name, color, rough, 0.0, Coat_Weight=coat, Coat_Roughness=0.06)


def glass(name, color="#ffffff", rough=0.0, ior=1.47):
    return Mat(name, color, rough, 0.0, Transmission_Weight=1.0, IOR=ior)


def paint(name, color):
    return Mat(name, color, 0.55, 0.0)


class Emitter:
    """A material that is dull when off and glows white when its pass is rendered.

    strength  about 1 fills the tint's colour exactly; above that the plug-in lets it burn towards white.
    core      (rx, ry, floor): bright in the middle of the object, `floor` of that at the edge. This is what
              makes a lamp look like a lamp and not like a flat sticker.
    facing    exponent: brightest where the surface looks at the camera (domes).
    """

    def __init__(self, name, off="#3a3a3c", strength=1.2, rough=0.35, core=None, facing=0.0, **sockets):
        self.m = m = Mat(name, off, rough, 0.0, **sockets)
        m.set("Emission Color", (1, 1, 1, 1))
        self.strength = strength
        self.value = m.node("ShaderNodeValue")
        out = self.value.outputs[0]
        if core:
            rx, ry, floor = core
            sep = m.node("ShaderNodeSeparateXYZ")
            m.link(m.node("ShaderNodeTexCoord").outputs["Object"], sep.inputs[0])
            x, y = m.math("DIVIDE", sep.outputs[0], rx), m.math("DIVIDE", sep.outputs[1], ry)
            r2 = m.math("ADD", m.math("MULTIPLY", x, x), m.math("MULTIPLY", y, y))
            g = m.math("EXPONENT", m.math("MULTIPLY", r2, -1.0))
            out = m.math("MULTIPLY", out, m.math("ADD", m.math("MULTIPLY", g, 1 - floor), floor))
        if facing:
            lw = m.node("ShaderNodeLayerWeight")
            out = m.math("MULTIPLY", out, m.math("POWER", m.math("SUBTRACT", 1.0, lw.outputs["Facing"]), facing))
        m.link(out, m.bsdf.inputs["Emission Strength"])
        self.power(0.0)
        self.mat = m.mat

    def power(self, on):
        self.value.outputs[0].default_value = self.strength * on


# ------------------------------------------------------------------ studio


class Studio:
    def __init__(self, reach=1.35, lift=1.0):
        """`reach` is half the frame, so big items get a proportionally bigger light rig."""
        self.scene = sc = bpy.context.scene
        for ob in list(bpy.data.objects):
            bpy.data.objects.remove(ob)
        s = reach / 1.35
        self.lamps = []
        # key: a big soft box behind the top edge; the two strips draw the bright edges on round metal
        self.area("key", (-1.2 * s, 4.2 * s, 7.0 * s), 620 * s * s * lift, (4.6 * s, 2.6 * s))
        self.area("left", (-6.0 * s, 1.4 * s, 4.6 * s), 420 * s * s * lift, (1.0 * s, 5.5 * s), "#e4edff")
        self.area("right", (6.2 * s, -0.4 * s, 4.0 * s), 300 * s * s * lift, (0.8 * s, 5.0 * s), "#ffecd8")
        self.area("low", (0.8 * s, -5.8 * s, 4.6 * s), 110 * s * s * lift, (4.0 * s, 0.8 * s))
        # the room: bright behind the top edge, dark at the horizon. Metal is only as good as what it reflects.
        w = bpy.data.worlds.new("studio")
        sc.world = w
        nt = w.node_tree
        self.bg = next(n for n in nt.nodes if n.type == "BACKGROUND")
        self.ambient = 0.55 * lift
        sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        nt.links.new(nt.nodes.new("ShaderNodeTexCoord").outputs["Generated"], sep.inputs[0])

        def ramp(sock, stops):
            n = nt.nodes.new("ShaderNodeValToRGB")
            e = n.color_ramp.elements
            while len(e) < len(stops):
                e.new(0.5)
            for el, (at, v) in zip(e, stops):
                el.position, el.color = (at + 1) / 2, (v, v, v, 1)
            m = nt.nodes.new("ShaderNodeMath")
            m.operation = "MULTIPLY_ADD"
            m.inputs[1].default_value = m.inputs[2].default_value = 0.5
            nt.links.new(sock, m.inputs[0])
            nt.links.new(m.outputs[0], n.inputs[0])
            return n.outputs[0]

        up_down = ramp(sep.outputs[1], [(-1, 0.10), (-0.55, 0.22), (-0.15, 0.10), (0.05, 0.34), (0.45, 1.0), (0.8, 0.45)])
        horizon = ramp(sep.outputs[2], [(0.0, 0.05), (0.18, 0.10), (0.34, 0.9), (0.9, 1.0)])
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type, mix.blend_type = "RGBA", "MULTIPLY"
        mix.inputs["Factor"].default_value = 1.0
        nt.links.new(up_down, mix.inputs[6])
        nt.links.new(horizon, mix.inputs[7])
        nt.links.new(mix.outputs[2], self.bg.inputs["Color"])
        self.bg.inputs["Strength"].default_value = self.ambient
        size = reach * 14
        self.panel = mesh_object("panel", [(-size, -size, 0), (size, -size, 0), (size, size, 0), (-size, size, 0)], [(0, 1, 2, 3)])
        self.panel.data.materials.append(Mat("panel", "#4a4a4d", 0.5).mat)

    def area(self, name, loc, power, size, color="#ffffff"):
        li = bpy.data.lights.new(name, "AREA")
        li.shape, li.size, li.size_y = "RECTANGLE", *size
        li.energy, li.color = power, srgb(color)[:3]
        ob = bpy.data.objects.new(name, li)
        self.scene.collection.objects.link(ob)
        ob.location = loc
        ob.rotation_euler = (Vector((0, 0, 0)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        self.lamps.append(ob)
        return ob

    def lamps_on(self, on):
        for ob in self.lamps:
            ob.hide_render = not on
        self.bg.inputs["Strength"].default_value = self.ambient if on else 0.0


def setup_render(samples, threads=0):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.cycles.use_adaptive_sampling = True
    sc.cycles.adaptive_threshold = 0.02
    sc.cycles.use_denoising = True
    sc.cycles.denoiser = "OPENIMAGEDENOISE"
    sc.cycles.max_bounces = 12
    sc.cycles.transmission_bounces = 12
    sc.cycles.sample_clamp_indirect = 6.0
    sc.cycles.caustics_refractive = True
    sc.cycles.blur_glossy = 0.4
    sc.render.use_persistent_data = True
    if threads:
        sc.render.threads_mode, sc.render.threads = "FIXED", threads
    sc.render.image_settings.file_format = "OPEN_EXR"
    sc.render.image_settings.color_mode = "RGBA"
    sc.render.image_settings.color_depth = "32"
    sc.view_settings.view_transform = "Raw"


def camera(w, h, px_w, px_h, distance=7.0, plane=0.0):
    """Straight down with a long lens. The frame is w x h units, measured on z=`plane`."""
    sc = bpy.context.scene
    cam = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    sc.collection.objects.link(cam)
    d = distance * max(w, h)
    cam.location = (0, 0, plane + d)
    cam.data.sensor_fit = "HORIZONTAL" if w >= h else "VERTICAL"
    cam.data.angle = 2 * math.atan(max(w, h) / 2 / d)
    cam.data.clip_end = d * 4
    sc.camera = cam
    sc.render.resolution_x, sc.render.resolution_y = px_w, px_h
    sc.render.resolution_percentage = 100
    return cam


def shoot():
    """Render the scene as it stands. Returns linear float RGBA, top row first, colour premultiplied."""
    sc = bpy.context.scene
    fd, path = tempfile.mkstemp(suffix=".exr")
    os.close(fd)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
    im = bpy.data.images.load(path)
    im.alpha_mode = "PREMUL"
    im.colorspace_settings.name = "Non-Color"
    w, h = im.size
    buf = np.empty(w * h * 4, np.float32)
    im.pixels.foreach_get(buf)
    bpy.data.images.remove(im)
    os.unlink(path)
    return buf.reshape(h, w, 4)[::-1].copy()


def shoot_base(studio, panel="catcher", fade=0.08):
    """Lamps on. panel: 'catcher' keeps only the shadow in the alpha, 'hidden' drops the panel, 'solid' keeps it."""
    studio.lamps_on(True)
    studio.panel.hide_render = panel == "hidden"
    studio.panel.is_shadow_catcher = panel == "catcher"
    bpy.context.scene.render.film_transparent = panel != "solid"
    img = shoot()
    if panel == "catcher":  # a shadow that reaches the border would show the sprite's square
        img *= fade_edges(np.ones(img.shape[:2]), fade)[..., None]
    return img


def shoot_light(studio, emitters, on, bloom=0.10, spill=True):
    """Lamps off, only the emitters in `on` burning. The panel is real here, so it catches the spill."""
    studio.lamps_on(False)
    studio.panel.hide_render = not spill
    studio.panel.is_shadow_catcher = False
    bpy.context.scene.render.film_transparent = False
    for e in emitters:
        e.power(1.0 if e in on else 0.0)
    img = shoot()[..., :3].mean(axis=2)
    for e in emitters:
        e.power(0.0)
    return fade_edges(add_bloom(np.maximum(img, 0), bloom))


# ------------------------------------------------------------------ picture maths (numpy only)


def blur(img, sigma):
    k = max(1, int(sigma * 3))
    x = np.arange(-k, k + 1)
    g = np.exp(-(x**2) / (2 * sigma * sigma))
    g /= g.sum()
    for axis in (0, 1):
        img = np.apply_along_axis(lambda m: np.convolve(m, g, mode="same"), axis, img)
    return img


def add_bloom(img, amount):
    """What a lens (or an eye) does with something bright in the dark: a tight and a wide halo."""
    if amount <= 0:
        return img
    s = min(img.shape)
    return img + amount * (0.6 * blur(img, s * 0.02) + 0.4 * blur(img, s * 0.07))


def fade_edges(img, margin=0.08):
    """Light must be zero at the border of the sprite, or the glow shows a square."""
    h, w = img.shape
    m = max(2, int(min(h, w) * margin))

    def ramp(n):
        d = np.minimum(np.arange(n), np.arange(n)[::-1]) / m
        t = np.clip(d, 0, 1)
        return t * t * (3 - 2 * t)

    return img * ramp(h)[:, None] * ramp(w)[None, :]
