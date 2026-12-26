"""Offline bullet-column, correspondence, and multi-phase trajectory analysis (Stage 2C).

Reads motion.csv captures produced by tools/smooth/capture.py without recompiling or
using the GPU. Tracks objects strictly by (stage, pool, slot, generation), computes
logic displacement and trajectory geometry from (x, y), and inspects render positions
(draw_x, draw_y) across multi-phase captures (e.g. phases 0, 64, 128, 192, 256).

Important notes:
- A fixed-phase capture (e.g. round-128) is a 56 Hz logic-frame sequence sampled at one
  fixed interpolation phase, NOT a 240 Hz display recording.
- R = (v * dt_display) / d near an integer or half-integer marks a temporal-aliasing
  candidate only; it is NOT a measured ghosting rate.
"""
import argparse
from collections import defaultdict
import csv
import json
import math
from pathlib import Path
import statistics

LOGIC_HZ = 56.0
DEFAULT_DISPLAY_HZ = (56.0, 120.0, 144.0, 240.0)


def pattern_family(pool, pattern):
    """Group animation-alternating cels of the same logical projectile type."""
    if pool == "pellet":
        return "pellet"
    if pool == "orb":
        return "orb"
    if pool == "shot":
        if pattern in (28, 29):
            return "shot_reimu_amulet"
        if pattern in (30, 31):
            return "shot_reimu_homing"
        if 40 <= pattern <= 43:
            return "shot_hit"
        return f"shot_{pattern // 2}"
    if pool == "enemy":
        if 76 <= pattern < 92:
            return "enemy_dir_76"
        if 92 <= pattern < 108:
            return "enemy_dir_92"
        return f"enemy_{pattern}"
    return f"{pool}_{pattern}"


def wrap_pi(rad):
    while rad > math.pi:
        rad -= 2.0 * math.pi
    while rad < -math.pi:
        rad += 2.0 * math.pi
    return rad


def load_motion_csv(path):
    rows = []
    with Path(path).open(newline="", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            rows.append({
                "stage": int(r["stage"]),
                "frame": int(r["frame"]),
                "phase": int(r["phase"]),
                "pool": r["pool"],
                "slot": int(r["slot"]),
                "generation": int(r["generation"]),
                "pattern": int(r["pattern"]),
                "x": float(r["x"]),
                "y": float(r["y"]),
                "draw_x": float(r["draw_x"]),
                "draw_y": float(r["draw_y"]),
            })
    return rows


def load_display_dt_from_timing_csv(path):
    """Extract median app-side swap interval (seconds) from a TH04_FRAME_LOG CSV."""
    intervals_ms = []
    with Path(path).open(newline="", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            if r.get("did_swap") == "1":
                val = float(r["present_interval_ms"])
                if val > 0.0:
                    intervals_ms.append(val)
    if not intervals_ms:
        raise ValueError(f"No positive swap intervals found in {path}")
    return statistics.median(intervals_ms) / 1000.0


def alias_distance_half_int(r_val):
    """Distance from R to the nearest positive half-integer (0.5, 1.0, 1.5, ...)."""
    if r_val <= 0.0:
        return float("inf"), 0.0
    nearest_half = max(1, round(2.0 * r_val)) * 0.5
    return abs(r_val - nearest_half), nearest_half


def analyze_single_csv(
    rows,
    display_dts_s=None,
    min_speed=0.5,
    max_angle_deg=15.0,
    max_spacing=80.0,
    max_lateral=12.0,
    alias_tol=0.12,
    top_k=10,
):
    """Analyze logic trajectories, slot reuse, bullet columns, and top inspection windows."""
    if display_dts_s is None:
        display_dts_s = {f"{int(hz)}Hz": 1.0 / hz for hz in DEFAULT_DISPLAY_HZ}

    cos_lim = math.cos(math.radians(max_angle_deg))

    # Group by strict identity (stage, pool, slot, generation) and by frame.
    by_id = defaultdict(list)
    by_frame = defaultdict(list)
    slot_gens = defaultdict(dict)  # (stage, pool, slot) -> {gen: (first_frame, last_frame, first_xy, last_xy)}
    stages = set()
    phases = set()
    frames_seen = set()

    for r in rows:
        ident = (r["stage"], r["pool"], r["slot"], r["generation"])
        by_id[ident].append(r)
        by_frame[(r["stage"], r["frame"])].append(r)
        stages.add(r["stage"])
        phases.add(r["phase"])
        frames_seen.add(r["frame"])

    # Per-object logic kinematics from (x, y).
    # step_info[(stage, frame, pool, slot, gen)] = dict(dx, dy, ds, theta, prev_x, prev_y, ...)
    step_info = {}
    pool_speeds = defaultdict(list)
    stalls = []
    turns = []
    decel_events = []
    pattern_flips = defaultdict(int)
    curvatures = []

    for ident, pts in by_id.items():
        pts.sort(key=lambda p: p["frame"])
        stage, pool, slot, gen = ident
        slot_gens[(stage, pool, slot)][gen] = (
            pts[0]["frame"],
            pts[-1]["frame"],
            (pts[0]["x"], pts[0]["y"]),
            (pts[-1]["x"], pts[-1]["y"]),
        )
        prev_ds = None
        prev_theta = None
        for idx, cur in enumerate(pts):
            if idx == 0:
                continue
            prev = pts[idx - 1]
            if cur["frame"] != prev["frame"] + 1:
                prev_ds = None
                prev_theta = None
                continue
            dx = cur["x"] - prev["x"]
            dy = cur["y"] - prev["y"]
            ds = math.hypot(dx, dy)
            pool_speeds[pool].append(ds)
            theta = math.atan2(dy, dx) if ds > 1e-6 else None

            if cur["pattern"] != prev["pattern"]:
                pattern_flips[pool] += 1

            if ds < 0.05:
                stalls.append({
                    "stage": stage, "frame": cur["frame"], "pool": pool,
                    "slot": slot, "generation": gen, "x": cur["x"], "y": cur["y"],
                })

            d_speed = (ds - prev_ds) if prev_ds is not None else 0.0
            if prev_ds is not None and prev_ds >= 2.0 and d_speed <= -0.15:
                decel_events.append({
                    "stage": stage, "frame": cur["frame"], "pool": pool,
                    "slot": slot, "generation": gen,
                    "prev_ds": prev_ds, "ds": ds, "d_speed": d_speed,
                })

            turn_deg = 0.0
            if theta is not None and prev_theta is not None and ds >= min_speed and prev_ds >= min_speed:
                turn_deg = math.degrees(abs(wrap_pi(theta - prev_theta)))
                if turn_deg >= 5.0:
                    turns.append({
                        "stage": stage, "frame": cur["frame"], "pool": pool,
                        "slot": slot, "generation": gen, "turn_deg": turn_deg, "ds": ds,
                    })

            # 3-point chord sagitta (lateral deviation of mid point from prev->next chord).
            sagitta = 0.0
            if idx + 1 < len(pts) and pts[idx + 1]["frame"] == cur["frame"] + 1:
                nxt = pts[idx + 1]
                cx = nxt["x"] - prev["x"]
                cy = nxt["y"] - prev["y"]
                clen = math.hypot(cx, cy)
                if clen > 1e-6:
                    sagitta = abs((cur["x"] - prev["x"]) * cy - (cur["y"] - prev["y"]) * cx) / clen
                    curvatures.append((sagitta, stage, cur["frame"], pool, slot, gen, ds))

            step_info[(stage, cur["frame"], pool, slot, gen)] = {
                "dx": dx,
                "dy": dy,
                "ds": ds,
                "theta": theta,
                "prev_x": prev["x"],
                "prev_y": prev["y"],
                "x": cur["x"],
                "y": cur["y"],
                "draw_x": cur["draw_x"],
                "draw_y": cur["draw_y"],
                "pattern": cur["pattern"],
                "family": pattern_family(pool, cur["pattern"]),
                "d_speed": d_speed,
                "turn_deg": turn_deg,
                "sagitta": sagitta,
                "pattern_changed": cur["pattern"] != prev["pattern"],
            }
            prev_ds = ds
            prev_theta = theta

    # Slot reuse summary.
    reused_slots = []
    for (stage, pool, slot), gens in sorted(slot_gens.items()):
        if len(gens) <= 1:
            continue
        ordered = sorted(gens.items(), key=lambda kv: kv[1][0])
        min_gap = min(
            ordered[i + 1][1][0] - ordered[i][1][1]
            for i in range(len(ordered) - 1)
        )
        reused_slots.append({
            "stage": stage, "pool": pool, "slot": slot,
            "generations": len(gens), "min_frame_gap": min_gap,
        })

    # Column neighbor matching on each (stage, frame).
    column_pairs = []
    for (stage, frame), frame_rows in sorted(by_frame.items()):
        # Group eligible moving objects by (pool, family) for fast matching.
        buckets = defaultdict(list)
        for r in frame_rows:
            key = (stage, frame, r["pool"], r["slot"], r["generation"])
            info = step_info.get(key)
            if info is None or info["ds"] < min_speed or info["theta"] is None:
                continue
            buckets[(r["pool"], info["family"])].append((r, info))

        for (pool, family), items in buckets.items():
            if len(items) < 2:
                continue
            for r_a, info_a in items:
                ux = info_a["dx"] / info_a["ds"]
                uy = info_a["dy"] / info_a["ds"]
                best = None
                for r_b, info_b in items:
                    if r_b["slot"] == r_a["slot"] and r_b["generation"] == r_a["generation"]:
                        continue
                    # Direction similarity.
                    cos_ang = (info_a["dx"] * info_b["dx"] + info_a["dy"] * info_b["dy"]) / (
                        info_a["ds"] * info_b["ds"]
                    )
                    if cos_ang < cos_lim:
                        continue
                    rx = r_b["x"] - r_a["x"]
                    ry = r_b["y"] - r_a["y"]
                    s_long = rx * ux + ry * uy
                    if s_long <= 0.5 or s_long > max_spacing:
                        continue
                    s_lat = abs(-rx * uy + ry * ux)
                    if s_lat > max_lateral:
                        continue
                    if best is None or s_long < best[0]:
                        best = (s_long, s_lat, cos_ang, r_b, info_b)
                if best is None:
                    continue
                s_long, s_lat, cos_ang, r_b, info_b = best
                same_dist = info_a["ds"]
                cross_dist = math.hypot(r_a["x"] - info_b["prev_x"], r_a["y"] - info_b["prev_y"])
                cross_ratio = cross_dist / same_dist if same_dist > 1e-6 else float("inf")
                # Require longitudinal alignment (not side-by-side ring fronts) before computing
                # along-track temporal-aliasing R = v * dt / d_long.
                is_longitudinal_column = (s_long >= 2.0) and (s_lat <= max(2.5, 0.5 * s_long)) and (s_lat <= 6.0)

                r_by_dt = {}
                alias_hits = []
                for label, dt_s in display_dts_s.items():
                    r_val = (same_dist * LOGIC_HZ * dt_s) / s_long
                    dist_half, target_half = alias_distance_half_int(r_val)
                    r_by_dt[label] = round(r_val, 4)
                    if is_longitudinal_column and r_val >= 0.35 and dist_half <= alias_tol:
                        alias_hits.append({
                            "rate": label,
                            "R": round(r_val, 4),
                            "nearest_half_int": target_half,
                            "err": round(dist_half, 4),
                        })

                column_pairs.append({
                    "stage": stage,
                    "frame": frame,
                    "pool": pool,
                    "family": family,
                    "a_slot": r_a["slot"],
                    "a_gen": r_a["generation"],
                    "b_slot": r_b["slot"],
                    "b_gen": r_b["generation"],
                    "ds": round(same_dist, 4),
                    "b_ds": round(info_b["ds"], 4),
                    "d_long": round(s_long, 4),
                    "d_lat": round(s_lat, 4),
                    "longitudinal_column": is_longitudinal_column,
                    "angle_diff_deg": round(math.degrees(math.acos(max(-1.0, min(1.0, cos_ang)))), 3),
                    "same_dist": round(same_dist, 4),
                    "cross_dist": round(cross_dist, 4),
                    "cross_over_same": round(cross_ratio, 4),
                    "closer_to_neighbor_prev": is_longitudinal_column and (cross_dist < same_dist),
                    "d_speed": round(info_a["d_speed"], 4),
                    "turn_deg": round(info_a["turn_deg"], 3),
                    "pattern_changed": info_a["pattern_changed"],
                    "R": r_by_dt,
                    "alias_candidates": alias_hits,
                })

    # Build top-K worth-inspecting windows grouped by (stage, pool, family, category).
    windows = select_top_windows(column_pairs, decel_events, turns, top_k=top_k)

    # Speed and curvature summaries per pool.
    speed_summary = {}
    for pool, vals in sorted(pool_speeds.items()):
        vals_sorted = sorted(vals)
        n = len(vals_sorted)
        speed_summary[pool] = {
            "steps": n,
            "min": round(vals_sorted[0], 3),
            "p50": round(vals_sorted[n // 2], 3),
            "p90": round(vals_sorted[int(n * 0.9)], 3),
            "p99": round(vals_sorted[int(n * 0.99)], 3),
            "max": round(vals_sorted[-1], 3),
        }

    sagitta_vals = sorted(c[0] for c in curvatures)
    curvature_summary = {
        "triples": len(sagitta_vals),
        "p50_px": round(sagitta_vals[len(sagitta_vals) // 2], 4) if sagitta_vals else 0.0,
        "p95_px": round(sagitta_vals[int(len(sagitta_vals) * 0.95)], 4) if sagitta_vals else 0.0,
        "max_px": round(sagitta_vals[-1], 4) if sagitta_vals else 0.0,
    }

    closer_pairs = [p for p in column_pairs if p["closer_to_neighbor_prev"]]
    alias_pair_count = sum(1 for p in column_pairs if p["alias_candidates"])

    return {
        "meta": {
            "stages": sorted(stages),
            "phases": sorted(phases),
            "frame_min": min(frames_seen) if frames_seen else None,
            "frame_max": max(frames_seen) if frames_seen else None,
            "frame_count": len(frames_seen),
            "row_count": len(rows),
            "unique_objects": len(by_id),
            "display_dts_ms": {k: round(v * 1000.0, 4) for k, v in display_dts_s.items()},
            "note": "Fixed-phase motion.csv is a 56 Hz logic sequence, not a 240 Hz display capture; R near integer/half-integer is a candidate only.",
        },
        "speed_summary": speed_summary,
        "curvature_summary": curvature_summary,
        "pattern_flips": dict(pattern_flips),
        "slot_reuse": {
            "reused_slot_count": len(reused_slots),
            "min_frame_gap": min((s["min_frame_gap"] for s in reused_slots), default=None),
            "examples": reused_slots[:10],
        },
        "anomalies": {
            "stall_count": len(stalls),
            "turn_ge_5deg_count": len(turns),
            "decel_step_count": len(decel_events),
        },
        "columns": {
            "total_pairs": len(column_pairs),
            "closer_to_neighbor_prev_count": len(closer_pairs),
            "alias_candidate_pair_count": alias_pair_count,
            "min_cross_over_same": round(min((p["cross_over_same"] for p in column_pairs), default=0.0), 4),
        },
        "top_windows": windows,
    }


def select_top_windows(column_pairs, decel_events, turns, top_k=10):
    """Group notable frames into contiguous inspection windows and rank up to top_k."""
    # Bucket events by (stage, pool, family, category, frame).
    frame_buckets = defaultdict(list)

    for p in column_pairs:
        tags = []
        score = 0.0
        if p["closer_to_neighbor_prev"]:
            tags.append("cross_closer_than_same")
            score += 5.0 * (1.0 - min(p["cross_over_same"], 1.0)) + 2.0
        if p["alias_candidates"]:
            best_hit = min(p["alias_candidates"], key=lambda h: h["err"])
            tags.append(f"alias_{best_hit['rate']}_R~{best_hit['nearest_half_int']}")
            score += 3.0 * (1.0 - best_hit["err"] / 0.15)
        if p["d_long"] <= 14.0 and p["d_lat"] >= 1.0:
            tags.append("tight_noncollinear")
            score += 1.5 * (1.0 - p["d_long"] / 16.0)
        if p["ds"] >= 6.0 and p["pattern_changed"]:
            tags.append("fast_pattern_flip")
            score += 1.5
        if p["d_speed"] <= -0.15:
            tags.append("decelerating_column")
            score += 2.0
        if not tags:
            continue

        # Primary category determines grouping so different phenomena don't collapse together.
        if p["closer_to_neighbor_prev"]:
            cat = "cross_mispair"
        elif p["alias_candidates"]:
            cat = "alias_candidate"
        elif p["d_speed"] <= -0.15:
            cat = "decel_column"
        elif p["ds"] >= 6.0 and p["pattern_changed"]:
            cat = "fast_anim_column"
        else:
            cat = "tight_noncollinear"

        frame_buckets[(p["stage"], p["pool"], p["family"], cat)].append((p["frame"], score, tags, p))

    # Merge contiguous frames (gap <= 6 frames) into windows of up to 32 frames.
    candidates = []
    for (stage, pool, family, cat), events in frame_buckets.items():
        events.sort(key=lambda e: e[0])
        groups = []
        cur_group = []
        for ev in events:
            if not cur_group or (ev[0] - cur_group[-1][0] <= 6 and ev[0] - cur_group[0][0] < 32):
                cur_group.append(ev)
            else:
                groups.append(cur_group)
                cur_group = [ev]
        if cur_group:
            groups.append(cur_group)

        for grp in groups:
            f0 = grp[0][0]
            f1 = grp[-1][0]
            peak_ev = max(grp, key=lambda e: e[1])
            peak = peak_ev[3]
            total_score = sum(e[1] for e in grp)
            mean_ds = statistics.mean(e[3]["ds"] for e in grp)
            mean_d = statistics.mean(e[3]["d_long"] for e in grp)
            mean_lat = statistics.mean(e[3]["d_lat"] for e in grp)
            min_ratio = min(e[3]["cross_over_same"] for e in grp)
            distinct_frames = len({e[0] for e in grp})

            reasons = []
            if cat == "cross_mispair":
                reasons.append(
                    f"neighbor prev-frame distance smaller than own step (min cross/same={min_ratio:.3f}, "
                    f"cross={peak['cross_dist']:.2f}px vs ds={peak['ds']:.2f}px)"
                )
            elif cat == "alias_candidate":
                hits = ", ".join(
                    f"{h['rate']}: R={h['R']:.2f} (~{h['nearest_half_int']})"
                    for h in peak["alias_candidates"]
                )
                reasons.append(f"display-rate R near integer/half-integer candidate ({hits})")
            elif cat == "decel_column":
                reasons.append(f"decelerating column (d_speed={peak['d_speed']:.2f}px/f, mean ds={mean_ds:.2f}px/f)")
            elif cat == "fast_anim_column":
                reasons.append(f"fast column ({mean_ds:.2f}px/f) with per-frame pattern flip")
            else:
                reasons.append(
                    f"tight non-collinear spacing (mean d={mean_d:.2f}px, lat={mean_lat:.2f}px, ds={mean_ds:.2f}px/f)"
                )

            candidates.append({
                "stage": stage,
                "frame_start": f0,
                "frame_end": f1,
                "active_frames": distinct_frames,
                "pool": pool,
                "family": family,
                "category": cat,
                "pair_events": len(grp),
                "score": round(total_score, 3),
                "mean_ds_px": round(mean_ds, 3),
                "mean_d_long_px": round(mean_d, 3),
                "mean_d_lat_px": round(mean_lat, 3),
                "min_cross_over_same": round(min_ratio, 4),
                "peak_frame": peak["frame"],
                "peak_pair": {
                    "a": [peak["a_slot"], peak["a_gen"]],
                    "b": [peak["b_slot"], peak["b_gen"]],
                    "ds": peak["ds"],
                    "d_long": peak["d_long"],
                    "d_lat": peak["d_lat"],
                    "cross_dist": peak["cross_dist"],
                    "R": peak["R"],
                },
                "reason": "; ".join(reasons),
            })

    # Rank deterministically by category priority + score, keeping diverse top_k.
    cat_weight = {
        "cross_mispair": 4.0,
        "alias_candidate": 3.0,
        "decel_column": 2.5,
        "fast_anim_column": 2.0,
        "tight_noncollinear": 1.0,
    }
    def window_rank(w):
        fam_weight = 0.25 if w["family"] == "shot_hit" else 1.0
        return (
            -cat_weight.get(w["category"], 1.0) * fam_weight * math.log1p(w["score"]),
            w["stage"], w["frame_start"], w["pool"],
        )
    candidates.sort(key=window_rank)

    # Select up to top_k while avoiding identical (stage, pool, family, overlapping range) duplicates.
    selected = []
    for cand in candidates:
        dup = False
        for s in selected:
            if (
                s["stage"] == cand["stage"]
                and s["pool"] == cand["pool"]
                and s["family"] == cand["family"]
                and s["category"] == cand["category"]
                and not (cand["frame_end"] < s["frame_start"] or cand["frame_start"] > s["frame_end"])
            ):
                dup = True
                break
        if not dup:
            selected.append(cand)
        if len(selected) >= top_k:
            break
    return selected


def analyze_multiphase(capture_dir, mode="round", phases=(0, 64, 128, 192, 256)):
    """Inspect slot reuse, render-position interpolation, stalls, turns, and cross-phase mis-pairing."""
    root = Path(capture_dir)
    by_phase = {}
    for ph in phases:
        p = root / f"{mode}-{ph}" / "motion.csv"
        if p.exists():
            by_phase[ph] = load_motion_csv(p)
    present_phases = sorted(by_phase.keys())
    if len(present_phases) < 2:
        raise ValueError(f"Need at least 2 phase folders under {root} for mode '{mode}', found {present_phases}")

    # Index by (stage, frame, pool, slot, generation) -> {phase: row}
    indexed = defaultdict(dict)
    slot_history = defaultdict(dict)  # (stage, pool, slot) -> {gen: (first_f, last_f, last_xy)}
    for ph, rows in by_phase.items():
        for r in rows:
            key = (r["stage"], r["frame"], r["pool"], r["slot"], r["generation"])
            indexed[key][ph] = r
            if ph == present_phases[0]:
                sk = (r["stage"], r["pool"], r["slot"])
                g = r["generation"]
                if g not in slot_history[sk]:
                    slot_history[sk][g] = [r["frame"], r["frame"], (r["x"], r["y"]), (r["x"], r["y"])]
                else:
                    rec = slot_history[sk][g]
                    if r["frame"] < rec[0]:
                        rec[0] = r["frame"]
                        rec[2] = (r["x"], r["y"])
                    if r["frame"] > rec[1]:
                        rec[1] = r["frame"]
                        rec[3] = (r["x"], r["y"])

    # Also build per-object logic displacement from phase 0 (logic x, y are identical across phases).
    tracks = defaultdict(list)
    for r in by_phase[present_phases[0]]:
        tracks[(r["stage"], r["pool"], r["slot"], r["generation"])].append(r)
    logic_vel = {}
    logic_turns = []
    for ident, pts in tracks.items():
        pts.sort(key=lambda p: p["frame"])
        prev_th = None
        prev_ds = None
        for i in range(1, len(pts)):
            if pts[i]["frame"] != pts[i - 1]["frame"] + 1:
                prev_th = None
                prev_ds = None
                continue
            dx = pts[i]["x"] - pts[i - 1]["x"]
            dy = pts[i]["y"] - pts[i - 1]["y"]
            ds = math.hypot(dx, dy)
            th = math.atan2(dy, dx) if ds > 1e-6 else None
            logic_vel[(ident[0], pts[i]["frame"], ident[1], ident[2], ident[3])] = (dx, dy, ds, pts[i - 1]["x"], pts[i - 1]["y"])
            if th is not None and prev_th is not None and ds >= 0.5 and prev_ds >= 0.5:
                ang = math.degrees(abs(wrap_pi(th - prev_th)))
                if ang >= 5.0:
                    logic_turns.append({
                        "stage": ident[0], "frame": pts[i]["frame"], "pool": ident[1],
                        "slot": ident[2], "generation": ident[3], "turn_deg": round(ang, 3), "ds": round(ds, 3),
                    })
            prev_th = th
            prev_ds = ds

    # Check every object-frame across all present phases.
    frozen_moving_draws = []
    non_monotonic_draws = []
    quant_step_uneven = defaultdict(list)
    reuse_leak_suspects = []
    identity_mismatches = 0

    # Map reused slot -> previous generation info
    prev_gen_for = {}
    reused_slot_count = 0
    for (stage, pool, slot), gens in slot_history.items():
        if len(gens) > 1:
            reused_slot_count += 1
        ordered = sorted(gens.items(), key=lambda kv: kv[1][0])
        for i in range(1, len(ordered)):
            prev_g, prev_rec = ordered[i - 1]
            cur_g, cur_rec = ordered[i]
            prev_gen_for[(stage, pool, slot, cur_g)] = (prev_g, prev_rec[1], prev_rec[3], cur_rec[0])

    for key, ph_map in sorted(indexed.items()):
        if len(ph_map) != len(present_phases):
            identity_mismatches += 1
            continue
        stage, frame, pool, slot, gen = key
        p0 = ph_map[present_phases[0]]
        p_end = ph_map[present_phases[-1]]
        span_x = p_end["draw_x"] - p0["draw_x"]
        span_y = p_end["draw_y"] - p0["draw_y"]
        span = math.hypot(span_x, span_y)

        lv = logic_vel.get(key)
        if lv is not None and lv[2] >= 0.5 and span < 0.01:
            frozen_moving_draws.append({
                "stage": stage, "frame": frame, "pool": pool, "slot": slot, "generation": gen,
                "logic_ds": round(lv[2], 3), "draw_span": round(span, 4),
            })

        # Slot-reuse leak check: on the very first frame of a reused generation, check if
        # phase=0 draw_x,draw_y jumped far (>64 px) or pulled toward the dead prior generation.
        rg = prev_gen_for.get((stage, pool, slot, gen))
        if rg is not None and frame == rg[3]:
            prev_g, prev_last_f, prev_last_xy, _ = rg
            # Expected draw origin at phase=256 is near (x+32, y+16); compare phase=0 pull.
            if span > 64.0:
                reuse_leak_suspects.append({
                    "stage": stage, "frame": frame, "pool": pool, "slot": slot,
                    "old_gen": prev_g, "new_gen": gen, "span": round(span, 3),
                })

        if span >= 0.5:
            ux, uy = span_x / span, span_y / span
            projs = [
                (ph_map[ph]["draw_x"] - p0["draw_x"]) * ux + (ph_map[ph]["draw_y"] - p0["draw_y"]) * uy
                for ph in present_phases
            ]
            steps = [projs[i + 1] - projs[i] for i in range(len(projs) - 1)]
            if any(s < -1e-4 for s in steps):
                non_monotonic_draws.append({
                    "stage": stage, "frame": frame, "pool": pool, "slot": slot, "generation": gen,
                    "steps": [round(s, 4) for s in steps],
                })
            # Measure quantization unevenness vs uniform fractional spacing.
            ph_span = present_phases[-1] - present_phases[0]
            ideal_steps = [span * (present_phases[i + 1] - present_phases[i]) / ph_span for i in range(len(steps))]
            max_dev = max(abs(a - b) for a, b in zip(steps, ideal_steps))
            quant_step_uneven[pool].append(max_dev)

    # Cross-object draw-position proximity across adjacent phases within the same frame:
    # Check if object A at phase[i+1] lands closer to object B at phase[i] than to A at phase[i].
    cross_phase_mispairs = []
    frame_objs = defaultdict(list)
    for key, ph_map in indexed.items():
        if len(ph_map) == len(present_phases):
            frame_objs[(key[0], key[1], key[2])].append((key, ph_map))

    for (stage, frame, pool), objs in sorted(frame_objs.items()):
        if len(objs) < 2:
            continue
        for i in range(len(present_phases) - 1):
            ph_a, ph_b = present_phases[i], present_phases[i + 1]
            for key_u, map_u in objs:
                u0, u1 = map_u[ph_a], map_u[ph_b]
                own_step = math.hypot(u1["draw_x"] - u0["draw_x"], u1["draw_y"] - u0["draw_y"])
                if own_step < 0.5:
                    continue
                fam_u = pattern_family(pool, u0["pattern"])
                for key_v, map_v in objs:
                    if key_v == key_u:
                        continue
                    v0 = map_v[ph_a]
                    if pattern_family(pool, v0["pattern"]) != fam_u:
                        continue
                    cross_d = math.hypot(u1["draw_x"] - v0["draw_x"], u1["draw_y"] - v0["draw_y"])
                    if cross_d < own_step:
                        cross_phase_mispairs.append({
                            "stage": stage, "frame": frame, "pool": pool,
                            "phases": [ph_a, ph_b],
                            "a": [key_u[3], key_u[4]], "b": [key_v[3], key_v[4]],
                            "own_step": round(own_step, 3),
                            "cross_dist": round(cross_d, 3),
                        })

    quant_summary = {}
    for pool, devs in sorted(quant_step_uneven.items()):
        devs.sort()
        n = len(devs)
        quant_summary[pool] = {
            "samples": n,
            "p50_dev_px": round(devs[n // 2], 4),
            "p95_dev_px": round(devs[int(n * 0.95)], 4),
            "max_dev_px": round(devs[-1], 4),
        }

    return {
        "capture_dir": str(root),
        "mode": mode,
        "phases": present_phases,
        "object_frames_checked": len(indexed),
        "identity_phase_mismatches": identity_mismatches,
        "reused_slot_count": reused_slot_count,
        "reuse_leak_suspect_count": len(reuse_leak_suspects),
        "reuse_leak_suspects": reuse_leak_suspects[:10],
        "frozen_moving_draw_count": len(frozen_moving_draws),
        "frozen_moving_draws": frozen_moving_draws[:10],
        "non_monotonic_draw_count": len(non_monotonic_draws),
        "non_monotonic_draws": non_monotonic_draws[:10],
        "quant_step_unevenness": quant_summary,
        "logic_turn_ge_5deg_count": len(logic_turns),
        "logic_turns": logic_turns[:10],
        "cross_phase_mispair_count": len(cross_phase_mispairs),
        "cross_phase_mispairs": cross_phase_mispairs[:10],
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("csv_path", type=Path, help="Path to a motion.csv file for column analysis")
    p.add_argument("--phases-dir", type=Path, help="Optional multi-phase capture directory (e.g. build/ab/rpy)")
    p.add_argument("--mode", default="round", help="Capture mode prefix inside --phases-dir (default: round)")
    p.add_argument("--timing-csv", type=Path, help="Optional TH04_FRAME_LOG CSV to supply measured median swap dt")
    p.add_argument("--refresh-hz", type=float, nargs="+", default=list(DEFAULT_DISPLAY_HZ),
                   help="Display refresh rates (Hz) used for candidate R estimation")
    p.add_argument("--top", type=int, default=10, help="Maximum inspection windows to output (default: 10)")
    p.add_argument("--out", type=Path, help="Optional JSON output path")
    p.add_argument("--summary", action="store_true", help="Print a concise human-readable summary")
    args = p.parse_args()

    display_dts = {f"{int(hz) if hz.is_integer() else hz}Hz": 1.0 / hz for hz in args.refresh_hz}
    if args.timing_csv:
        measured_dt = load_display_dt_from_timing_csv(args.timing_csv)
        display_dts[f"measured({1.0 / measured_dt:.1f}Hz)"] = measured_dt

    rows = load_motion_csv(args.csv_path)
    report = analyze_single_csv(rows, display_dts_s=display_dts, top_k=args.top)
    if args.phases_dir:
        report["multiphase"] = analyze_multiphase(args.phases_dir, mode=args.mode)

    text = json.dumps(report, indent=2, ensure_ascii=False)
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(text, encoding="utf-8")
    if args.summary or not args.out:
        if args.summary:
            m = report["meta"]
            c = report["columns"]
            print(
                f"frames={m['frame_min']}..{m['frame_max']} ({m['frame_count']}) "
                f"objs={m['unique_objects']} pairs={c['total_pairs']} "
                f"closer={c['closer_to_neighbor_prev_count']} alias={c['alias_candidate_pair_count']} "
                f"windows={len(report['top_windows'])}"
            )
            for pool, sp in report["speed_summary"].items():
                print(f"  speed[{pool}]: steps={sp['steps']} min={sp['min']} p50={sp['p50']} p90={sp['p90']} max={sp['max']}")
            curv = report["curvature_summary"]
            print(f"  curvature(sagitta): triples={curv['triples']} p50={curv['p50_px']} p95={curv['p95_px']} max={curv['max_px']}")
            for idx, w in enumerate(report["top_windows"], 1):
                pk = w["peak_pair"]
                r56 = pk["R"].get("56Hz", 0.0)
                r240 = pk["R"].get("240Hz", 0.0)
                print(
                    f"  {idx:2d}. stg={w['stage']} f={w['frame_start']}..{w['frame_end']} ({w['active_frames']}f) "
                    f"{w['pool']}/{w['family']} [{w['category']}] ev={w['pair_events']} "
                    f"mean(ds,d,lat)=({w['mean_ds_px']},{w['mean_d_long_px']},{w['mean_d_lat_px']}) "
                    f"min_c/s={w['min_cross_over_same']} peak_f={w['peak_frame']} "
                    f"peak(ds,d)=({pk['ds']},{pk['d_long']}) R56={r56} R240={r240} | {w['reason']}"
                )
            if "multiphase" in report:
                mp = report["multiphase"]
                print(
                    f"  multiphase({mp['mode']} {mp['phases']}): checked={mp['object_frames_checked']} "
                    f"reused={mp['reused_slot_count']} leaks={mp['reuse_leak_suspect_count']} "
                    f"frozen={mp['frozen_moving_draw_count']} non_mono={mp['non_monotonic_draw_count']} "
                    f"turns={mp['logic_turn_ge_5deg_count']} cross_phase={mp['cross_phase_mispair_count']}"
                )
                for pool, q in mp["quant_step_unevenness"].items():
                    print(f"    quant[{pool}]: p50={q['p50_dev_px']} p95={q['p95_dev_px']} max={q['max_dev_px']}")
        else:
            print(text)


if __name__ == "__main__":
    main()
