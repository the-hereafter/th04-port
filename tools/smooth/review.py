"""Export a small offline comparison from three existing lossless T4FR dumps."""
import argparse
from base64 import b64encode
from io import BytesIO
import json
from pathlib import Path
import sys

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from zmbv_reader import T4FRReader


def png(frame):
    stream = BytesIO()
    Image.fromarray(frame).save(stream, format='PNG', compress_level=2)
    return b64encode(stream.getvalue()).decode('ascii')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('capture', type=Path)
    p.add_argument('--phase', type=int, default=128)
    p.add_argument('--first', type=int, required=True)
    p.add_argument('--count', type=int, default=16)
    args = p.parse_args()
    root = args.capture
    meta = json.loads((root / 'manifest.json').read_text(encoding='utf-8'))
    if not 1 <= args.count <= 64 or args.phase not in meta['phases']:
        p.error('Use 1 to 64 captured frames at an available phase')
    frames = range(args.first, args.first + args.count)
    data = dict(first=args.first, phase=args.phase, demo=meta['demo'], stage=meta['stage'], columns=[])
    for mode in ('round', 'round-grid', 'pixel-grid'):
        with T4FRReader(root / f'{mode}-{args.phase}' / 'frames.t4fr', validate_rle=False) as f:
            data['columns'].append([png(f[meta['demo'] or 1, n]) for n in frames])
    template = Path(__file__).with_name('review.html').read_text(encoding='utf-8')
    page = root / f'review-{args.phase}-{args.first}.html'
    page.write_text(template.replace('/*DATA*/', json.dumps(data)), encoding='utf-8')
    print(page.resolve())


if __name__ == '__main__':
    main()
