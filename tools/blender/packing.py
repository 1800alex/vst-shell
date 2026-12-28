"""Turn linear float renders into the atlases the JUCE module reads. Needs numpy only (no bpy), so it is unit tested.

Formats (docs/RENDERED_UI.md):
  base   8-bit RGBA PNG, sRGB, straight alpha.
  light  8-bit grey PNG holding sqrt(v / peak), v linear. `peak` is in the item's JSON.
Frames are laid out row by row, `cols` to a row.
"""

import json
import math
import os
import struct
import zlib

import numpy as np


def to_srgb(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= 0.0031308, x * 12.92, 1.055 * np.power(x, 1 / 2.4) - 0.055)


def shoulder(x, knee=0.62):
    """Leave everything below `knee` alone and roll the highlights off towards 1, so chrome keeps its shape."""
    over = np.maximum(x - knee, 0)
    span = 1 - knee
    return np.where(x <= knee, x, knee + span * (1 - np.exp(-over / span)))


def encode_base(img, exposure=1.0):
    """Linear premultiplied RGBA -> 8-bit straight sRGB RGBA."""
    a = np.clip(img[..., 3], 0, 1)
    rgb = np.maximum(img[..., :3], 0) * exposure
    straight = rgb / np.maximum(a, 1e-4)[..., None]
    # Pure shadow (no colour of its own) was measured in linear light but the host blends in sRGB:
    # convert, or every shadow comes out about twice as heavy as it was rendered.
    shadow = straight.max(axis=2) < 0.004
    a = np.where(shadow, 1 - np.power(1 - a, 1 / 2.2), a)
    a = np.where(a < 1.5 / 255, 0, a)
    out = np.concatenate([to_srgb(shoulder(straight)), a[..., None]], axis=2)
    out[a == 0] = 0
    return np.round(out * 255).astype(np.uint8)


def encode_light(img, peak):
    return np.round(np.sqrt(np.clip(img / peak, 0, 1)) * 255).astype(np.uint8)


def light_peak(frames):
    """The value stored as 255: high enough that only the hottest 0.1% of the lit pixels clip."""
    top = max(float(np.percentile(f, 99.9)) for f in frames)
    return max(round(top, 4), 1e-3)


def running_sum(frames):
    """Frame k = the first k segments lit (frame 0 is dark)."""
    out = [np.zeros_like(frames[0])]
    for f in frames:
        out.append(out[-1] + f)
    return out


def atlas(frames, cols=None):
    n = len(frames)
    h, w = frames[0].shape[:2]
    cols = cols or max(1, min(n, round(math.sqrt(n * h / w))))
    rows = math.ceil(n / cols)
    sheet = np.zeros((rows * h, cols * w, *frames[0].shape[2:]), np.uint8)
    for i, f in enumerate(frames):
        r, c = divmod(i, cols)
        sheet[r * h : (r + 1) * h, c * w : (c + 1) * w] = f
    return sheet, cols


def write_png(path, img):
    """8-bit grey or RGBA PNG with per-row filter choice."""
    ch = 1 if img.ndim == 2 else img.shape[2]
    h, w = img.shape[:2]
    raw = img.reshape(h, w * ch).astype(np.int16)
    left = np.zeros_like(raw)
    left[:, ch:] = raw[:, :-ch]
    up = np.zeros_like(raw)
    up[1:] = raw[:-1]
    ul = np.zeros_like(raw)
    ul[1:, ch:] = raw[:-1, :-ch]
    p = left + up - ul
    pa, pb, pc = abs(p - left), abs(p - up), abs(p - ul)
    paeth = np.where((pa <= pb) & (pa <= pc), left, np.where(pb <= pc, up, ul))
    options = [raw, raw - left, raw - up, raw - (left + up) // 2, raw - paeth]
    options = [(o & 255).astype(np.uint8) for o in options]
    cost = np.stack([np.minimum(o, 256 - o.astype(np.int16)).sum(axis=1) for o in options])
    best = cost.argmin(axis=0)
    rows = b"".join(bytes([best[y]]) + options[best[y]][y].tobytes() for y in range(h))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, {1: 0, 3: 2, 4: 6}[ch], 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(rows, 9)))
        f.write(chunk(b"IEND", b""))


def save_item(out_dir, name, meta, base=None, lights=None, layers=None, exposure=1.0):
    """Write <name>.png / <name>.light.png / <name>.<layer>.png and <name>.json.

    base    list of linear RGBA frames
    lights  list of linear grey frames
    layers  {name: ("base" | "light", frames)} for anything extra (a glass reflection, a needle)
    """
    os.makedirs(out_dir, exist_ok=True)
    doc = {"name": name, "scale": 2, **meta, "layers": {}}
    todo = {}
    if base:
        todo["base"] = ("base", base)
    if lights:
        todo["light"] = ("light", lights)
    todo.update(layers or {})
    for layer, (kind, frames) in todo.items():
        h, w = frames[0].shape[:2]
        info = {"kind": kind, "file": f"{name}.png" if layer == "base" else f"{name}.{layer}.png"}
        if kind == "light":
            peak = light_peak(frames)
            info["peak"] = peak
            enc = [encode_light(f, peak) for f in frames]
        else:
            enc = [encode_base(f, exposure) for f in frames]
        sheet, cols = atlas(enc)
        write_png(os.path.join(out_dir, info["file"]), sheet)
        doc["layers"][layer] = {**info, "width": w, "height": h, "frames": len(frames), "cols": cols}
    with open(os.path.join(out_dir, f"{name}.json"), "w") as f:
        json.dump(doc, f, indent=2)
        f.write("\n")
    return doc


def read_png(path):
    """Read back what write_png wrote (8-bit grey, RGB or RGBA, not interlaced). For tests and contact sheets."""
    with open(path, "rb") as f:
        data = f.read()
    pos, idat = 8, b""
    while pos < len(data):
        n, tag = struct.unpack(">I4s", data[pos : pos + 8])
        body = data[pos + 8 : pos + 8 + n]
        if tag == b"IHDR":
            w, h, _, kind = struct.unpack(">IIBB", body[:10])
        elif tag == b"IDAT":
            idat += body
        pos += 12 + n
    ch = {0: 1, 2: 3, 6: 4}[kind]
    raw = np.frombuffer(zlib.decompress(idat), np.uint8).reshape(h, w * ch + 1)
    out = np.zeros((h, w * ch), np.uint8)
    prev = np.zeros(w * ch, np.uint8)
    for y in range(h):
        f, line = raw[y, 0], raw[y, 1:]
        if f == 2:
            line = line + prev
        elif f in (1, 3, 4):
            cur, up = bytearray(line.tobytes()), prev.tobytes()
            for i in range(len(cur)):
                a = cur[i - ch] if i >= ch else 0
                b = up[i]
                c = up[i - ch] if i >= ch else 0
                if f == 1:
                    p = a
                elif f == 3:
                    p = (a + b) // 2
                else:
                    e = a + b - c
                    pa, pb, pc = abs(e - a), abs(e - b), abs(e - c)
                    p = a if pa <= pb and pa <= pc else b if pb <= pc else c
                cur[i] = (cur[i] + p) & 255
            line = np.frombuffer(bytes(cur), np.uint8)
        out[y] = line
        prev = out[y]
    return out.reshape(h, w, ch) if ch > 1 else out.reshape(h, w)
