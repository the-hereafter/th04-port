"""Fixture unit tests for tools/smooth/analyze_columns.py (Stage 2C)."""
import csv
import math
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyze_columns as ac


def make_row(stage, frame, phase, pool, slot, gen, pat, x, y, draw_x=None, draw_y=None):
    if draw_x is None:
        draw_x = x + 32.0
    if draw_y is None:
        draw_y = y + 16.0
    return {
        "stage": stage, "frame": frame, "phase": phase, "pool": pool,
        "slot": slot, "generation": gen, "pattern": pat,
        "x": float(x), "y": float(y),
        "draw_x": float(draw_x), "draw_y": float(draw_y),
    }


def write_motion_csv(path, rows):
    path.parent.mkdir(parents=True, exist_ok=True)
    fields = ["stage", "frame", "phase", "pool", "slot", "generation", "pattern", "x", "y", "draw_x", "draw_y"]
    with path.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        for r in rows:
            w.writerow(r)


class AnalyzeColumnsTest(unittest.TestCase):
    def test_identity_generation_prevents_fake_slot_jump(self):
        # Slot 5 dies at frame 10 (y=350, gen=1) and is reused at frame 11 (y=40, gen=2).
        rows = [
            make_row(3, 9, 128, "pellet", 5, 1, -1, 100.0, 346.0),
            make_row(3, 10, 128, "pellet", 5, 1, -1, 100.0, 350.0),
            make_row(3, 11, 128, "pellet", 5, 2, -1, 100.0, 40.0),
            make_row(3, 12, 128, "pellet", 5, 2, -1, 100.0, 44.0),
        ]
        rep = ac.analyze_single_csv(rows)
        self.assertEqual(rep["meta"]["unique_objects"], 2)
        self.assertEqual(rep["slot_reuse"]["reused_slot_count"], 1)
        self.assertEqual(rep["slot_reuse"]["min_frame_gap"], 1)
        # Speed must be 4.0 px/frame only; never a 310 px jump across generations.
        self.assertAlmostEqual(rep["speed_summary"]["pellet"]["max"], 4.0, places=3)
        self.assertAlmostEqual(rep["speed_summary"]["pellet"]["min"], 4.0, places=3)

    def test_logic_xy_used_not_draw_xy_and_mispair_detected(self):
        # Fast vertical column: ds = 10 px/frame, longitudinal spacing d = 11 px, lateral = 0.
        # At frame f, trailing bullet A is at y_A(f), leading bullet B was at y_B(f-1) = y_A(f) + 1.
        # cross_dist = 1.0 < same_dist = 10.0 -> cross_mispair!
        # Intentionally corrupt draw_x/draw_y to integer-rounded jitter to prove logic x,y is used.
        rows = []
        for f in range(100, 110):
            y_b = 100.0 + (f - 100) * 10.0
            y_a = y_b - 11.0
            rows.append(make_row(3, f, 128, "pellet", 1, 10, -1, 150.25, y_b, draw_x=182.0, draw_y=math.floor(y_b + 16.0)))
            rows.append(make_row(3, f, 128, "pellet", 2, 11, -1, 150.25, y_a, draw_x=183.0, draw_y=math.floor(y_a + 16.0)))
        rep = ac.analyze_single_csv(rows, top_k=10)
        self.assertGreater(rep["columns"]["closer_to_neighbor_prev_count"], 0)
        self.assertAlmostEqual(rep["columns"]["min_cross_over_same"], 0.1, places=3)
        # Honest window count: only 1 distinct window exists, never padded to 10.
        self.assertEqual(len(rep["top_windows"]), 1)
        w = rep["top_windows"][0]
        self.assertEqual(w["category"], "cross_mispair")
        self.assertAlmostEqual(w["mean_ds_px"], 10.0, places=3)
        self.assertAlmostEqual(w["mean_d_long_px"], 11.0, places=3)
        self.assertAlmostEqual(w["mean_d_lat_px"], 0.0, places=3)
        self.assertAlmostEqual(w["peak_pair"]["cross_dist"], 1.0, places=3)
        self.assertAlmostEqual(w["peak_pair"]["R"]["56Hz"], 10.0 / 11.0, places=3)

    def test_decelerating_column_fast_mispair_then_slow_clear(self):
        # Two bullets launched 1 tick apart decelerating from 10 px/f down to 2 px/f,
        # maintaining 11 px spacing so cross_dist < same_dist only while fast!
        rows = []
        speeds = [10.0, 9.0, 7.5, 5.5, 4.0, 3.0, 2.0, 2.0]
        y_b = 50.0
        for idx, sp in enumerate(speeds):
            f = 200 + idx
            y_b += sp
            y_a = y_b - 11.0
            rows.append(make_row(3, f, 128, "enemy", 10, 1, 54, 192.0, y_b))
            rows.append(make_row(3, f, 128, "enemy", 11, 2, 54, 192.0, y_a))
        rep = ac.analyze_single_csv(rows)
        self.assertGreater(rep["anomalies"]["decel_step_count"], 0)
        self.assertGreater(rep["columns"]["closer_to_neighbor_prev_count"], 0)
        # Some frames are fast mispairs, later slow frames are NOT mispairs.
        self.assertLess(rep["columns"]["closer_to_neighbor_prev_count"], rep["columns"]["total_pairs"])

    def test_side_by_side_wave_not_flagged_as_longitudinal_alias(self):
        # Two pellets moving down together side-by-side (d_long=0.6 px, d_lat=4.5 px):
        # must NOT be flagged as longitudinal alias_candidate or cross_mispair.
        rows = []
        for f in range(10, 20):
            y = 100.0 + (f - 10) * 4.0
            rows.append(make_row(3, f, 128, "pellet", 1, 1, -1, 150.0, y))
            rows.append(make_row(3, f, 128, "pellet", 2, 2, -1, 154.5, y + 0.6))
        rep = ac.analyze_single_csv(rows)
        self.assertEqual(rep["columns"]["closer_to_neighbor_prev_count"], 0)
        self.assertEqual(rep["columns"]["alias_candidate_pair_count"], 0)

    def test_multiphase_reuse_quantization_stall_and_turn(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            phases = (0, 64, 128, 192, 256)
            for ph in phases:
                frac = ph / 256.0
                rows = []
                # 1. Subpixel pellet moving 5.0 px/f -> uniform 1.25 px per 1/4 phase (0 quantization dev).
                for f in (10, 11, 12):
                    y = 100.0 + (f - 10) * 5.0
                    dy = (y - 5.0) + 5.0 * frac + 16.0
                    rows.append(make_row(3, f, ph, "pellet", 0, 1, -1, 100.0, y, 132.0, dy))
                # 2. Integer-snapped shot moving 5.0 px/f -> steps 1,2,1,1 (max_dev = 0.75 px!).
                for f in (10, 11, 12):
                    y = 200.0 - (f - 10) * 5.0
                    dy = math.floor(((y + 5.0) - 5.0 * frac) + 0.5) + 16.0
                    rows.append(make_row(3, f, ph, "shot", 1, 2, 28 + (f & 1), 160.0, y, 192.0, dy))
                # 3. Frozen moving bullet (logic moves 6 px, draw stays stuck across phases).
                for f in (10, 11):
                    y = 80.0 + (f - 10) * 6.0
                    rows.append(make_row(3, f, ph, "enemy", 2, 3, 54, 220.0, y, 252.0, y + 16.0))
                # 4. Turning bullet (>10 deg turn at frame 12).
                pts = [(10, 60.0, 60.0), (11, 64.0, 60.0), (12, 66.0, 64.0)]
                for i, (f, x, y) in enumerate(pts):
                    px = pts[i - 1][1] if i > 0 else x
                    py = pts[i - 1][2] if i > 0 else y
                    rows.append(make_row(3, f, ph, "pellet", 3, 4, -1, x, y,
                                         px + (x - px) * frac + 32.0, py + (y - py) * frac + 16.0))
                # 5. Reused slot 9 with a deliberate 120 px reuse leak on first frame of gen 2.
                rows.append(make_row(3, 10, ph, "pellet", 9, 1, -1, 50.0, 300.0, 82.0, 316.0))
                rows.append(make_row(3, 11, ph, "pellet", 9, 2, -1, 50.0, 100.0, 82.0,
                                     (300.0 + (100.0 - 300.0) * frac) + 16.0))
                write_motion_csv(root / f"round-{ph}" / "motion.csv", rows)

            mp = ac.analyze_multiphase(root, mode="round", phases=phases)
            self.assertEqual(mp["identity_phase_mismatches"], 0)
            self.assertEqual(mp["reused_slot_count"], 1)
            self.assertEqual(mp["reuse_leak_suspect_count"], 1)
            self.assertEqual(mp["frozen_moving_draw_count"], 1)
            self.assertGreaterEqual(mp["logic_turn_ge_5deg_count"], 1)
            self.assertAlmostEqual(mp["quant_step_unevenness"]["pellet"]["max_dev_px"], 0.0, places=4)
            self.assertAlmostEqual(mp["quant_step_unevenness"]["shot"]["max_dev_px"], 0.75, places=4)

    def test_load_display_dt_from_timing_csv(self):
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "timing.csv"
            p.write_text(
                "loop_idx,did_swap,present_interval_ms\n"
                "0,0,0.0000\n"
                "1,1,4.1600\n"
                "2,1,4.1660\n"
                "3,1,4.1720\n",
                encoding="utf-8",
            )
            dt = ac.load_display_dt_from_timing_csv(p)
            self.assertAlmostEqual(dt, 0.004166, places=6)


if __name__ == "__main__":
    unittest.main()
