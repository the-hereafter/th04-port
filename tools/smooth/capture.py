"""Capture short, deterministic TH04 motion samples in a private save directory."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from zmbv_reader import T4FRReader, T4FRWriter

MODES = ('round', 'round-grid', 'pixel-grid')
EXPERIMENTS = MODES + ('shot28', 'shot29', 'orb-fixed', 'identity', 'neutral', 'single')


def save_trace(src, dest):
    # Retain the wall-clock counter separately. It can change under capture load.
    digest = hashlib.sha256()
    with src.open('rb') as source, dest.open('w', encoding='utf-8') as out:
        for line in source:
            row = json.loads(line)
            out.write(f"{row['stage']},{row['frame']},{row.pop('slow_frames')}\n")
            digest.update(json.dumps(row, sort_keys=True).encode() + b'\n')
    return digest.hexdigest()


def capture(args, mode, phase):
    target = args.out / f'{mode}-{phase}'
    target.mkdir()
    with tempfile.TemporaryDirectory(dir=args.out) as tmp:
        work = Path(tmp)
        cmd = [args.exe, '--mute', '--assets', args.assets, '--smoke-frames', str(args.ticks),
               '--dump-trace', 'trace.jsonl', '--dump-frames', 'raw.t4fr']
        if args.orb_section:
            cmd.extend(['--practice', '--stage', '3', '--chara', '1', '--shot', '0', '--warp', '2',
                        '--section', str(args.orb_section), '--key', '10-200:17'])
        elif args.demo:
            cmd.extend(['--demo', str(args.demo), '--demo-rec', args.assets / f'DEMO{args.demo}.REC'])
        else:
            cmd.extend(['--replay-file', args.replay, '--replay-stage', str(args.stage - 1)])
        subprocess.run(cmd, cwd=work, check=True, env=dict(os.environ,
                       TH04_AUDIT_MODE=mode, TH04_AUDIT_PHASE=str(phase),
                       TH04_AUDIT_TARGET=':'.join(map(str, args.target or []))))
        if not (work / 'motion.csv').is_file():
            raise RuntimeError('Use a desktop binary built with -DTH04_MOTION_AUDIT=ON')
        digest = save_trace(work / 'trace.jsonl', target / 'slow_frames.csv')
        with T4FRReader(work / 'raw.t4fr', validate_rle=False) as src, \
                T4FRWriter(target / 'frames.t4fr', 640, 400) as out:
            keys = [(args.demo or 1, f) for f in range(args.first, args.last + 1)]
            for key in keys:
                if key not in src:
                    raise ValueError(f'Missing {key}. Check the stage and --ticks.')
                out.add_frame(*key, src.get_frame(*key))
        with (work / 'motion.csv').open(newline='') as src, (target / 'motion.csv').open('w', newline='') as dst:
            reader = csv.DictReader(src)
            writer = csv.DictWriter(dst, reader.fieldnames)
            writer.writeheader()
            for row in reader:
                if args.first <= int(row['frame']) <= args.last:
                    writer.writerow(row)
    print(target, digest, flush=True)
    return digest


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--exe', type=Path, required=True)
    p.add_argument('--assets', type=Path, required=True)
    source = p.add_mutually_exclusive_group(required=True)
    source.add_argument('--demo', type=int, choices=range(1, 5))
    source.add_argument('--replay', type=Path)
    source.add_argument('--orb-section', type=int, choices=(3, 5),
                        help='Stage 4 practice as Marisa, boss Reimu orb section')
    p.add_argument('--stage', type=int, choices=range(1, 8), help='1-based replay stage')
    p.add_argument('--ticks', type=int, required=True, help='Include logo and transitions')
    p.add_argument('--first', type=int, required=True)
    p.add_argument('--last', type=int, required=True)
    p.add_argument('--phases', nargs='+', type=int, default=[128])
    p.add_argument('--modes', nargs='+', choices=EXPERIMENTS, default=MODES)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--target', nargs=3, metavar=('POOL', 'SLOT', 'GENERATION'))
    args = p.parse_args()
    if bool(args.target) != bool({'single', 'identity', 'neutral'} & set(args.modes)):
        p.error('Use --target with identity, neutral or single')
    if args.target:
        pool, slot, gen = args.target
        if pool not in ('enemy', 'pellet') or not slot.isdecimal() or not gen.isdecimal() or not int(gen):
            p.error('Expected --target pellet|enemy SLOT GENERATION')
        args.target = [pool, int(slot), int(gen)]
    if bool(args.replay) != bool(args.stage):
        p.error('Use --stage with --replay only')
    if not 0 <= args.first <= args.last or args.ticks <= 0 or not all(0 <= n <= 256 for n in args.phases):
        p.error('Expected 0 <= first <= last, positive ticks and phases from 0 to 256')
    args.exe, args.assets = args.exe.resolve(strict=True), args.assets.resolve(strict=True)
    source = args.replay or args.assets / ('東方幻想.郷' if args.orb_section else f'DEMO{args.demo}.REC')
    if args.replay:
        args.replay = args.replay.resolve(strict=True)
    args.out.mkdir(parents=True)
    manifest = dict(source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                    exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                    demo=args.demo, stage=4 if args.orb_section else args.stage, orb_section=args.orb_section,
                    first=args.first, last=args.last,
                    ticks=args.ticks, phases=args.phases, modes=args.modes, target=args.target)
    hashes = {capture(args, mode, phase) for phase in args.phases for mode in args.modes}
    if len(hashes) != 1:
        raise RuntimeError('Logic trace mismatch across captures')
    manifest['trace_without_slow_frames'] = hashes.pop()
    (args.out / 'manifest.json').write_text(json.dumps(manifest, indent=2), encoding='utf-8')


if __name__ == '__main__':
    main()
