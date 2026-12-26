"""Verify that one diagnostic variant only modifies its selected sprites."""
import argparse
import json
from pathlib import Path

import numpy as np

from compare_pellets import objects, T4FRReader


def compare(root, mode, phase):
    a, b = (root / f'{m}-{phase}' for m in ('round', mode))
    meta = json.loads((root / 'manifest.json').read_text())
    left, right = objects(a, phase), objects(b, phase)
    count = changed = pixels = outside = kept = 0
    selected = meta.get('target')
    with T4FRReader(a / 'frames.t4fr', validate_rle=False) as f, \
            T4FRReader(b / 'frames.t4fr', validate_rle=False) as g:
        if not f.frame_keys or f.frame_keys != g.frame_keys:
            raise ValueError('Missing or unaligned frames')
        for key in f.frame_keys:
            expected = np.zeros((400, 640), dtype=bool)
            rows = []
            for original in left[key[1]]:
                row = original.copy()
                pool = row['pool']
                pattern = int(row['pattern'])
                modify = hide = False
                if mode == 'orb-fixed' and pool == 'orb':
                    row['pattern'] = str(pattern & ~3)
                    modify = row != original
                elif mode in ('shot28', 'shot29') and pool == 'shot' and pattern in (28, 29):
                    row['pattern'] = mode[4:]
                    modify = row != original
                elif mode in ('single', 'identity', 'neutral') and pool == selected[0]:
                    if pool == 'pellet' or 76 <= pattern < 92:
                        focus = [int(row['slot']), int(row['generation'])] == selected[1:]
                        kept += int(focus)
                        hide = mode == 'single' and not focus
                        modify = mode != 'single' or hide
                if not hide:
                    rows.append(row)
                if modify:
                    count += 1
                    r = dict(shot=8, orb=16, pellet=5, enemy=8)[pool]
                    x, y = float(row['draw_x']), float(row['draw_y'])
                    if x+r > 0 and y+r > 0:
                        expected[max(0, int(y-r)):int(np.ceil(y+r)),
                                 max(0, int(x-r)):int(np.ceil(x+r))] = True
            if rows != right[key[1]]:
                raise ValueError(f'Unexpected identity, position, order or pattern change at {key}')
            diff = np.any(f[key] != g[key], axis=2)
            changed += int(diff.any())
            pixels += int(diff.sum())
            outside += int((diff & ~expected).sum())
    print(mode, phase, 'modified draws', count, 'frames', changed, 'pixels', pixels,
          'outside', outside, 'selected frames', kept)
    if outside or not pixels or not count or (selected and not kept):
        raise ValueError('Check target coverage, identity and playfield shake')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('capture', type=Path)
    root = p.parse_args().capture
    meta = json.loads((root / 'manifest.json').read_text())
    for phase in meta['phases']:
        for mode in meta['modes']:
            if mode != 'round':
                compare(root, mode, phase)


if __name__ == '__main__':
    main()
