#!/usr/bin/env python3
"""Lay kit items out on one picture, unlit and lit, composited the way the JUCE module does it.
    tools/blender/contact_sheet.py ASSET_DIR OUT.png [item ...]        (needs numpy: Blender's own python has it)
"""
import glob
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import packing  # noqa: E402

TINTS = [(1.0, 0.16, 0.04), (0.10, 0.75, 1.0), (0.15, 1.0, 0.30), (1.0, 0.45, 0.06), (0.65, 0.25, 1.0)]


EYE = 1.5  # keep equal to rendered_ui::eyeAdaptation: next to a lamp the unlit parts look darker


def linear(x):
    return np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4)


def frame(sheet, info, i):
    r, c = divmod(i, info["cols"])
    w, h = info["width"], info["height"]
    return sheet[r * h : (r + 1) * h, c * w : (c + 1) * w]


def glow(rgb, light, tint, gain=1.0):
    """Add tinted light in linear space; what overshoots a channel spills into the others (a hot core turns white)."""
    add = light[..., None] * np.array(tint) * gain
    lin = linear(rgb) * (1 / (1 + EYE * light[..., None] * gain)) + add
    over = np.maximum(lin - 1, 0).sum(axis=2, keepdims=True) * 0.25
    return packing.to_srgb(np.minimum(lin + over, 1))


def cell(d, doc, state, tint, bg):
    layers = doc["layers"]
    b = layers["base"]
    n = b["frames"]
    base = frame(packing.read_png(f"{d}/{b['file']}"), b, [0, n // 2, n - 1][min(state, 2)]) / 255.0
    out = bg[: b["height"], : b["width"]] * (1 - base[..., 3:]) + base[..., :3] * base[..., 3:]
    if "light" in layers and state:
        L = layers["light"]
        sheet = packing.read_png(f"{d}/{L['file']}")
        m = L["frames"]
        lit = [min(m - 1, [0, m // 2, m - 1][state])]
        if doc["type"] == "segments":
            lit = [0, 1, 3, 4, 6] if m > 4 else [0]
        if doc["type"] == "bar":
            lit = range(m if m < 5 else m * 2 // 3)
        for k in lit:
            v = (frame(sheet, L, k) / 255.0) ** 2 * L["peak"]
            out = glow(out, v, tint)
    if "needle" in layers:
        N = layers["needle"]
        nd = frame(packing.read_png(f"{d}/{N['file']}"), N, [0, N["frames"] // 2, N["frames"] - 1][state]) / 255.0
        out = out * (1 - nd[..., 3:]) + nd[..., :3] * nd[..., 3:]
    if "glass" in layers:
        G = layers["glass"]
        out = glow(out, (frame(packing.read_png(f"{d}/{G['file']}"), G, 0) / 255.0) ** 2 * G["peak"], (1, 1, 1))
    return out


def main():
    d, dest, only = sys.argv[1], sys.argv[2], sys.argv[3:]
    docs = [json.load(open(p)) for p in sorted(glob.glob(f"{d}/*.json"))]
    docs = [x for x in docs if (x["name"] in only if only else x["type"] != "panel")]
    width, x, y, row_h, placed = 1800, 0, 0, 0, []
    for i, doc in enumerate(docs):
        b = doc["layers"]["base"]
        states = [0, 1, 2] if b["frames"] > 2 or "needle" in doc["layers"] else [0, 1] if len(doc["layers"]) > 1 else [0]
        for s in states:
            if x + b["width"] > width:
                x, y, row_h = 0, y + row_h, 0
            placed.append((doc, s, x, y, TINTS[i % len(TINTS)]))
            x, row_h = x + b["width"], max(row_h, b["height"])
    bg = np.empty((y + row_h, width, 3))
    ramp = np.linspace(0.26, 0.17, len(bg))[:, None, None]
    bg[:] = ramp * np.array([1.0, 1.01, 1.05])
    for doc, s, px, py, tint in placed:
        b = doc["layers"]["base"]
        spot = bg[py : py + b["height"], px : px + b["width"]]
        spot[:] = cell(d, doc, s, tint, spot)
    out = np.dstack([bg, np.ones(bg.shape[:2])])
    packing.write_png(dest, np.round(np.clip(out, 0, 1) * 255).astype(np.uint8))
    print(os.path.abspath(dest), out.shape[1], "x", out.shape[0])


main()
