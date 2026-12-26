"""Synthetic fixture unit tests for tools/smooth/analyze_sprites.py (Stage 2D)."""
from pathlib import Path
import struct
import sys
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyze_sprites as asp


def build_synthetic_bft(cels, palette_rgb, clear_color=0):
    """Encode synthetic indexed cels into a valid BFNT binary with ID 0x10 clear_color."""
    h, w = cels[0].shape
    # Extended header: [id=0x10, pad=0, pad=0, clear_color] -> 4 bytes.
    ext = bytes([0x10, 0, 0, clear_color & 0x0F])
    header = bytearray(32)
    header[0:5] = b"BFNT\x1a"
    header[5] = 0x80 | 3  # 4-bit with embedded palette
    struct.pack_into("<HHHH", header, 8, w, h, 0, len(cels) - 1)
    struct.pack_into("<HH", header, 28, len(ext), len(ext))
    # BFNT palette order is B, R, G.
    pal_bytes = bytearray()
    for r, g, b in palette_rgb:
        pal_bytes.extend([b, r, g])
    pix_bytes = bytearray()
    for cel in cels:
        flat = cel.reshape(-1)
        for i in range(0, len(flat), 2):
            pix_bytes.append(((int(flat[i]) & 0x0F) << 4) | (int(flat[i + 1]) & 0x0F))
    return bytes(header) + ext + bytes(pal_bytes) + bytes(pix_bytes)


def make_test_palette():
    pal = np.zeros((16, 3), dtype=np.uint8)
    pal[0] = [0, 0, 0]        # transparent
    pal[1] = [51, 51, 51]     # dark shadow (Y=51)
    pal[2] = [255, 51, 51]    # red (Y~112)
    pal[3] = [255, 255, 255]  # white highlight (Y=255)
    return pal


class AnalyzeSpritesTest(unittest.TestCase):
    def test_bft_roundtrip_and_ext_clear_color(self):
        pal = make_test_palette()
        c0 = np.full((8, 8), 5, dtype=np.uint8)  # clear_color = 5
        c0[2:6, 2:6] = 2
        c0[2, 2] = 3
        blob = build_synthetic_bft([c0, np.rot90(c0, -1)], pal, clear_color=5)
        parsed = asp.parse_bft(blob)
        self.assertEqual(parsed["width"], 8)
        self.assertEqual(parsed["height"], 8)
        self.assertEqual(parsed["count"], 2)
        self.assertEqual(parsed["clear_color"], 5)
        self.assertTrue(np.array_equal(parsed["cels"][0], c0))
        self.assertTrue(np.array_equal(parsed["cels"][1], np.rot90(c0, -1)))
        self.assertTrue(np.array_equal(parsed["palette"][2], np.array([255, 51, 51], dtype=np.uint8)))

    def test_pure_90deg_rotation_gives_zero_diff(self):
        pal = make_test_palette()
        c0 = np.zeros((16, 16), dtype=np.uint8)
        # Symmetric circular mask with asymmetric rotating yin-yang interior.
        ys, xs = np.mgrid[0:16, 0:16]
        r2 = (xs - 7.5) ** 2 + (ys - 7.5) ** 2
        c0[r2 <= 36.0] = 2
        c0[(r2 <= 36.0) & (xs < 8)] = 3
        c0[4:6, 9:11] = 1
        cels = [np.rot90(c0, -k) for k in range(4)]

        g = asp.analyze_sprite_group("pure_rot", [140, 141, 142, 143], cels, 0, pal)
        for adj in g["direct_adjacent"]:
            self.assertAlmostEqual(adj["lum_step_px"] * np.sqrt(2),
                                   g["lum_center_shift"]["max_pair_dist_px"], delta=0.001)
        self.assertEqual(g["group_mask_iou"], 1.0)
        self.assertEqual(g["mask_center_shift"]["max_pair_dist_px"], 0.0)
        self.assertEqual(g["rotation_tests"]["cw"]["total_same_center_index_diff"], 0)
        self.assertEqual(g["rotation_tests"]["cw"]["total_same_center_mask_xor"], 0)
        self.assertGreater(g["rotation_tests"]["ccw"]["total_same_center_index_diff"], 0)

    def test_rotation_with_fixed_shadow_detects_shadow_mismatch(self):
        pal = make_test_palette()
        c0 = np.zeros((16, 16), dtype=np.uint8)
        ys, xs = np.mgrid[0:16, 0:16]
        r2 = (xs - 7.5) ** 2 + (ys - 7.5) ** 2
        c0[r2 <= 36.0] = 2
        c0[(r2 <= 36.0) & (xs < 8)] = 3
        # Rotate interior, then stamp a FIXED bottom-right dark shadow on every frame.
        fixed_shadow = (r2 <= 36.0) & (xs >= 11) & (ys >= 11)
        cels = []
        for k in range(4):
            ck = np.rot90(c0, -k).copy()
            ck[fixed_shadow] = 1
            cels.append(ck)

        g = asp.analyze_sprite_group("fixed_shadow", [140, 141, 142, 143], cels, 0, pal)
        self.assertEqual(g["rotation_tests"]["cw"]["total_same_center_mask_xor"], 0)
        self.assertGreater(g["rotation_tests"]["cw"]["total_same_center_index_diff"], 0)
        # Fixed shadow centroid does not move across frames!
        self.assertEqual(g["dark_center_shift"]["max_pair_dist_px"], 0.0)

    def test_offcenter_rotation_recovered_by_1px_shift(self):
        pal = make_test_palette()
        c0 = np.zeros((16, 16), dtype=np.uint8)
        # Put a 6x6 asymmetric block shifted +1 px right from center (cols 6..11, rows 5..10).
        c0[5:11, 6:12] = 2
        c0[5:8, 6:9] = 3
        # Build frames rotated around (x=8.5, y=7.5) by rotating the 6x6 sub-block in place!
        sub = c0[5:11, 6:12].copy()
        cels = []
        for k in range(4):
            ck = np.zeros((16, 16), dtype=np.uint8)
            ck[5:11, 6:12] = np.rot90(sub, -k)
            cels.append(ck)

        g = asp.analyze_sprite_group("offcenter", [140, 141, 142, 143], cels, 0, pal)
        self.assertGreater(g["rotation_tests"]["cw"]["total_same_center_index_diff"], 0)
        self.assertEqual(g["rotation_tests"]["cw"]["total_best_shift_index_diff"], 0)

    def test_alternating_amulet_detects_mask_and_lum_shift(self):
        pal = make_test_palette()
        a = np.zeros((16, 16), dtype=np.uint8)
        b = np.zeros((16, 16), dtype=np.uint8)
        a[2:14, 5:11] = 2
        a[2:5, 5:11] = 3  # bright top
        b[3:15, 5:11] = 2
        b[11:15, 5:11] = 3  # bright bottom + 1px downward shift
        g = asp.analyze_sprite_group("amulet", [28, 29], [a, b], 0, pal)
        self.assertGreater(g["direct_adjacent"][0]["mask_xor_px"], 0)
        self.assertGreater(g["mask_center_shift"]["max_pair_dist_px"], 0.5)
        self.assertGreater(g["lum_center_shift"]["max_pair_dist_px"], 1.5)


if __name__ == "__main__":
    unittest.main()
