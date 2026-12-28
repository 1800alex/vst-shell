"""Entry point inside Blender. Use tools/blender/render.sh, which starts several of these at once.

    blender -b --factory-startup -P tools/blender/render.py -- --out DIR [--item NAME]... [--samples N]
            [--frames N] [--scale F] [--threads N] [--blend FILE] | --list
"""

import argparse
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import bpy  # noqa: E402
import items  # noqa: E402

ap = argparse.ArgumentParser()
ap.add_argument("--item", action="append")
ap.add_argument("--out", default="resources/rendered")
ap.add_argument("--samples", type=int, default=64)
ap.add_argument("--frames", type=int, help="cap the length of filmstrips (previews)")
ap.add_argument("--scale", type=float, default=1.0, help="resolution factor (previews)")
ap.add_argument("--threads", type=int, default=0)
ap.add_argument("--blend", help="also save the scene, to open it in Blender")
ap.add_argument("--list", action="store_true")
a = ap.parse_args(sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else [])

if a.list:
    print("\n".join("ITEM " + n for n in items.ITEMS))
    sys.exit()

for name in a.item or items.ITEMS:
    t = time.time()
    items.ITEMS[name](items.Job(a.out, a.samples, a.frames, a.scale, a.threads))
    if a.blend:
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(a.blend))
    print(f"DONE {name} {time.time() - t:.1f}s", flush=True)
