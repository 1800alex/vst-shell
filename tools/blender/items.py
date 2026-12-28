"""The catalogue. Each function models one item, renders it and writes its atlases with packing.save_item().

Add an item: write a function with @item, model it on z=0 (+Z to the camera, +Y up), call save_item.
`px` below is pixels per unit; sprites are rendered at 2x the size they are designed to be shown at.
"""

import math
import random

import bpy
import numpy as np

import packing
import rkit as rk
from rkit import Emitter, Mat, Studio

ITEMS = {}
SWEEP = 270  # degrees a knob turns, -135 to +135


def item(fn):
    ITEMS[fn.__name__] = fn
    return fn


class Job:
    """What the command line asked for."""

    def __init__(self, out, samples, frames, scale, threads):
        self.out, self.samples, self.frames, self.scale, self.threads = out, samples, frames, scale, threads

    def start(self, w, h, px, reach=None, lift=1.0, distance=7.0):
        studio = Studio(reach or max(w, h) / 2, lift)
        rk.setup_render(self.samples, self.threads)
        rk.camera(w, h, round(w * px * self.scale), round(h * px * self.scale), distance)
        return studio

    def count(self, n):
        return n if self.frames is None else min(n, max(2, self.frames))

    def save(self, name, meta, **kw):
        meta = {**meta, "scale": 2 * self.scale}
        packing.save_item(self.out, name, meta, **kw)


def turn(rot, i, n):
    rot.rotation_euler = (0, 0, -math.radians(-SWEEP / 2 + SWEEP * i / (n - 1)))


def knob(job, name, build, body_radius, light=None, bloom=0.12, lift=1.0):
    """Render a rotary filmstrip. `build()` returns the list of things that turn."""
    size, px = 2.7, 88
    studio = job.start(size, size, px, 1.35, lift)
    rot = rk.rotor(*build(studio))
    n = job.count(128)
    base, lights = [], []
    for i in range(n):
        turn(rot, i, n)
        base.append(rk.shoot_base(studio))
        if light:
            lights.append(rk.shoot_light(studio, light, light, bloom))
    job.save(name, {"type": "knob", "sweep": SWEEP, "radius": body_radius / size}, base=base, lights=lights or None)


def gem(name, rings, n, mat):
    """Cut stone: rings of (radius, z, half steps turned), joined by flat triangles, closed by a table."""
    verts, faces = [], [tuple(reversed(range(n)))]
    for r, z, off in rings:
        verts += [(r * math.cos(rk.TAU * (i + off) / n), r * math.sin(rk.TAU * (i + off) / n), z) for i in range(n)]
    for k in range(len(rings) - 1):
        a, b, da = k * n, (k + 1) * n, rings[k + 1][2] - rings[k][2]
        for i in range(n):
            j = (i + 1) % n
            if da == 0:
                faces.append((a + i, a + j, b + j, b + i))
            elif da > 0:
                faces += [(a + i, a + j, b + i), (a + j, b + j, b + i)]
            else:
                faces += [(a + i, b + j, b + i), (a + i, a + j, b + j)]
    faces.append(tuple(range((len(rings) - 1) * n, len(rings) * n)))
    return rk.mesh_object(name, verts, faces, mat, smooth_angle=0)


def flutes(count, depth, sharp=1.0, z0=-1.0, z1=9.0):
    def shape(t, r, z):
        if not z0 <= z <= z1:
            return r
        c = 0.5 + 0.5 * math.cos(t * count)
        return r - depth * c**sharp

    return shape


# ------------------------------------------------------------------ knobs


@item
def knob_machined(job):
    """Turned aluminium: knurled grip, polished chamfer, spun face, engraved line."""

    def build(studio):
        skirt = rk.lathe("skirt", rk.round_corners([(1.03, 0), (1.03, 0.10), (0.94, 0.16)], 0.03), rk.aluminium("skirt", "#c4c6ca", 0.2).spun(0.7).mat)
        prof = rk.round_corners([(0.975, 0.12), (0.845, 0.70), (0.80, 0.74)], 0.03)
        grip = rk.lathe("grip", prof, rk.aluminium("grip", "#c4c6ca", 0.3).mat, seg=1440, shape=flutes(48, 0.07, 1.0, 0.17, 0.66), cap_end=False, smooth_angle=60)
        lip = rk.lathe("lip", rk.round_corners([(0.802, 0.735), (0.745, 0.80), (0.715, 0.785), (0.02, 0.775)], 0.012), rk.aluminium("lip", "#dfe1e5", 0.17).spun(0.9).mat)
        line = rk.rbox("line", 0.056, 0.42, 0.76, 0.789, 0.024, 0.004, rk.plastic("ink", "#0b0c0e", 0.5).mat, cy=0.47)
        return [skirt, grip, lip, line]

    knob(job, "knob_machined", build, 1.0, lift=1.45)


@item
def knob_brass(job):
    """Aged brass with a diamond knurl and a deep dished face."""

    def build(studio):
        body = Mat("brass", "#d9a441", 0.24, 1.0)
        body.rough_between(body.noise((1, 1, 1), 4.0, 5), 0.17, 0.36)

        def knurl(t, r, z):
            if not 0.10 < z < 0.66:
                return r
            fade = min(1, (z - 0.10) / 0.05, (0.66 - z) / 0.05)
            a, b = math.sin(36 * t + 26 * z), math.sin(36 * t - 26 * z)
            return r - 0.045 * fade * (1 - abs(a) * abs(b)) ** 2

        prof = [(1.0, 0), (1.0, 0.06), (0.975, 0.09)] + [(0.965 - 0.15 * k / 40, 0.10 + 0.56 * k / 40) for k in range(41)] + [(0.81, 0.70)]
        grip = rk.lathe("grip", prof, body.mat, seg=1152, shape=knurl, cap_end=False, smooth_angle=50)
        face = Mat("face", "#e0ae52", 0.2, 1.0).spun(0.92, 70, 0.16)
        top = rk.lathe("top", rk.round_corners([(0.81, 0.70), (0.76, 0.76), (0.71, 0.76), (0.62, 0.69), (0.36, 0.655), (0.02, 0.645)], 0.03), face.mat)
        dot = rk.lathe("dot", rk.round_corners([(0.07, 0.6), (0.07, 0.715), (0.02, 0.72)], 0.01), rk.plastic("dot", "#0c0b0a", 0.5).mat, seg=48)
        dot.location = (0, 0.47, 0)
        return [grip, top, dot]

    knob(job, "knob_brass", build, 1.0, lift=1.3)


@item
def knob_fluted(job):
    """The synth classic: glossy black fluted body, skirt, spun silver insert, white line."""

    def build(studio):
        black = rk.plastic("black", "#0d0d0f", 0.28, 0.7).mat
        prof = rk.round_corners([(1.02, 0), (1.02, 0.07), (0.90, 0.14), (0.82, 0.17), (0.66, 0.80), (0.50, 0.84)], [0, 0.03, 0.05, 0.03, 0.08, 0])
        body = rk.lathe("body", prof, black, seg=720, shape=flutes(18, 0.075, 1.6, 0.19, 0.76), cap_end=False, smooth_angle=50)
        insert = rk.lathe("insert", rk.round_corners([(0.52, 0.835), (0.51, 0.862), (0.48, 0.866), (0.02, 0.866)], 0.01), rk.aluminium("insert", "#d6d8dc", 0.18).spun(0.93, 110, 0.14).mat)
        white = rk.plastic("white", "#f3f1ea", 0.5).mat
        # follow the skirt, climb the body, cross the shoulder: three pieces that read as one painted line
        pts = [(1.0, 0.085), (0.91, 0.150), (0.83, 0.190), (0.68, 0.77), (0.64, 0.822), (0.54, 0.845)]
        verts, faces = [], []
        for y, z in pts:
            verts += [(-0.026, y, z + 0.004), (0.026, y, z + 0.004)]
        for k in range(len(pts) - 1):
            faces.append((2 * k, 2 * k + 1, 2 * k + 3, 2 * k + 2))
        line = rk.mesh_object("line", verts, faces, white)
        return [body, insert, line]

    knob(job, "knob_fluted", build, 1.0, lift=1.15)


@item
def knob_chickenhead(job):
    """Cream Bakelite pointer knob, slightly aged."""

    def build(studio):
        cream = rk.plastic("cream", "#e6d6b0", 0.3, 0.6)
        cream.set("Subsurface Weight", 0.15).set("Subsurface Radius", (0.12, 0.07, 0.04))
        skirt = rk.lathe("skirt", rk.round_corners([(0.80, 0), (0.79, 0.10), (0.60, 0.20), (0.02, 0.24)], 0.06), cream.mat)
        # the head: a teardrop outline that tapers as it rises
        n = 160
        rings = []
        for k in range(25):
            t = k / 24
            z = 0.12 + 0.62 * min(1, t * 1.25) if t < 0.8 else 0.74 + 0.05 * math.sin((t - 0.8) / 0.2 * math.pi / 2)
            shrink = 0.10 * min(1, t * 1.25) + (0.0 if t < 0.8 else 0.12 * (1 - math.cos((t - 0.8) / 0.2 * math.pi / 2)))
            ring = []
            for i in range(n):
                a = rk.TAU * i / n
                y = 0.18 + 0.90 * math.sin(a)
                w = 0.335 if y < 0.0 else 0.335 * (1 - (y / 1.09) ** 1.7) + 0.085 * (y / 1.09)
                x = math.copysign(abs(math.cos(a)) ** 0.75, math.cos(a)) * w * (1 - shrink * 1.1)
                ring.append((x, (y - 0.18) * (1 - shrink * 0.55) + 0.18, z))
            rings.append(ring)
        head = rk.loft("head", rings, cream.mat, smooth_angle=60)
        line = rk.rbox("line", 0.034, 0.36, 0.70, 0.796, 0.016, 0.004, rk.plastic("ink", "#1b1713", 0.5).mat, cy=0.62)
        return [skirt, head, line]

    knob(job, "knob_chickenhead", build, 1.0)


@item
def knob_crystal(job):
    """Cut glass over a lamp. The light layer turns with the facets."""
    core = Emitter("core", "#17191d", 2.6, 0.25, core=(0.5, 0.5, 0.10), Metallic=0.6)

    def build(studio):
        g = rk.glass("crystal", "#f4f8fb", 0.0, 1.52).mat
        body = gem("body", [(0.97, 0.10, 0), (0.97, 0.26, 0), (0.80, 0.54, 0.5), (0.58, 0.72, 0)], 16, g)
        base = rk.lathe("collar", rk.round_corners([(1.08, 0), (1.08, 0.10), (1.02, 0.15), (0.985, 0.15), (0.98, 0.03)], 0.025), rk.chrome().mat, cap_end=False)
        lamp = rk.lathe("lamp", [(0.98, 0.03), (0.62, 0.04), (0.02, 0.05)], core.mat)
        mark = rk.rbox("mark", 0.07, 0.36, 0.70, 0.735, 0.03, 0.006, rk.plastic("mark", "#fbfbfb", 0.3).mat, cy=0.36)
        return [body, base, lamp, mark]

    knob(job, "knob_crystal", build, 1.0, light=[core], bloom=0.18)


@item
def knob_halo(job):
    """Soft-touch black encoder in a well with 31 separate lamps around it.

    The body has no pointer frames to speak of (the ring is the read-out), so: 1 base strip for the
    turning cap, and a light strip where frame k has the first k lamps lit.
    """
    lamps_n = 31
    size, px = 2.9, 88
    studio = job.start(size, size, px, 1.4, 1.3)
    well = rk.plastic("well", "#0b0b0d", 0.35, 0.3).mat
    rk.lathe("bezel", rk.round_corners([(1.22, 0), (1.21, 0.07), (1.16, 0.09), (1.12, 0.07), (1.10, 0.02), (0.6, 0.02)], 0.02), rk.aluminium("bezel", "#5b5d62", 0.25).spun(0.7).mat)
    rk.lathe("floor", [(1.105, 0.025), (0.3, 0.025)], well)
    emitters = []
    for k in range(lamps_n):
        a = math.radians(90 + SWEEP / 2 - SWEEP * k / (lamps_n - 1))
        e = Emitter(f"lamp{k}", "#2c2d31", 2.2, 0.3, core=(0.06, 0.035, 0.45))
        ob = rk.rbox("lamp", 0.115, 0.062, 0.025, 0.055, 0.02, 0.012, e.mat)
        ob.location = (math.cos(a) * 1.005, math.sin(a) * 1.005, 0)
        ob.rotation_euler = (0, 0, a)
        emitters.append(e)
    rubber = Mat("rubber", "#1c1d20", 0.62, 0.0, Sheen_Weight=0.35, Sheen_Roughness=0.4)
    rubber.bump(rubber.noise((1, 1, 1), 90.0, 2), 0.06, 0.004)
    cap = rk.lathe("cap", rk.round_corners([(0.87, 0.03), (0.78, 0.60), (0.66, 0.68), (0.02, 0.62)], [0, 0.09, 0.05, 0]), rubber.mat, seg=720, shape=flutes(36, 0.030, 1.3, 0.08, 0.52), smooth_angle=60)
    ring = rk.lathe("trim", rk.round_corners([(0.665, 0.655), (0.655, 0.685), (0.635, 0.685), (0.625, 0.65)], 0.008), rk.chrome("trim", 0.1).mat, cap_end=False)
    tick = rk.rbox("tick", 0.05, 0.22, 0.60, 0.664, 0.024, 0.006, rk.plastic("tick", "#e9e9ec", 0.4).mat, cy=0.50)
    rot = rk.rotor(cap, ring, tick)
    n = job.count(128)
    base = []
    for i in range(n):
        turn(rot, i, n)
        base.append(rk.shoot_base(studio))
    turn(rot, 1, 3)  # straight up while the lamps are shot
    k = lamps_n if job.frames is None else min(lamps_n, 6)
    single = [rk.shoot_light(studio, emitters, [e], 0.3) for e in emitters[:k]]
    job.save("knob_halo", {"type": "knob", "sweep": SWEEP, "radius": 0.86 / size, "ring": True}, base=base, lights=packing.running_sum(single))


# ------------------------------------------------------------------ buttons and switches


@item
def button_pad(job):
    """Silicone drum pad with a lamp underneath. Frames: up, down."""
    size = 2.6
    studio = job.start(size, size, 80, 1.3, 1.2)
    lamp = Emitter("lamp", "#55565b", 1.25, 0.5, core=(0.70, 0.70, 0.20))
    lamp.m.set("Subsurface Weight", 0.35)
    lamp.m.bump(lamp.m.noise((1, 1, 1), 60, 2), 0.05, 0.004)
    rk.rframe("bezel", 2.16, 2.16, 0.24, [(0, 0), (0, 0.10), (0.02, 0.125), (0.05, 0.13), (0.075, 0.115), (0.08, 0.0)], rk.plastic("bezel", "#141416", 0.3, 0.4).mat)
    rk.rbox("floor", 2.02, 2.02, 0.0, 0.012, 0.2, 0.002, rk.plastic("floor", "#050506", 0.6).mat)
    pad = rk.rbox("pad", 1.90, 1.90, 0.0, 0.34, 0.20, 0.09, lamp.mat, dome=0.05, taper=0.03)
    base, light = [], []
    for down in (0, 1):
        pad.location.z = -0.15 * down
        base.append(rk.shoot_base(studio))
        light.append(rk.shoot_light(studio, [lamp], [lamp], 0.22))
    job.save("button_pad", {"type": "button", "radius": 1.08 / size}, base=base, lights=light)


@item
def button_metal(job):
    """Anti-vandal push button: brushed steel, glowing ring. Frames: up, down."""
    size = 2.7
    studio = job.start(size, size, 80, 1.35)
    halo = Emitter("halo", "#6d7076", 1.7)
    rk.lathe("body", rk.round_corners([(1.08, 0), (1.08, 0.12), (0.98, 0.20), (0.80, 0.20), (0.80, 0.02)], [0, 0.05, 0.05, 0.02, 0]), rk.aluminium("body", "#c9cbd0", 0.2).spun(0.85).mat, cap_end=False)
    rk.lathe("halo", rk.round_corners([(0.80, 0.02), (0.80, 0.17), (0.70, 0.17), (0.70, 0.02)], 0.015), halo.mat, cap_end=False)
    cap = rk.lathe("cap", rk.round_corners([(0.692, 0.0), (0.692, 0.27), (0.60, 0.29), (0.02, 0.245)], [0, 0.03, 0.06, 0]), rk.aluminium("cap", "#d2d4d8", 0.2).spun(0.92).mat)
    base, light = [], []
    for down in (0, 1):
        cap.location.z = -0.12 * down
        base.append(rk.shoot_base(studio))
        light.append(rk.shoot_light(studio, [halo], [halo], 0.2))
    job.save("button_metal", {"type": "button", "radius": 1.08 / size}, base=base, lights=light)


@item
def footswitch(job):
    """Stomp switch of a guitar pedal: washer, hex nut, thread and a domed chrome plunger. Frames: up, down."""
    size = 2.7
    studio = job.start(size, size, 80, 1.4)
    steel = rk.chrome("steel", 0.12).mat
    rk.lathe("washer", rk.round_corners([(1.12, 0), (1.12, 0.05), (1.08, 0.07), (0.7, 0.07)], 0.015), rk.aluminium("washer", "#b4b7bc", 0.24).spun(0.85).mat, cap_end=False)
    rk.lathe("nut", rk.round_corners([(1.02, 0.06), (1.02, 0.28), (0.90, 0.34), (0.70, 0.34), (0.68, 0.2)], 0.025), steel, seg=144, shape=lambda t, r, z: r * math.cos(math.pi / 6) / math.cos((t % (math.pi / 3)) - math.pi / 6) if r > 0.86 else r, cap_end=False, smooth_angle=20)
    thread = [(0.70 if k % 2 else 0.665, 0.30 + 0.03 * k) for k in range(8)]
    rk.lathe("collar", thread + [(0.67, 0.54), (0.60, 0.54), (0.585, 0.20)], steel, cap_end=False)
    rk.lathe("gap", [(0.60, 0.22), (0.02, 0.22)], rk.plastic("gap", "#050505", 0.7).mat)
    dome = [(0.555, 0.05), (0.555, 0.80)] + [(0.40 + 0.155 * math.cos(math.pi / 2 * k / 10), 0.80 + 0.12 * math.sin(math.pi / 2 * k / 10)) for k in range(1, 11)]
    dome += [(0.40 * (1 - k / 8) + 0.004, 0.92 + 0.045 * (1 - (1 - k / 8) ** 2)) for k in range(1, 9)]
    plunger = rk.lathe("plunger", dome, rk.chrome("plunger", 0.07).mat, seg=128)
    base = []
    for down in (0, 1):
        plunger.location.z = -0.22 * down
        base.append(rk.shoot_base(studio))
    job.save("footswitch", {"type": "button", "radius": 1.12 / size}, base=base)


@item
def button_square(job):
    """Backlit console key with a frosted window, the 80s mixing desk kind. Frames: up, down."""
    w, h = 2.6, 1.7
    studio = job.start(w, h, 80, 1.3, 1.25)
    win = Emitter("window", "#55565b", 1.7, 0.3, core=(0.45, 0.4, 0.45), Coat_Weight=0.6)
    rk.rframe("well", 2.2, 1.3, 0.13, [(0, 0), (0.015, 0.05), (0.04, 0.055), (0.06, 0.045), (0.065, 0.0)], rk.plastic("well", "#0a0a0b", 0.4, 0.2).mat)
    key = rk.plastic("key", "#3b3d42", 0.38, 0.25)
    key.bump(key.noise((1, 1, 1), 70, 2), 0.05, 0.004)
    a = rk.rbox("key", 2.04, 1.14, 0.0, 0.30, 0.10, 0.06, key.mat, dome=-0.03, taper=0.05)
    b = rk.rbox("window", 1.30, 0.20, 0.2, 0.298, 0.09, 0.02, win.mat)
    b.location.y = 0.24
    base, light = [], []
    for down in (0, 1):
        a.location.z = b.location.z = -0.17 * down
        base.append(rk.shoot_base(studio))
        light.append(rk.shoot_light(studio, [win], [win], 0.2))
    job.save("button_square", {"type": "button", "radius": 0.42}, base=base, lights=light)


@item
def switch_toggle(job):
    """Chrome bat-handle toggle. Frames go from down (off) to up (on)."""
    w, h = 2.0, 3.6
    studio = job.start(w, h, 80, 1.5, distance=3.2)
    steel = rk.chrome("steel", 0.12).mat
    rk.lathe("washer", rk.round_corners([(0.80, 0), (0.80, 0.05), (0.76, 0.07), (0.40, 0.07)], 0.015), rk.aluminium("washer", "#aeb1b6", 0.25).spun(0.8).mat, cap_end=False)
    rk.lathe("nut", rk.round_corners([(0.66, 0.06), (0.66, 0.24), (0.58, 0.29), (0.42, 0.29), (0.40, 0.2)], 0.02), steel, seg=6 * 24, shape=lambda t, r, z: r * math.cos(math.pi / 6) / math.cos((t % (math.pi / 3)) - math.pi / 6) if r > 0.5 else r, cap_end=False, smooth_angle=20)
    rk.lathe("bush", rk.round_corners([(0.42, 0.2), (0.42, 0.42), (0.37, 0.46), (0.24, 0.46), (0.20, 0.30)], 0.02), steel, cap_end=False)
    rk.lathe("dark", [(0.3, 0.30), (0.02, 0.30)], rk.plastic("dark", "#050505", 0.7).mat)
    prof = [(0.12, -0.05), (0.12, 0.35)] + [(0.12 + 0.13 * math.sin(math.pi / 2 * k / 20), 0.35 + 1.25 * k / 20) for k in range(1, 21)]
    prof += [(0.25 * math.cos(math.pi / 2 * k / 12), 1.60 + 0.24 * math.sin(math.pi / 2 * k / 12)) for k in range(1, 12)]
    bat = rk.lathe("bat", prof, rk.chrome("bat", 0.05).mat, seg=96)
    bat.location.z = 0.25
    n = job.count(9)
    base = []
    for i in range(n):
        t = i / (n - 1)
        bat.rotation_euler = (math.radians(34 - 68 * t), 0, 0)
        base.append(rk.shoot_base(studio))
    job.save("switch_toggle", {"type": "switch", "radius": 0.42}, base=base)


@item
def switch_rocker(job):
    """Lit rocker switch. Frames: off, on."""
    w, h = 1.9, 2.9
    studio = job.start(w, h, 80, 1.45, 1.1)
    lens = Emitter("lens", "#3a3b3f", 1.15, 0.38, core=(0.55, 0.95, 0.25), Coat_Weight=0.15)
    rk.rframe("bezel", 1.52, 2.5, 0.16, [(0, 0), (0.01, 0.10), (0.04, 0.13), (0.10, 0.13), (0.13, 0.10), (0.13, 0.0)], rk.plastic("bezel", "#0f0f11", 0.25, 0.6).mat)
    rk.rbox("floor", 1.3, 2.28, 0.0, 0.01, 0.05, 0.002, rk.plastic("floor", "#030303", 0.7).mat)
    # a shallow V: pressing one end lifts the other
    prof = [(-1.09, 0.0), (-1.09, 0.33), (-1.04, 0.37), (-0.02, 0.20), (0.02, 0.20), (1.04, 0.37), (1.09, 0.33), (1.09, 0.0)]
    prof = rk.round_corners(prof, [0, 0.03, 0.05, 0.05, 0.05, 0.05, 0.03, 0], 4)
    xs = [(-0.60, -0.03), (-0.585, 0.0), (0.585, 0.0), (0.60, -0.03)]
    verts = [(x, y, z + (dz if z > 0.05 else 0)) for x, dz in xs for y, z in prof]
    m = len(prof)
    faces = [(a * m + k, (a + 1) * m + k, (a + 1) * m + k + 1, a * m + k + 1) for a in range(3) for k in range(m - 1)]
    faces += [tuple(range(m)), tuple(reversed(range(3 * m, 4 * m)))]
    rocker = rk.mesh_object("rocker", verts, faces, lens.mat)
    ink = rk.plastic("ink", "#f4f4f4", 0.4).mat
    bar = rk.rbox("bar", 0.05, 0.26, 0.0, 0.012, 0.02, 0.003, ink)
    bar.location, bar.rotation_euler = (0, 0.62, 0.304), (math.atan(0.17 / 1.02), 0, 0)
    o = rk.tube("o", [(0.11 * math.cos(rk.TAU * k / 48), 0.11 * math.sin(rk.TAU * k / 48), 0) for k in range(48)], 0.018, ink, cyclic=True)
    o.location, o.rotation_euler = (0, -0.62, 0.304), (-math.atan(0.17 / 1.02), 0, 0)
    rot = rk.rotor(rocker, bar, o)
    base, light = [], []
    for on in (0, 1):
        rot.rotation_euler = (math.radians(-9.5 if on else 9.5), 0, 0)
        rot.location.z = 0.02
        base.append(rk.shoot_base(studio))
        light.append(rk.shoot_light(studio, [lens], [lens], 0.2))
    job.save("switch_rocker", {"type": "switch", "radius": 0.42}, base=base, lights=light)


@item
def fader_cap(job):
    """Console fader cap, 1.0 x 2.1 units, white index line."""
    w, h = 1.7, 2.8
    studio = job.start(w, h, 60, 1.4, 1.2)
    # side profile along Y: ribbed ends, scooped middle
    n = 121
    ys = np.linspace(-1.05, 1.05, n)
    zs = []
    for y in ys:
        a = abs(y)
        z = 0.50 - 0.20 * math.exp(-((a / 0.42) ** 4)) * (1 - (a / 0.6) ** 2 if a < 0.6 else 0)
        z += 0.018 * math.cos(a * 62) if 0.50 < a < 0.95 else 0
        zs.append(z - (0.25 * ((a - 0.95) / 0.10) ** 2 if a > 0.95 else 0))
    xs = [(-0.52, None), (-0.47, -0.07), (-0.45, -0.02), (-0.42, 0.0), (0.42, 0.0), (0.45, -0.02), (0.47, -0.07), (0.52, None)]
    verts = [(x, y, 0.06 if dz is None else z + dz) for x, dz in xs for y, z in zip(ys, zs)]
    faces = [(a * n + k, (a + 1) * n + k, (a + 1) * n + k + 1, a * n + k + 1) for a in range(len(xs) - 1) for k in range(n - 1)]
    body = rk.plastic("body", "#2a2c31", 0.34, 0.35).mat
    rk.mesh_object("cap", verts, faces, body, 40)
    rk.rbox("under", 1.03, 2.09, 0.0, 0.10, 0.05, 0.01, body)
    rk.rbox("line", 0.86, 0.055, 0.2, 0.309, 0.01, 0.003, rk.plastic("line", "#f5f5f5", 0.4).mat)
    job.save("fader_cap", {"type": "image", "body": [1.04 / w, 2.1 / h]}, base=[rk.shoot_base(studio)])


@item
def fader_slot(job):
    """The slot the cap runs in. The middle may be stretched: only the ends carry detail."""
    w, h = 0.9, 6.0
    studio = job.start(w, h, 60, 1.6)
    rk.rframe("rim", 0.40, 5.6, 0.2, [(0, 0), (0.02, 0.035), (0.06, 0.04), (0.09, 0.02), (0.10, 0.0)], rk.aluminium("rim", "#7b7e84", 0.3).mat)
    rk.rbox("slot", 0.21, 5.41, 0.0, 0.004, 0.1, 0.001, rk.plastic("slot", "#020202", 0.8).mat)
    job.save("fader_slot", {"type": "image", "body": [0.4 / w, 5.6 / h]}, base=[rk.shoot_base(studio)])


# ------------------------------------------------------------------ lamps


@item
def led_round(job):
    """5 mm LED in a chrome bezel. The epoxy is clear grey, so the tint does all the colouring."""
    size = 2.8
    studio = job.start(size, size, 48, 1.4)
    glow = Emitter("epoxy", "#7f8186", 2.6, 0.08, core=(0.26, 0.26, 0.22), Coat_Weight=1.0)
    rk.lathe("bezel", rk.round_corners([(0.92, 0), (0.92, 0.10), (0.80, 0.22), (0.66, 0.22), (0.62, 0.04)], [0, 0.03, 0.06, 0.03, 0]), rk.chrome("bezel", 0.09).mat, cap_end=False)
    prof = [(0.62, 0.0), (0.60, 0.25)] + [(0.60 * math.cos(math.pi / 2 * k / 24), 0.25 + 0.50 * math.sin(math.pi / 2 * k / 24)) for k in range(1, 24)]
    rk.lathe("epoxy", prof, glow.mat, seg=96)
    job.save("led_round", {"type": "led", "radius": 0.62 / size}, base=[rk.shoot_base(studio)], lights=[rk.shoot_light(studio, [glow], [glow], 0.35)])


@item
def led_jewel(job):
    """Faceted pilot lamp, the amplifier kind: cut glass over a bulb in a knurled chrome collar."""
    size = 2.9
    studio = job.start(size, size, 88, 1.45)
    bulb = Emitter("bulb", "#26282c", 2.1, 0.2, core=(0.38, 0.38, 0.14), Metallic=0.8)
    rk.lathe("collar", rk.round_corners([(1.10, 0), (1.10, 0.16), (1.0, 0.26), (0.86, 0.27), (0.82, 0.08)], [0, 0.03, 0.05, 0.03, 0]), rk.chrome("collar", 0.1).mat, seg=720, shape=flutes(60, 0.02, 1, 0.03, 0.17), cap_end=False, smooth_angle=60)
    rk.lathe("reflector", [(0.83, 0.10), (0.5, 0.03), (0.02, 0.02)], bulb.mat, seg=96)
    gem("jewel", [(0.82, 0.12, 0), (0.82, 0.24, 0), (0.68, 0.48, 0.5), (0.46, 0.66, 0), (0.26, 0.74, 0.5)], 12, rk.glass("jewel", "#eef0f3", 0.0, 1.55).mat)
    job.save("led_jewel", {"type": "led", "radius": 0.82 / size}, base=[rk.shoot_base(studio)], lights=[rk.shoot_light(studio, [bulb], [bulb], 0.3)])


@item
def led_bar(job):
    """20-segment level bar. One light frame per segment, cropped by the plug-in as it likes."""
    segs = 20
    w, h = 1.5, 6.6
    studio = job.start(w, h, 60, 1.7, 1.2)
    rk.rframe("bezel", 0.96, 6.1, 0.12, [(0, 0), (0.01, 0.08), (0.04, 0.10), (0.09, 0.10), (0.11, 0.08), (0.12, 0.0)], rk.plastic("bezel", "#111113", 0.3, 0.5).mat)
    rk.rbox("floor", 0.74, 5.88, 0.0, 0.015, 0.03, 0.002, rk.plastic("floor", "#060607", 0.35, 0.4).mat)
    emitters = []
    for k in range(segs):
        e = Emitter(f"seg{k}", "#26272b", 1.5, 0.2, core=(0.28, 0.12, 0.45), Coat_Weight=0.5)
        rk.rbox("seg", 0.58, 0.205, 0.0, 0.05, 0.035, 0.012, e.mat).location.y = -2.755 + k * 0.29
        emitters.append(e)
    k = segs if job.frames is None else 3
    job.save("led_bar", {"type": "bar", "segments": segs}, base=[rk.shoot_base(studio)], lights=[rk.shoot_light(studio, emitters, [e], 0.12) for e in emitters[:k]])


# ------------------------------------------------------------------ displays

# segments a..g as (centre x, centre y, horizontal?) on a digit 1.0 wide, 1.9 high
SEGMENTS = [(0, 0.86, 1), (0.42, 0.43, 0), (0.42, -0.43, 0), (0, -0.86, 1), (-0.42, -0.43, 0), (-0.42, 0.43, 0), (0, 0, 1)]
SLANT = math.tan(math.radians(9))


@item
def seven_segment(job):
    """One digit, only the segments: put it on any dark window. Frames a b c d e f g dp. The light sprite is wider than the pitch,
    so neighbours glow onto each other when the plug-in adds them up."""
    w, h, pitch = 2.1, 2.9, 1.42
    studio = job.start(w, h, 72, 1.45, 1.5)
    studio.panel.data.materials[0] = rk.plastic("face", "#060607", 0.42, 0.0).mat
    emitters = []

    def seg(e, cx, cy, horiz, length=0.80, t=0.165):
        a, b = length / 2, t / 2
        pts = [(-a, 0), (-a + b, -b), (a - b, -b), (a, 0), (a - b, b), (-a + b, b)]
        pts = pts if horiz else [(-y, x) for x, y in pts]
        place = lambda k, z: [(cx + x * k + (cy + y * k) * SLANT, cy + y * k, z) for x, y in pts]
        rk.loft("seg", [place(1.0, 0.0), place(1.0, 0.024), place(0.94, 0.03)], e.mat, smooth_angle=0)

    for i, (cx, cy, horiz) in enumerate(SEGMENTS):
        e = Emitter(f"seg{i}", "#202024", 1.45, 0.35)
        seg(e, cx, cy, horiz)
        emitters.append(e)
    dp = Emitter("dp", "#202024", 1.45, 0.35)
    rk.lathe("dp", [(0.10, 0.0), (0.10, 0.024), (0.092, 0.03)], dp.mat, seg=40).location = (0.60, -0.90, 0)
    emitters.append(dp)
    base = [rk.shoot_base(studio, panel="hidden")]
    lights = [rk.shoot_light(studio, emitters, [e], 0.2) for e in emitters]
    job.save("seven_segment", {"type": "segments", "pitch": pitch / w}, base=base, lights=lights)


def stroke(*parts):
    """Join arcs and points. ('a', cx, cy, rx, ry, from, to) in degrees, or (x, y)."""
    pts = []
    for p in parts:
        if p[0] == "a":
            _, cx, cy, rx, ry, a0, a1 = p
            steps = max(6, int(abs(a1 - a0) / 7))
            pts += [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * k / steps)), cy + ry * math.sin(math.radians(a0 + (a1 - a0) * k / steps))) for k in range(steps + 1)]
        else:
            pts.append(p)
    return pts


CATHODES = {
    "0": [stroke(("a", 0, 0, 0.36, 0.72, 90, 450))],
    "1": [stroke((-0.14, 0.52), (0.02, 0.72), (0.02, -0.72))],
    "2": [stroke(("a", 0, 0.37, 0.35, 0.35, 165, -28), (-0.36, -0.72), (0.37, -0.72))],
    "3": [stroke((-0.32, 0.72), (0.31, 0.72), (-0.02, 0.16), ("a", -0.02, -0.28, 0.37, 0.44, 90, -150))],
    "4": [stroke((0.16, -0.72), (0.16, 0.72), (-0.38, -0.28), (0.38, -0.28))],
    "5": [stroke((0.31, 0.72), (-0.25, 0.72), (-0.31, 0.08), ("a", -0.01, -0.26, 0.37, 0.46, 128, -148))],
    "6": [stroke((0.17, 0.72), (-0.27, 0.0), ("a", 0, -0.32, 0.36, 0.40, 155, 515))],
    "7": [stroke((-0.35, 0.72), (0.35, 0.72), (-0.10, -0.72))],
    "8": [stroke(("a", 0, 0.37, 0.29, 0.35, -90, 270)), stroke(("a", 0, -0.35, 0.36, 0.37, 90, 450))],
    "9": [stroke((-0.17, -0.72), (0.27, 0.0), ("a", 0, 0.32, 0.36, 0.40, -25, 335))],
}


@item
def nixie(job):
    """A nixie tube seen from the front: ten stacked wire cathodes behind a hex mesh, all in blown glass."""
    w, h = 2.2, 3.5
    studio = job.start(w, h, 88, 1.55, 1.1, distance=6)
    studio.lamps[2].data.energy *= 0.12  # its reflection would sit right on the digits
    studio.lamps[1].data.energy *= 0.5
    # the tube lies in a dark, brass-rimmed recess
    rk.rframe("rim", 1.66, 2.86, 0.82, [(0, 0), (0.01, 0.10), (0.04, 0.13), (0.08, 0.13), (0.10, 0.10), (0.11, -0.2)], rk.Mat("rim", "#c08a3a", 0.22, 1.0).mat)
    rk.rbox("back", 1.5, 2.7, 0.0, 0.012, 0.74, 0.002, rk.plastic("back", "#0a0806", 0.35, 0.3).mat)
    # envelope: a capsule along Y, thin wall
    def capsule(r, name, mat):
        prof = [(r * math.sin(math.pi / 2 * k / 20), -1.22 + r * 0.55 * (1 - math.cos(math.pi / 2 * k / 20))) for k in range(1, 21)]
        prof += [(r, -0.4), (r, 0.5)]
        prof += [(r * math.cos(math.pi / 2 * k / 20), 0.55 + r * 0.95 * math.sin(math.pi / 2 * k / 20)) for k in range(1, 20)]
        prof += [(0.07, 0.55 + r * 0.98), (0.05, 0.55 + r * 1.08), (0.015, 0.55 + r * 1.12)]
        ob = rk.lathe(name, prof, mat, seg=128, cap_end=True, smooth_angle=60)
        ob.rotation_euler, ob.location = (-math.pi / 2, 0, 0), (0, 0, 0.72)
        return ob

    g = rk.glass("envelope", "#f7f4ee", 0.0, 1.45).mat
    capsule(0.66, "outer", g)
    inner = capsule(0.625, "inner", rk.glass("vacuum", "#ffffff", 0.0, 1 / 1.45).mat)
    inner.scale = (1, 1, 0.985)
    wire = rk.Mat("wire", "#6d655c", 0.35, 1.0).mat
    emitters, wires = [], []
    # back to front in the order real tubes use, so no digit hides behind a look-alike
    order = "1 6 2 7 5 0 4 9 8 3".split()
    for depth, d in enumerate(order):
        e = Emitter(f"cathode{d}", "#4b4640", 9.0, 0.3, Metallic=0.9)
        for pts in CATHODES[d]:
            closed = (pts[0][0] - pts[-1][0]) ** 2 + (pts[0][1] - pts[-1][1]) ** 2 < 1e-4
            wires.append((d, rk.tube("cathode", [(x, y * 0.80 + 0.02, 0.56 + depth * 0.034) for x, y in (pts[:-1] if closed else pts)], 0.028, e.mat, cyclic=closed)))
        emitters.append((d, e))
    # anode mesh in front, frame posts, ceramic spacers
    for cx in range(-6, 7):
        for cy in range(-9, 10):
            x, y = cx * 0.0866 * 1.0, cy * 0.1 + (0.05 if cx % 2 else 0)
            if abs(x) < 0.47 and abs(y) < 0.76:
                hexa = [(x + 0.0577 * math.cos(math.pi / 3 * k), y + 0.0577 * math.sin(math.pi / 3 * k), 0.95) for k in range(6)]
                rk.tube("mesh", hexa, 0.0016, wire, cyclic=True, resolution=1)
    for x in (-0.50, 0.50):
        rk.tube("post", [(x, -0.95, 0.72), (x, 0.80, 0.72)], 0.016, wire)
    ceramic = rk.plastic("ceramic", "#cfc8ba", 0.6).mat
    for y in (-0.86, 0.80):
        rk.rbox("spacer", 1.02, 0.06, 0.52, 0.96, 0.02, 0.01, ceramic, cy=y)
    for x in np.linspace(-0.34, 0.34, 7):
        rk.tube("pin", [(x, -0.88, 0.72), (x * 0.9, -1.16, 0.70)], 0.012, wire)
    base = [rk.shoot_base(studio, fade=0.14)]
    by_digit = dict(emitters)
    digits = "0123456789" if job.frames is None else "038"
    lights = []
    for d in digits:
        for owner, ob in wires:  # in a real tube the cold digits in front cut the lit one into dashes: hard to read this small
            ob.hide_render = owner != d
        lights.append(rk.shoot_light(studio, [e for _, e in emitters], [by_digit[d]], 0.9))
    job.save("nixie", {"type": "digits", "digits": digits, "pitch": 1.72 / w}, base=base, lights=lights)


def display(job, name, w, h, px, lift=1.0):
    """A bezelled window. base = frame and dark floor, glass = only what the pane reflects (added on top of
    whatever the plug-in draws inside `window`)."""
    m = 0.22
    fw, fh = w + 2 * m, h + 2 * m
    studio = job.start(fw, fh, px, 1.7, 1.1)
    rim = 0.17
    metal = rk.aluminium("frame", "#494b50", 0.27)
    metal.bump(metal.noise((1.5, 60, 60), 1.0, 4), 0.04, 0.004)
    frame = rk.rframe("frame", w, h, 0.17, [(0, 0), (0.0, 0.10), (0.012, 0.128), (0.03, 0.14), (0.10, 0.14), (0.118, 0.13), (0.13, 0.10), (rim, 0.0)], metal.mat)
    floor = rk.rbox("floor", w - 2 * rim + 0.02, h - 2 * rim + 0.02, -0.02, 0.003, 0.06, 0.001, Mat("floor", (0.0012, 0.0013, 0.0015, 1), 0.9, 0.0, Specular_IOR_Level=0.1).mat)
    base = [rk.shoot_base(studio)]
    # The pane, black behind, so everything seen in it is reflection. Two shots: the studio in the bevelled
    # rim of a flat pane (thin glints), and one big soft window in a domed one (the sheen across the glass).
    black = Mat("black", (0, 0, 0, 1), 1.0, 0.0, Specular_IOR_Level=0.0).mat
    frame.data.materials[0] = black
    floor.hide_render = True
    gloss = Mat("pane", (0, 0, 0, 1), 0.05, 0.0, IOR=1.55).mat
    pw_, ph_ = w - 2 * rim + 0.03, h - 2 * rim + 0.03
    flat = rk.rbox("flat", pw_, ph_, 0.0, 0.045, 0.07, 0.03, gloss)
    studio.ambient *= 0.25
    glint = np.maximum(rk.shoot_base(studio, panel="hidden")[..., :3].mean(axis=2), 0)
    flat.hide_render = True
    rk.rbox("domed", pw_, ph_, 0.0, 0.045, 0.07, 0.022, gloss, dome=0.05)
    for lamp in studio.lamps:
        lamp.data.energy = 0
    studio.ambient = 0
    studio.area("window", (-0.22 * w, 0.8 * h + 1.0, 9.0), 260, (w * 0.9, 2.2), "#ffffff")
    refl = np.maximum(rk.shoot_base(studio, panel="hidden")[..., :3].mean(axis=2), 0)
    refl = rk.blur(refl, 0.012 * min(refl.shape)) / max(refl.max(), 1e-6)
    fall = np.linspace(1.0, 0.0, refl.shape[0])[:, None] ** 1.3
    refl = 0.075 * refl * fall + np.minimum(glint, 0.35) * 0.6
    ph, pw = refl.shape
    window = [(m + rim) / fw, (m + rim) / fh, (w - 2 * rim) / fw, (h - 2 * rim) / fh]
    x0, y0 = int(window[0] * pw), int(window[1] * ph)
    keep = np.zeros_like(refl)
    keep[y0 : ph - y0, x0 : pw - x0] = 1
    refl = rk.blur(refl, 0.8) * keep
    job.save(name, {"type": "display", "window": [round(v, 5) for v in window]}, base=base, layers={"glass": ("light", [refl])})


@item
def display_wide(job):
    display(job, "display_wide", 8.0, 2.2, 100)


@item
def display_panel(job):
    display(job, "display_panel", 5.4, 3.2, 100)


@item
def display_small(job):
    display(job, "display_small", 2.6, 1.5, 100)


VU_SCALE = [(-20, "20"), (-10, "10"), (-7, "7"), (-5, "5"), (-3, "3"), (-2, None), (-1, "1"), (0, "0"), (1, None), (2, None), (3, "3")]


VU_SWEEP = 43  # degrees either side of vertical


def vu_angle(db):
    """Needle angle in degrees from vertical, positive to the left. A VU meter moves with the voltage."""
    v = 10 ** (db / 20) / 10 ** (3 / 20)
    return VU_SWEEP - 2 * VU_SWEEP * v


@item
def vu_meter(job):
    """Backlit VU meter. base/light = case and paper, needle = strip with its shadow, glass = reflections."""
    w, h = 4.6, 3.1
    studio = job.start(w, h, 100, 1.9, 1.15)
    paper = Emitter("paper", "#8f8770", 0.62, 0.7, core=(2.1, 1.5, 0.12))
    ox, oy, R = 0.0, -1.42, 1.98
    bezel = rk.plastic("bezel", "#0e0e10", 0.24, 0.8).mat
    frame = rk.rframe("bezel", 4.24, 2.78, 0.16, [(0, 0), (0.0, 0.22), (0.02, 0.27), (0.06, 0.29), (0.14, 0.29), (0.19, 0.27), (0.21, 0.22), (0.23, 0.0)], bezel)
    face = rk.rbox("paper", 3.84, 2.38, 0.0, 0.02, 0.05, 0.001, paper.mat)
    black, red = rk.paint("ink", "#17140f").mat, rk.paint("red", "#b3170f").mat
    parts = [frame, face]

    def at(deg, r, z=0.024):
        a = math.radians(90 + deg)
        return (ox + r * math.cos(a), oy + r * math.sin(a), z)

    def arc(d0, d1, r, width, mat):
        n = 60
        verts = []
        for k in range(n + 1):
            d = d0 + (d1 - d0) * k / n
            verts += [at(d, r - width / 2), at(d, r + width / 2)]
        parts.append(rk.mesh_object("arc", verts, [(2 * k, 2 * k + 1, 2 * k + 3, 2 * k + 2) for k in range(n)], mat))

    arc(vu_angle(-20), vu_angle(0), R, 0.016, black)
    arc(vu_angle(0), vu_angle(3), R + 0.028, 0.072, red)
    for db, label in VU_SCALE:
        d, mat = vu_angle(db), red if db > 0 else black
        long = label is not None
        arc_w = 0.24 if db > 0 else 0.36
        verts = [at(d + arc_w, R), at(d - arc_w, R), at(d - arc_w, R + (0.17 if long else 0.10)), at(d + arc_w, R + (0.17 if long else 0.10))]
        parts.append(rk.mesh_object("tick", verts, [(0, 1, 2, 3)], mat))
        if label:
            parts.append(rk.text(label, 0.20, at(d, R + 0.29), mat, rot=math.radians(d)))
    parts.append(rk.text("VU", 0.40, (0, -0.10, 0.024), black))
    # the hub cover at the bottom hides the pivot
    hub = rk.rbox("hub", 1.5, 0.46, 0.0, 0.19, 0.16, 0.05, bezel, cy=-1.08)
    parts.append(hub)
    meta = {"type": "vu", "scaleDb": [[db, round(vu_angle(db), 3)] for db, _ in VU_SCALE], "sweep": [VU_SWEEP, -VU_SWEEP]}
    base = [rk.shoot_base(studio)]
    light = [rk.shoot_light(studio, [paper], [paper], 0.10)]

    # needle alone: the paper only catches its shadow, everything else punches a hole
    needle = rk.mesh_object("needle", [(-0.022, 0.3, 0), (0.022, 0.3, 0), (0.011, R + 0.10, 0), (-0.011, R + 0.10, 0), (0, 0.3, 0.02), (0, R + 0.10, 0.012)], [(0, 4, 5, 3), (4, 1, 2, 5), (0, 3, 2, 1)], rk.paint("needle", "#120f0c").mat, 0)
    needle.location = (ox, oy, 0.10)
    face.is_shadow_catcher = True
    for p in parts:
        if p is not face:
            p.hide_render = p.data.materials[0].name.startswith(("ink", "red"))
            p.is_holdout = True
    n = job.count(96)
    strip = []
    bpy.context.scene.cycles.samples = max(16, job.samples // 3)  # a needle and its shadow: nothing to resolve
    for i in range(n):
        needle.rotation_euler = (0, 0, math.radians(VU_SWEEP - 2 * VU_SWEEP * i / (n - 1)))
        strip.append(rk.shoot_base(studio, panel="hidden"))

    # reflections
    needle.hide_render = True
    face.is_shadow_catcher = False
    for p in parts:
        p.is_holdout = False
        p.hide_render = True
    pane = rk.rbox("pane", 3.86, 2.40, 0.1, 0.18, 0.06, 0.02, Mat("pane", (0, 0, 0, 1), 0.05, 0.0, IOR=1.5).mat, dome=0.07)
    for lamp in studio.lamps:
        lamp.data.energy = 0
    studio.ambient = 0
    studio.area("window", (-1.0, 3.4, 9.0), 190, (4.0, 2.0), "#ffffff")
    refl = np.maximum(rk.shoot_base(studio, panel="hidden")[..., :3].mean(axis=2), 0)
    refl = 0.10 * rk.blur(refl, 0.012 * min(refl.shape)) / max(refl.max(), 1e-6)
    refl = refl * np.linspace(1.0, 0.0, refl.shape[0])[:, None] ** 1.2
    ph, pw = refl.shape
    x0, y0 = int(0.41 / w * pw), int(0.39 / h * ph)
    keep = np.zeros_like(refl)
    keep[y0 : ph - y0, x0 : pw - x0] = 1
    pane.hide_render = True
    job.save("vu_meter", meta, base=base, lights=light, layers={"needle": ("base", strip), "glass": ("light", [rk.blur(refl, 1.0) * keep])})


# ------------------------------------------------------------------ panels and hardware


def panel(job, name, mat, w=6.4, h=4.0, lift=1.0):
    """A sheet of material filling the frame, 1280 x 800 pixels. Opaque; stretch or crop it."""
    studio = job.start(w, h, 200, 3.2, lift)
    size = 20
    studio.panel.data.materials[0] = mat.mat
    job.save(name, {"type": "panel"}, base=[rk.shoot_base(studio, panel="solid")])


@item
def panel_black(job):
    """Black anodised aluminium, brushed sideways."""
    m = Mat("anodised", "#202125", 0.40, 0.75)
    n = m.noise((0.7, 170, 1), 1.0, 6)
    m.rough_between(n, 0.34, 0.52).bump(n, 0.10, 0.004)
    panel(job, "panel_black", m, lift=0.9)


@item
def panel_silver(job):
    """Brushed aluminium, the 70s receiver front."""
    m = Mat("brushed", "#b9babd", 0.36, 1.0)
    n = m.noise((0.6, 190, 1), 1.0, 6)
    m.rough_between(n, 0.30, 0.50).bump(n, 0.10, 0.004)
    panel(job, "panel_silver", m, lift=0.75)


@item
def panel_powder(job):
    """Powder-coated steel in warm graphite: a fine orange-peel texture."""
    m = rk.plastic("powder", "#34363b", 0.42, 0.1)
    m.bump(m.noise((1, 1, 1), 85, 3), 0.13, 0.008)
    panel(job, "panel_powder", m)


@item
def panel_walnut(job):
    """Oiled walnut, grain running sideways."""
    m = Mat("walnut", "#5a3520", 0.4, 0.0, Coat_Weight=0.35, Coat_Roughness=0.25)
    # long lazy bands (the growth rings cut along the board), fine dark pores along the grain on top
    warp = m.noise((0.16, 0.9, 1), 1.0, 2)
    sep = m.node("ShaderNodeSeparateXYZ")
    m.link(m.node("ShaderNodeTexCoord").outputs["Object"], sep.inputs[0])
    rings = m.math("SINE", m.math("ADD", m.math("MULTIPLY", sep.outputs[1], 13.0), m.math("MULTIPLY", warp, 30.0)))
    fibre = m.noise((1.1, 95, 1), 1.0, 6)
    tone = m.noise((0.3, 5.0, 1), 1.0, 3)
    mix = m.math("ADD", m.math("MULTIPLY", rings, 0.07), m.math("ADD", m.math("MULTIPLY", fibre, 0.55), m.math("MULTIPLY", tone, 0.45)))
    ramp = m.node("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[0].color = 0.32, rk.srgb("#1f0f08")
    ramp.color_ramp.elements[1].position, ramp.color_ramp.elements[1].color = 0.72, rk.srgb("#7a4a2b")
    m.link(mix, ramp.inputs[0])
    m.link(ramp.outputs[0], m.bsdf.inputs["Base Color"])
    m.bump(fibre, 0.12, 0.006)
    panel(job, "panel_walnut", m)


@item
def screw(job):
    """Hex socket screw. Four frames at different angles, so a panel's corners don't look copied."""
    size = 2.6
    studio = job.start(size, size, 32, 1.3)
    steel = rk.aluminium("steel", "#a9acb1", 0.2).spun(0.8).mat
    hexr = lambda t, r, z: r * math.cos(math.pi / 6) / math.cos((t % (math.pi / 3)) - math.pi / 6) if r < 0.55 else r
    head = rk.lathe("head", rk.round_corners([(0.95, 0), (0.95, 0.20), (0.84, 0.32), (0.56, 0.34)], [0, 0.06, 0.05, 0]), steel, cap_end=False)
    lip = rk.lathe("socket", [(0.565, 0.34), (0.52, 0.32), (0.52, 0.06), (0.02, 0.05)], rk.aluminium("socket", "#4a4c50", 0.35).mat, seg=144, shape=hexr, smooth_angle=20)
    rot = rk.rotor(head, lip)
    base = []
    for a in (7, 24, 41, 55):
        rot.rotation_euler = (0, 0, math.radians(a))
        base.append(rk.shoot_base(studio))
    job.save("screw", {"type": "image", "body": [0.73, 0.73]}, base=base)


@item
def jack(job):
    """Quarter-inch socket with a hex nut."""
    size = 2.7
    studio = job.start(size, size, 80, 1.35)
    steel = rk.chrome("steel", 0.12).mat
    rk.lathe("washer", rk.round_corners([(1.10, 0), (1.10, 0.05), (1.06, 0.07), (0.7, 0.07)], 0.015), rk.aluminium("washer", "#b4b7bc", 0.24).spun(0.85).mat, cap_end=False)
    rk.lathe("nut", rk.round_corners([(1.0, 0.06), (1.0, 0.26), (0.88, 0.32), (0.62, 0.32), (0.60, 0.2)], 0.025), steel, seg=144, shape=lambda t, r, z: r * math.cos(math.pi / 6) / math.cos((t % (math.pi / 3)) - math.pi / 6) if r > 0.8 else r, cap_end=False, smooth_angle=20)
    rk.lathe("barrel", rk.round_corners([(0.61, 0.2), (0.61, 0.42), (0.57, 0.45), (0.42, 0.45), (0.39, 0.40), (0.39, 0.1)], 0.02), steel, cap_end=False)
    rk.lathe("hole", [(0.40, 0.11), (0.02, 0.10)], rk.plastic("hole", "#010101", 0.9).mat)
    job.save("jack", {"type": "image", "body": [0.81, 0.81]}, base=[rk.shoot_base(studio)])
