"""Validate the three pellet captures from capture.py and count changed RGB pixels."""
import argparse
import csv
from collections import defaultdict
import json
from pathlib import Path
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from zmbv_reader import T4FRReader


def objects(folder, phase):
    frames = defaultdict(list)
    with (folder / 'motion.csv').open(newline='') as f:
        for row in csv.DictReader(f):
            if int(row['phase']) != phase:
                raise ValueError('Mixed phases in motion.csv')
            frames[int(row['frame'])].append(row)
    return frames


def compare(root, phase, mode_a, mode_b):
    a, b = (root / f'{mode}-{phase}' for mode in (mode_a, mode_b))
    obj_a, obj_b = objects(a, phase), objects(b, phase)
    report = dict(modes=[mode_a, mode_b], phase=phase, frames=0, changed_frames=0,
                  pixels=0, outside=0, pellets=0, shifted=0, peak_frame=None, peak_pixels=0)
    with T4FRReader(a / 'frames.t4fr', validate_rle=False) as left, \
            T4FRReader(b / 'frames.t4fr', validate_rle=False) as right:
        if left.frame_keys != right.frame_keys or not len(left):
            raise ValueError('Different or missing frame keys')
        for key in left.frame_keys:
            n = key[1]
            first, second = obj_a[n], obj_b[n]
            if len(first) != len(second):
                raise ValueError(f'Different draw counts at {key}')
            expected = np.zeros((400, 640), dtype=bool)
            seen = set()
            for u, v in zip(first, second):
                identity = u['pool'], u['slot'], u['generation']
                if identity in seen:
                    raise ValueError(f'Repeated object at {key}: {identity}')
                seen.add(identity)
                pellet = u['pool'] == 'pellet'
                if u != v:
                    allowed = {'draw_x', 'draw_y'} if pellet and mode_a == 'round' else set()
                    if any(u[k] != v[k] and k not in allowed for k in u):
                        raise ValueError(f'Unexpected object change at {key}: {u} vs {v}')
                    report['shifted'] += 1
                if not pellet:
                    continue
                report['pellets'] += 1
                for row in (u, v):
                    x, y = (float(row[k]) for k in ('draw_x', 'draw_y'))
                    # An 8x8 pellet with one texel of padding on each side.
                    x0, y0 = int(np.floor(x-5)), int(np.floor(y-5))
                    x1, y1 = int(np.ceil(x+5)), int(np.ceil(y+5))
                    if x1 > 0 and y1 > 0 and x0 < 640 and y0 < 400:
                        expected[max(0,y0):y1, max(0,x0):x1] = True
            changed = np.any(left[key] != right[key], axis=2)
            count = int(changed.sum())
            report['frames'] += 1
            report['pixels'] += count
            report['changed_frames'] += int(count > 0)
            report['outside'] += int((changed & ~expected).sum())
            if count > report['peak_pixels']:
                report.update(peak_pixels=count, peak_frame=n)
    return report


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('capture', type=Path)
    root = p.parse_args().capture
    manifest = json.loads((root / 'manifest.json').read_text(encoding='utf-8'))
    reports = []
    for phase in manifest['phases']:
        for a, b in [('round', 'round-grid'), ('round-grid', 'pixel-grid')]:
            result = compare(root, phase, a, b)
            print(json.dumps(result))
            reports.append(result)
    (root / 'pellets.json').write_text(json.dumps(reports, indent=2), encoding='utf-8')
    if any(r['outside'] or not r['pellets'] for r in reports):
        raise SystemExit('Inspect out-of-mask pixels, playfield shake or missing pellets.')


if __name__ == '__main__':
    main()
