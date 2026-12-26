"""Offline sprite silhouette, luminance-center, shadow, and rotation analysis (Stage 2D).

Reads TH04 BFNT/BBT/MPN entries directly from a local retail archive (read-only) and
never writes or commits sprite images. Quantifies foreground masks, mask centroids,
luminance-weighted centers, per-color/shadow distributions, and exact 90-degree
rotational equivalence around a shared center for:
  - Stage 4 Boss Reimu Yin-Yang orbs: patterns 140-143 (ST03B.BBT[0..3])
    and 144-147 (ST03B.BBT[4..7])
  - Player Reimu amulets: patterns 28-29 (MIKO16.BFT[0..1])
  - Player Reimu homing orbs: patterns 30-31 (MIKO16.BFT[2..3])

Optionally cross-checks runtime motion.csv captures to verify pattern IDs, animation
switch cadence, and orb speed/trajectory behavior.
"""
import argparse
from collections import defaultdict
import csv
import json
import math
from pathlib import Path
import struct

import numpy as np

COMPRESS_NONE = 0xF388
COMPRESS_RLE = 0x9595


def dac4_to_8(byte_val):
    """PC-98 4-bit DAC expansion matching StageResource::Palette4To8."""
    return (int(byte_val) >> 4) * 17


def load_dat_members(dat_path):
    """Parse a TH04 archive (Cth5DatFile) into {member_name: bytes}."""
    raw = Path(dat_path).read_bytes()
    if len(raw) < 16:
        raise ValueError(f"Archive too short: {dat_path}")
    ft_size, = struct.unpack_from("<H", raw, 0)
    key = raw[6]
    if 16 + ft_size > len(raw):
        raise ValueError(f"Truncated file table in {dat_path}")
    ft = bytearray(raw[16:16 + ft_size])
    for i in range(ft_size):
        ft[i] ^= key
        key = (key - ft[i]) & 0xFF

    members = {}
    for off in range(0, ft_size, 32):
        if off + 32 > ft_size or ft[off] == 0:
            break
        mode, xor_byte = struct.unpack_from("<HB", ft, off)
        name = ft[off + 3:off + 16].split(b"\x00", 1)[0].decode("ascii", "replace")
        comp_size, _, file_off = struct.unpack_from("<HHI", ft, off + 16)
        if mode not in (COMPRESS_NONE, COMPRESS_RLE) or file_off + comp_size > len(raw):
            continue
        blob = raw[file_off:file_off + comp_size]
        if mode == COMPRESS_NONE:
            members[name] = bytes(b ^ xor_byte for b in blob)
        else:
            out = bytearray()
            cur = 0
            last = 255
            first = True
            while cur != comp_size:
                nxt = blob[cur] ^ xor_byte
                cur += 1
                if nxt != last or cur == comp_size or first:
                    out.append(nxt)
                    last = nxt
                    first = False
                else:
                    run = (blob[cur] ^ xor_byte) + 1
                    cur += 1
                    out.extend([nxt] * run)
            members[name] = bytes(out)
    return members


def parse_mpn_palette(mpn_bytes):
    """Return a (16, 3) uint8 RGB palette (4-bit DAC quantized) from an MPN file."""
    if len(mpn_bytes) < 54 or mpn_bytes[:4] != b"MPTN":
        raise ValueError("Invalid MPN header")
    pal = np.zeros((16, 3), dtype=np.uint8)
    for i in range(16):
        pal[i, 0] = dac4_to_8(mpn_bytes[6 + i * 3 + 0])
        pal[i, 1] = dac4_to_8(mpn_bytes[6 + i * 3 + 1])
        pal[i, 2] = dac4_to_8(mpn_bytes[6 + i * 3 + 2])
    return pal


def parse_bft(bft_bytes):
    """Parse a BFNT/BBT file matching StageResource::LoadPatterns.

    Returns dict with width, height, count, clear_color, palette ((16,3) uint8 or None),
    and cels: list of (H, W) uint8 arrays of palette indices (row 0 = top).
    """
    if len(bft_bytes) < 32 or bft_bytes[:5] != b"BFNT\x1a" or (bft_bytes[5] & 127) != 3:
        raise ValueError("Invalid BFNT header")
    w, h, start_id, end_id = struct.unpack_from("<HHHH", bft_bytes, 8)
    count = end_id - start_id + 1
    ext_size, first_ext_len = struct.unpack_from("<HH", bft_bytes, 28)
    has_pal = (bft_bytes[5] & 128) != 0
    offset = 32 + ext_size + (48 if has_pal else 0)
    stride = (w * h) // 2
    if w <= 0 or h <= 0 or w % 2 != 0 or count <= 0 or offset + count * stride > len(bft_bytes):
        raise ValueError("Invalid BFNT dimensions or truncated pixel data")

    # Extended header chain for ID 0x10 (transparent color index, low nibble).
    clear_color = 0
    if ext_size > 0 and 32 + ext_size <= len(bft_bytes):
        ext = bft_bytes[32:32 + ext_size]
        pos = 0
        rem = ext_size
        cur_len = first_ext_len
        while rem > 0 and pos < ext_size:
            eid = ext[pos]
            pos += 1
            if eid == 0x10:
                if pos + 3 <= ext_size:
                    clear_color = ext[pos + 2] & 0x0F
                break
            if cur_len < 3 or pos + cur_len - 3 + 2 > ext_size:
                break
            pos += cur_len - 3
            next_len, = struct.unpack_from("<H", ext, pos)
            pos += 2
            if next_len == 0 or rem <= cur_len:
                break
            rem -= cur_len
            cur_len = next_len

    palette = None
    if has_pal:
        pal_raw = bft_bytes[32 + ext_size:32 + ext_size + 48]
        palette = np.zeros((16, 3), dtype=np.uint8)
        for i in range(16):
            # BFNT stores B, R, G -> convert to R, G, B with 4-bit PC-98 DAC.
            palette[i, 0] = dac4_to_8(pal_raw[i * 3 + 1])
            palette[i, 1] = dac4_to_8(pal_raw[i * 3 + 2])
            palette[i, 2] = dac4_to_8(pal_raw[i * 3 + 0])

    cels = []
    for idx in range(count):
        pix = np.frombuffer(bft_bytes, dtype=np.uint8, count=stride, offset=offset + idx * stride)
        hi = pix >> 4
        lo = pix & 0x0F
        unpacked = np.empty(w * h, dtype=np.uint8)
        unpacked[0::2] = hi
        unpacked[1::2] = lo
        cels.append(unpacked.reshape((h, w)))

    return {
        "width": w,
        "height": h,
        "count": count,
        "clear_color": clear_color,
        "palette": palette,
        "cels": cels,
    }


def palette_luminance(palette):
    """Rec.601 luminance Y in [0, 255] for each of the 16 palette entries."""
    p = palette.astype(np.float64)
    return 0.299 * p[:, 0] + 0.587 * p[:, 1] + 0.114 * p[:, 2]


def shift_array(arr, dx, dy, fill_value):
    """Shift a 2D array by (+dx right, +dy down) with out-of-bounds filled."""
    h, w = arr.shape
    out = np.full_like(arr, fill_value)
    src_x0 = max(0, -dx)
    src_x1 = min(w, w - dx)
    src_y0 = max(0, -dy)
    src_y1 = min(h, h - dy)
    if src_x0 < src_x1 and src_y0 < src_y1:
        out[src_y0 + dy:src_y1 + dy, src_x0 + dx:src_x1 + dx] = arr[src_y0:src_y1, src_x0:src_x1]
    return out


def weighted_centroid(weights):
    total = float(weights.sum())
    if total <= 0.0:
        return None
    h, w = weights.shape
    ys, xs = np.mgrid[0:h, 0:w]
    cx = float((xs * weights).sum() / total)
    cy = float((ys * weights).sum() / total)
    return [round(cx, 4), round(cy, 4)]


def frame_stats(cel, clear_color, palette, lum_table):
    """Compute foreground mask, bbox, mask centroid, luminance center, and dark/bright tiers."""
    mask = cel != clear_color
    fg_count = int(mask.sum())
    h, w = cel.shape
    if fg_count == 0:
        return {
            "fg_pixels": 0, "bbox": None, "mask_center": None, "lum_center": None,
            "mean_lum": 0.0, "colors": {}, "dark_tier": None, "bright_tier": None,
        }
    ys, xs = np.nonzero(mask)
    bbox = [int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())]
    mask_center = weighted_centroid(mask.astype(np.float64))

    lum_img = np.where(mask, lum_table[cel], 0.0)
    lum_center = weighted_centroid(lum_img)
    mean_lum = float(lum_img[mask].mean())

    colors = {}
    used_indices = sorted(int(v) for v in np.unique(cel[mask]))
    for ci in used_indices:
        cm = cel == ci
        colors[str(ci)] = {
            "rgb": [int(palette[ci, 0]), int(palette[ci, 1]), int(palette[ci, 2])],
            "lum": round(float(lum_table[ci]), 2),
            "pixels": int(cm.sum()),
            "center": weighted_centroid(cm.astype(np.float64)),
        }

    # Dark/shadow/outline tier (Y <= 96) and bright/highlight tier (Y >= 200).
    dark_mask = mask & (lum_table[cel] <= 96.0)
    bright_mask = mask & (lum_table[cel] >= 200.0)
    dark_tier = {
        "pixels": int(dark_mask.sum()),
        "center": weighted_centroid(dark_mask.astype(np.float64)),
    }
    bright_tier = {
        "pixels": int(bright_mask.sum()),
        "center": weighted_centroid(bright_mask.astype(np.float64)),
    }
    return {
        "fg_pixels": fg_count,
        "bbox": bbox,
        "mask_center": mask_center,
        "lum_center": lum_center,
        "mean_lum": round(mean_lum, 3),
        "colors": colors,
        "dark_tier": dark_tier,
        "bright_tier": bright_tier,
    }


def compare_cels(a, b, clear_color, palette, lum_table):
    """Compare two same-sized indexed cels on mask, palette index, RGB, and luminance."""
    ma = a != clear_color
    mb = b != clear_color
    union = int((ma | mb).sum())
    inter = int((ma & mb).sum())
    mask_xor = int((ma ^ mb).sum())
    idx_diff = int((a != b).sum())

    rgba_a = np.where(ma[:, :, None], palette[a], 0)
    rgba_b = np.where(mb[:, :, None], palette[b], 0)
    rgb_diff_px = int((np.any(rgba_a != rgba_b, axis=2) | (ma != mb)).sum())

    lum_a = np.where(ma, lum_table[a], 0.0)
    lum_b = np.where(mb, lum_table[b], 0.0)
    lum_abs = np.abs(lum_a - lum_b)
    lum_mae_union = float(lum_abs[ma | mb].mean()) if union > 0 else 0.0
    lum_max = float(lum_abs.max()) if lum_abs.size else 0.0

    # Compare dark/shadow masks specifically.
    da = ma & (lum_table[a] <= 96.0)
    db = mb & (lum_table[b] <= 96.0)
    dark_xor = int((da ^ db).sum())

    return {
        "mask_iou": round(inter / union, 5) if union > 0 else 1.0,
        "mask_xor_px": mask_xor,
        "index_diff_px": idx_diff,
        "rgb_diff_px": rgb_diff_px,
        "dark_xor_px": dark_xor,
        "lum_mae_on_union": round(lum_mae_union, 3),
        "lum_max_diff": round(lum_max, 2),
    }


def center_shift_summary(centers):
    pts = [c for c in centers if c is not None]
    if len(pts) < 2:
        return {"max_pair_dist_px": 0.0, "dx_span_px": 0.0, "dy_span_px": 0.0}
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    max_d = 0.0
    for i in range(len(pts)):
        for j in range(i + 1, len(pts)):
            max_d = max(max_d, math.hypot(pts[i][0] - pts[j][0], pts[i][1] - pts[j][1]))
    return {
        "max_pair_dist_px": round(max_d, 4),
        "dx_span_px": round(max(xs) - min(xs), 4),
        "dy_span_px": round(max(ys) - min(ys), 4),
    }


def analyze_sprite_group(name, pattern_ids, cels, clear_color, palette):
    """Run full 2D geometry, luminance-center, shadow, and rotation audit on a cel group."""
    lum_table = palette_luminance(palette)
    per_frame = []
    for pid, cel in zip(pattern_ids, cels):
        st = frame_stats(cel, clear_color, palette, lum_table)
        st["pattern"] = pid
        per_frame.append(st)

    # Direct (unrotated) adjacent-frame differences.
    direct_adjacent = []
    for i in range(len(cels)):
        j = (i + 1) % len(cels)
        if len(cels) == 2 and i == 1:
            break
        diff = compare_cels(cels[i], cels[j], clear_color, palette, lum_table)
        diff["from_pattern"] = pattern_ids[i]
        diff["to_pattern"] = pattern_ids[j]
        a, b = per_frame[i]["lum_center"], per_frame[j]["lum_center"]
        diff["lum_step_px"] = round(math.dist(a, b), 4) if a is not None and b is not None else None
        direct_adjacent.append(diff)

    # Rotation tests around the shared sprite center.
    # For 4-frame groups test CW (k=-1,-2,-3) and CCW (k=+1,+2,+3) vs frame 0.
    # For 2-frame groups test 90, 180, 270 deg + H/V flip vs frame 0.
    rotation_tests = {}
    if len(cels) == 4:
        for direction, sign in (("cw", -1), ("ccw", 1)):
            steps_same_center = []
            steps_best_shift = []
            for k in (1, 2, 3):
                rot = np.rot90(cels[0], k=sign * k)
                same = compare_cels(rot, cels[k], clear_color, palette, lum_table)
                same["step_deg"] = 90 * k
                same["target_pattern"] = pattern_ids[k]
                steps_same_center.append(same)

                best = None
                for dy in range(-2, 3):
                    for dx in range(-2, 3):
                        shifted = shift_array(rot, dx, dy, clear_color)
                        cmp_s = compare_cels(shifted, cels[k], clear_color, palette, lum_table)
                        key = (cmp_s["index_diff_px"], cmp_s["mask_xor_px"], abs(dx) + abs(dy))
                        if best is None or key < best[0]:
                            best = (key, dx, dy, cmp_s)
                _, bdx, bdy, bcmp = best
                bcmp["step_deg"] = 90 * k
                bcmp["target_pattern"] = pattern_ids[k]
                bcmp["shift_dx_dy"] = [bdx, bdy]
                steps_best_shift.append(bcmp)

            rotation_tests[direction] = {
                "same_center": steps_same_center,
                "best_1px_shift": steps_best_shift,
                "total_same_center_index_diff": sum(s["index_diff_px"] for s in steps_same_center),
                "total_same_center_mask_xor": sum(s["mask_xor_px"] for s in steps_same_center),
                "total_best_shift_index_diff": sum(s["index_diff_px"] for s in steps_best_shift),
                "total_best_shift_mask_xor": sum(s["mask_xor_px"] for s in steps_best_shift),
            }
    elif len(cels) == 2:
        transforms = {
            "rot90_cw": np.rot90(cels[0], k=-1),
            "rot180": np.rot90(cels[0], k=2),
            "rot90_ccw": np.rot90(cels[0], k=1),
            "flip_h": np.fliplr(cels[0]),
            "flip_v": np.flipud(cels[0]),
        }
        for tname, tcel in transforms.items():
            same = compare_cels(tcel, cels[1], clear_color, palette, lum_table)
            best = None
            for dy in range(-2, 3):
                for dx in range(-2, 3):
                    shifted = shift_array(tcel, dx, dy, clear_color)
                    cmp_s = compare_cels(shifted, cels[1], clear_color, palette, lum_table)
                    key = (cmp_s["index_diff_px"], cmp_s["mask_xor_px"], abs(dx) + abs(dy))
                    if best is None or key < best[0]:
                        best = (key, dx, dy, cmp_s)
            _, bdx, bdy, bcmp = best
            bcmp["shift_dx_dy"] = [bdx, bdy]
            rotation_tests[tname] = {"same_center": same, "best_1px_shift": bcmp}

    # Union vs intersection silhouette across the whole group.
    masks = [c != clear_color for c in cels]
    mask_union = np.logical_or.reduce(masks)
    mask_inter = np.logical_and.reduce(masks)
    union_px = int(mask_union.sum())
    inter_px = int(mask_inter.sum())

    return {
        "name": name,
        "patterns": list(pattern_ids),
        "size": [int(cels[0].shape[1]), int(cels[0].shape[0])],
        "clear_color": int(clear_color),
        "group_mask_union_px": union_px,
        "group_mask_inter_px": inter_px,
        "group_mask_iou": round(inter_px / union_px, 5) if union_px > 0 else 1.0,
        "mask_center_shift": center_shift_summary([f["mask_center"] for f in per_frame]),
        "lum_center_shift": center_shift_summary([f["lum_center"] for f in per_frame]),
        "dark_center_shift": center_shift_summary([f["dark_tier"]["center"] for f in per_frame]),
        "bright_center_shift": center_shift_summary([f["bright_tier"]["center"] for f in per_frame]),
        "per_frame": per_frame,
        "direct_adjacent": direct_adjacent,
        "rotation_tests": rotation_tests,
    }


def summarize_runtime_csv(csv_path, pool_filter):
    """Verify runtime pattern IDs, switch cadence, and speeds from a motion.csv."""
    by_id = defaultdict(list)
    pat_counts = defaultdict(int)
    frames = set()
    with Path(csv_path).open(newline="", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            if r["pool"] != pool_filter:
                continue
            pat = int(r["pattern"])
            fr = int(r["frame"])
            pat_counts[pat] += 1
            frames.add(fr)
            ident = (int(r["stage"]), int(r["slot"]), int(r["generation"]))
            by_id[ident].append((fr, pat, float(r["x"]), float(r["y"])))

    speeds = []
    run_lengths = []
    for pts in by_id.values():
        pts.sort()
        cur_pat = None
        cur_run = 0
        for i, (fr, pat, x, y) in enumerate(pts):
            if i > 0 and fr == pts[i - 1][0] + 1:
                speeds.append(math.hypot(x - pts[i - 1][2], y - pts[i - 1][3]))
                if pat == cur_pat:
                    cur_run += 1
                else:
                    if cur_run > 0:
                        run_lengths.append(cur_run)
                    cur_pat = pat
                    cur_run = 1
            else:
                if cur_run > 0:
                    run_lengths.append(cur_run)
                cur_pat = pat
                cur_run = 1
        if cur_run > 0:
            run_lengths.append(cur_run)

    speeds.sort()
    run_lengths.sort()
    return {
        "pool": pool_filter,
        "rows": sum(pat_counts.values()),
        "unique_objects": len(by_id),
        "frame_min": min(frames) if frames else None,
        "frame_max": max(frames) if frames else None,
        "pattern_counts": {str(k): v for k, v in sorted(pat_counts.items())},
        "cel_hold_frames_median": run_lengths[len(run_lengths) // 2] if run_lengths else 0,
        "speed_px_per_frame": {
            "steps": len(speeds),
            "min": round(speeds[0], 3) if speeds else 0.0,
            "p50": round(speeds[len(speeds) // 2], 3) if speeds else 0.0,
            "p90": round(speeds[int(len(speeds) * 0.9)], 3) if speeds else 0.0,
            "max": round(speeds[-1], 3) if speeds else 0.0,
        },
    }


def analyze_archive(dat_path, orb_csvs=None, shot_csv=None):
    members = load_dat_members(dat_path)
    st03b = parse_bft(members["ST03B.BBT"])
    miko16 = parse_bft(members["MIKO16.BFT"])
    st03_mpn_pal = parse_mpn_palette(members["ST03.MPN"])

    # Boss Reimu loads ST03B.BBT with applyPalette=true (active boss palette).
    boss_pal = st03b["palette"]
    # During Stage 4 mid-stage, MIKO16 shots use ST03.MPN palette (and during Boss Reimu, boss_pal).
    miko_pal = miko16["palette"]

    groups = [
        analyze_sprite_group("orb_140_143_boss_pal", [140, 141, 142, 143], st03b["cels"][0:4], st03b["clear_color"], boss_pal),
        analyze_sprite_group("orb_144_147_boss_pal", [144, 145, 146, 147], st03b["cels"][4:8], st03b["clear_color"], boss_pal),
        analyze_sprite_group("reimu_amulet_28_29_st03_pal", [28, 29], miko16["cels"][0:2], miko16["clear_color"], st03_mpn_pal),
        analyze_sprite_group("reimu_amulet_28_29_miko_pal", [28, 29], miko16["cels"][0:2], miko16["clear_color"], miko_pal),
        analyze_sprite_group("reimu_homing_30_31_st03_pal", [30, 31], miko16["cels"][2:4], miko16["clear_color"], st03_mpn_pal),
    ]

    # Compare orb group 140..143 vs 144..147 directly to see how the two orb banks differ.
    lum_boss = palette_luminance(boss_pal)
    bank_cmp = [
        compare_cels(st03b["cels"][i], st03b["cels"][4 + i], st03b["clear_color"], boss_pal, lum_boss)
        for i in range(4)
    ]

    runtime = {}
    if orb_csvs:
        for label, path in orb_csvs:
            runtime[label] = summarize_runtime_csv(path, "orb")
    if shot_csv:
        runtime["shot_sample"] = summarize_runtime_csv(shot_csv, "shot")

    return {
        "sources": {
            "orb_bft": "ST03B.BBT (slots 140..147, 32x32, clear_color=%d)" % st03b["clear_color"],
            "shot_bft": "MIKO16.BFT (slots 28..31, 16x16, clear_color=%d)" % miko16["clear_color"],
            "stage4_mpn": "ST03.MPN",
        },
        "groups": groups,
        "orb_bank_140_vs_144": bank_cmp,
        "runtime_verification": runtime,
    }


def print_summary(report):
    for g in report["groups"]:
        print(
            f"=== {g['name']} patterns={g['patterns']} size={g['size']} "
            f"union={g['group_mask_union_px']}px inter={g['group_mask_inter_px']}px iou={g['group_mask_iou']} ==="
        )
        print(
            f"  max pairwise shifts: mask={g['mask_center_shift']['max_pair_dist_px']}px "
            f"lum={g['lum_center_shift']['max_pair_dist_px']}px "
            f"dark={g['dark_center_shift']['max_pair_dist_px']}px "
            f"bright={g['bright_center_shift']['max_pair_dist_px']}px"
        )
        for f in g["per_frame"]:
            print(
                f"  pat {f['pattern']:3d}: fg={f['fg_pixels']:4d} bbox={f['bbox']} "
                f"mask_c={f['mask_center']} lum_c={f['lum_center']} "
                f"dark={f['dark_tier']['pixels']}@{f['dark_tier']['center']} "
                f"bright={f['bright_tier']['pixels']}@{f['bright_tier']['center']}"
            )
        for adj in g["direct_adjacent"]:
            print(
                f"  direct {adj['from_pattern']}->{adj['to_pattern']}: "
                f"lum_step={adj['lum_step_px']}px mask_xor={adj['mask_xor_px']} idx_diff={adj['index_diff_px']} "
                f"rgb_diff={adj['rgb_diff_px']} dark_xor={adj['dark_xor_px']} lum_mae={adj['lum_mae_on_union']}"
            )
        for tname, tres in g["rotation_tests"].items():
            if "same_center" in tres and isinstance(tres["same_center"], list):
                sc_str = ", ".join(
                    f"{s['step_deg']}d:mask={s['mask_xor_px']}/idx={s['index_diff_px']}/dark={s['dark_xor_px']}"
                    for s in tres["same_center"]
                )
                bs_str = ", ".join(
                    f"{s['step_deg']}d@{s['shift_dx_dy']}:mask={s['mask_xor_px']}/idx={s['index_diff_px']}"
                    for s in tres["best_1px_shift"]
                )
                print(
                    f"  rot[{tname}] same_center(tot_idx={tres['total_same_center_index_diff']}): {sc_str}"
                )
                print(
                    f"  rot[{tname}] best_1px(tot_idx={tres['total_best_shift_index_diff']}): {bs_str}"
                )
            else:
                s = tres["same_center"]
                b = tres["best_1px_shift"]
                print(
                    f"  xform[{tname}]: same(mask={s['mask_xor_px']}/idx={s['index_diff_px']}/lum_mae={s['lum_mae_on_union']}) "
                    f"best@{b['shift_dx_dy']}(mask={b['mask_xor_px']}/idx={b['index_diff_px']})"
                )
    print("=== orb 140..143 vs 144..147 direct comparison ===")
    for i, c in enumerate(report["orb_bank_140_vs_144"]):
        print(
            f"  {140 + i} vs {144 + i}: mask_xor={c['mask_xor_px']} idx_diff={c['index_diff_px']} "
            f"rgb_diff={c['rgb_diff_px']} lum_mae={c['lum_mae_on_union']}"
        )
    if report["runtime_verification"]:
        print("=== runtime verification ===")
        for label, rt in report["runtime_verification"].items():
            print(
                f"  {label}: pool={rt['pool']} rows={rt['rows']} objs={rt['unique_objects']} "
                f"frames={rt['frame_min']}..{rt['frame_max']} hold={rt['cel_hold_frames_median']}f "
                f"speed={rt['speed_px_per_frame']} pats={rt['pattern_counts']}"
            )


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive", type=Path, help="Path to local retail TH04 main archive (read-only)")
    p.add_argument("--orb-csv", action="append", default=[], metavar="LABEL=PATH",
                   help="Optional labeled orb motion.csv to verify runtime pattern IDs and cadence")
    p.add_argument("--shot-csv", type=Path, help="Optional shot motion.csv to verify runtime cadence")
    p.add_argument("--out", type=Path, help="Optional JSON output path")
    p.add_argument("--summary", action="store_true", help="Print human-readable numeric summary")
    args = p.parse_args()

    orb_csvs = []
    for item in args.orb_csv:
        if "=" in item:
            label, path = item.split("=", 1)
        else:
            label, path = Path(item).stem, item
        orb_csvs.append((label, Path(path)))

    report = analyze_archive(args.archive, orb_csvs=orb_csvs, shot_csv=args.shot_csv)
    text = json.dumps(report, indent=2, ensure_ascii=False)
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(text, encoding="utf-8")
    if args.summary or not args.out:
        if args.summary:
            print_summary(report)
        else:
            print(text)


if __name__ == "__main__":
    main()
