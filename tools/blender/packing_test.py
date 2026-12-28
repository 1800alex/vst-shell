"""Atlas packing. Run with any Python that has numpy, e.g. Blender's: .tools/blender/5.2/python/bin/python3.13 tools/blender/packing_test.py"""
import json
import os
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import packing as p


class Packing(unittest.TestCase):
    def test_png_round_trip(self):
        rng = np.random.default_rng(1)
        smooth = np.add.outer(np.arange(20), np.arange(33)).astype(np.uint8)
        for img in (smooth, rng.integers(0, 256, (17, 9, 4), np.uint8), np.dstack([smooth] * 4)):
            with tempfile.TemporaryDirectory() as d:
                p.write_png(d + "/x.png", img)
                np.testing.assert_array_equal(p.read_png(d + "/x.png"), img)

    def test_light_is_stored_as_square_root_of_peak(self):
        img = np.array([[0.0, 0.5, 2.0, 5.0]])
        np.testing.assert_array_equal(p.encode_light(img, 2.0), [[0, 128, 255, 255]])

    def test_running_sum_starts_dark_and_adds_up(self):
        out = p.running_sum([np.full((2, 2), 0.25)] * 3)
        self.assertEqual([f[0, 0] for f in out], [0, 0.25, 0.5, 0.75])

    def test_base_is_straight_alpha_srgb(self):
        half_covered_grey = np.array([[[0.107, 0.107, 0.107, 0.5]]])  # 0.214 linear = sRGB 0.5
        px = p.encode_base(half_covered_grey)[0, 0]
        self.assertTrue(np.all(np.abs(px[:3].astype(int) - 127) <= 1), px)
        self.assertAlmostEqual(px[3], 128, delta=1)

    def test_shadow_alpha_is_converted_for_srgb_blending(self):
        shadow = np.array([[[0, 0, 0, 0.5]]], np.float32)  # half the light left = 0.73 in sRGB
        self.assertAlmostEqual(p.encode_base(shadow)[0, 0, 3] / 255, 1 - 0.5 ** (1 / 2.2), delta=0.005)

    def test_shoulder_keeps_mids_and_never_reaches_white(self):
        x = np.array([0.1, 0.5, 1.0, 3.0])
        y = p.shoulder(x)
        np.testing.assert_allclose(y[:2], x[:2])
        self.assertTrue(np.all(np.diff(y) > 0) and y[-1] <= 1)

    def test_atlas_places_frames_row_by_row(self):
        sheet, cols = p.atlas([np.full((2, 3), i, np.uint8) for i in range(5)], cols=2)
        self.assertEqual((sheet.shape, cols), ((6, 6), 2))
        self.assertEqual((sheet[0, 3], sheet[2, 0], sheet[4, 0]), (1, 2, 4))

    def test_item_json_describes_every_layer(self):
        with tempfile.TemporaryDirectory() as d:
            p.save_item(d, "x", {"type": "led"}, base=[np.zeros((4, 6, 4))] * 2, lights=[np.ones((4, 6))], layers={"glass": ("light", [np.ones((4, 6))])})
            with open(d + "/x.json") as f:
                doc = json.load(f)
            self.assertEqual(set(doc["layers"]), {"base", "light", "glass"})
            self.assertEqual(doc["layers"]["base"]["frames"], 2)
            self.assertEqual(doc["layers"]["light"]["peak"], 1.0)
            for layer in doc["layers"].values():
                self.assertTrue(os.path.exists(os.path.join(d, layer["file"])))


unittest.main()
