"""Run independent, double-captured retail cases against a gcov and a plain EXE."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor, as_completed

from capture_stage import digest, unpack_plan
from route_matrix import routes, check

HERE = Path(__file__).resolve().parent
OBJECTS = Path('CMakeFiles/th04_engine.dir/staged')


def read(path):
    return json.loads(path.read_text(encoding='utf8'))


def save(path, value):
    path.write_text(json.dumps(value, indent=2), encoding='utf8')


def inventory(build):
    sources = (build / 'th04-coverage.sources').read_text().splitlines()
    members = set(re.findall(r'^libth04_engine\.a\(([^()]+\.cpp)\.obj\)',
                             (build / 'th04-coverage.map').read_text(errors='replace'), re.M))
    if not sources or not members or len(set(Path(p).name for p in sources)) != len(sources):
        raise ValueError('Empty or ambiguous coverage inventory')
    linked = [p for p in sources if Path(p).name in members]
    if not linked:
        raise ValueError('No engine archive members in link map')
    return linked, sorted(set(sources) - set(linked))


def r10(root):
    for stage, path in enumerate(('stage1-original', 'series-c/s2', 'series-d/s3', 'series-c/s4',
                                  'series-b/s5', 'series-b/s6', 'series-b/s7'), 1):
        yield str(stage), root / path, stage, ('next_stage' if stage < 6 else 'good' if stage == 6 else 'extra')
    yield 'alt', root / 'r6-reimu/s4', 4, 'next_stage'
    for route in routes():
        folder = ('r10-paired-gold' if route.name == 'lunatic1mb' else
                  'r10-more-gold' if route.name in ('ex10', 'hard2ma', 'normal1rb', 'normal3ra')
                  else 'r10-gold')
        yield route.name, root / folder / route.name, route.stage, route.expected


def verify_input(src, stage, end):
    meta = read(src / 'capture.json')
    if not (src / 'repeat.json').is_file() or not meta['complete'] or meta['termination'] != end:
        raise ValueError('Missing repeat receipt or unexpected termination')
    settings, keys = unpack_plan((src / 'stage.bin').read_bytes(), stage - 1)
    if (not 0 < meta['frames'] <= len(keys) or len(keys) != meta['settings']['count']
            or any(v != meta['settings'][k] for k, v in settings.items())):
        raise ValueError('Capture settings do not match frozen input')
    return meta


def verify_counts(target, linked):
    counts = target / 'counts'
    expected = {(OBJECTS / (p + '.gcda')).as_posix() for p in linked}
    actual = {p.relative_to(counts).as_posix() for p in counts.rglob('*.gcda')}
    if actual != expected:
        raise ValueError('Unexpected or missing profiles: ' + str(sorted(expected ^ actual)[:4]))


def control(exe, target, stage, assets, draw):
    env = dict(os.environ, TH04_AUDIT_OBJECTS='1')
    for key in ('TH04_TRAM_CLOCK', 'TH04_PC98_FONT', 'GCOV_PREFIX', 'GCOV_PREFIX_STRIP'):
        env.pop(key, None)
    font = assets.parent / 'dosbox-x/FREECG98.bmp'
    if font.is_file():
        env['TH04_PC98_FONT'] = str(font)
    # Keep the control run in its own build workspace, including across worktrees.
    with tempfile.TemporaryDirectory(dir=exe.parent) as tmp:
        cmd = [exe, '--assets', assets, '--replay-trace', target / 'input.jsonl',
               '--segment', str(stage), '--dump-trace', 'demo.jsonl', '--mute']
        if draw:
            cmd.append('--render-all')
        subprocess.run(cmd, cwd=tmp, env=env, check=True)
        return digest(Path(tmp) / 'demo.jsonl')


def run_case(args, case, manifest):
    name, src, stage, end = case
    target = args.output / name
    meta = verify_input(src, stage, end)
    # Counts are relative to each child's own working directory. A GameExecl
    # prefix probe runs in its own temporary folder and cannot double the hits.
    env = dict(os.environ, GCOV_PREFIX='counts', GCOV_PREFIX_STRIP=str(len(args.build.parts)))
    cmd = [sys.executable, '-B', '-X', 'utf8', HERE / 'run_stage.py', src, target,
           '--exe', args.build / 'th04-port.exe', '--genso', args.genso, '--logic-only']
    if not args.draw:
        cmd.append('--skip-render')
    with (args.output / (name + '.log')).open('wb') as log:
        result = subprocess.run(cmd, env=env, stdout=log, stderr=log)
    if result.returncode or not (target / 'logic.json').exists():
        raise ValueError(f'Failed comparison or acquisition, see {name}.log and issues.jsonl')
    return validate(args, case, manifest, meta)


def validate(args, case, manifest, meta):
    name, src, stage, end = case
    target = args.output / name
    receipt = read(target / 'run.json')
    logic = read(target / 'logic.json')
    if (not receipt['repeat'] or receipt['oracle'] != meta or receipt['exe_sha256'] != manifest['exe']
            or logic['mismatches'] or logic['frames'] != meta['frames'] or 'boss_private_samples' not in logic):
        raise ValueError('Unverified comparison')
    if args.r10:
        for route in routes():
            if route.name == name:
                check(route, src, target)
    verify_counts(target, manifest['linked'])
    hashed = digest(target / 'demo.jsonl')
    if control(args.control, target, stage, args.genso, args.draw) != hashed:
        raise ValueError('Instrumented trace differs from plain control')
    row = dict(name=name, stage=stage, end=end, frames=logic['frames'], trace=hashed,
               input=meta['sha256']['stage.bin'], settings=meta['settings'],
               counts={p: digest(target / 'counts' / OBJECTS / (p + '.gcda')) for p in manifest['linked']})
    if meta.get('timing'):
        waits = read(target / 'timing.json')
        if (waits['mismatches'] or waits['frames'] != meta['frames']
                or receipt['repeat']['sha256']['timing.bin'] != meta['timing_sha256']):
            raise ValueError('Unverified wait profile')
        row['timing'] = waits
    if (src / 'search.json').is_file():
        from search_routes import observe, retail_rows
        goal = read(src / 'search.json')
        with (target / 'demo.jsonl').open('rb') as f:
            proof = observe(map(json.loads, f), goal['target'])
        if (not proof or goal['candidate'] != row['input'] or proof != goal['proof']
                or observe(retail_rows(src, stage), goal['target']) != proof):
            raise ValueError('Search target not reproduced')
        row['search'] = goal
    if (src / 'goal.json').is_file():
        from boundary_routes import evidence
        goal = read(src / 'goal.json')
        with (target / 'demo.jsonl').open('rb') as f:
            init = json.loads(next(f))
            frames = [json.loads(line) for line in f]
        saved = 'rescued' in goal['events']
        deadline = goal['bomb'] if saved else goal['bomb'] - 1
        if (goal['stage'] != stage or goal['end'] != end or goal['turbo'] != init['turbo_mode']
                or not 0 < deadline <= goal['bomb'] < len(frames)
                or frames[goal['bomb']]['input_key_det'] != 16
                or evidence(frames, goal['events']['hit'], deadline, saved) != goal['events']):
            raise ValueError('Goal not reproduced on Windows')
        row['goal'] = goal
    save(target / 'verified.json', row)
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--control', required=True, type=Path)
    parser.add_argument('--genso', type=Path, default=Path('../th04-recorder-kit/GENSO'))
    parser.add_argument('--draw', action='store_true')
    parser.add_argument('--jobs', type=int, choices=range(1, 9), default=2)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--r10', type=Path, help='Root of the retained 37-case retail bank')
    group.add_argument('--boundaries', type=Path, help='Directory produced by boundary_routes.py')
    group.add_argument('--weapons', type=Path, help='Directory produced by boundary_routes.py --weapons')
    group.add_argument('--case', nargs=4, action='append', metavar=('NAME', 'CAPTURE', 'STAGE', 'EXIT'))
    args = parser.parse_args()
    for key in ('build', 'output', 'control', 'genso'):
        setattr(args, key, getattr(args, key).resolve())
    if args.r10:
        cases = list(r10(args.r10.resolve()))
    elif args.weapons:
        from boundary_routes import weapons
        cases = weapons(args.weapons.resolve())
    elif args.boundaries:
        folder = args.boundaries.resolve()
        cases = []
        for goal in read(folder / 'cases.json'):
            name = goal['name']
            if not re.fullmatch(r's[45]-(save|late|slow)', name) or read(folder / name / 'goal.json') != goal:
                parser.error('Invalid or changed boundary case')
            cases.append((name, folder / name, goal['stage'], goal['end']))
        if not cases:
            parser.error('Empty boundary bank')
    else:
        cases = [(name, Path(src).resolve(), int(stage), end) for name, src, stage, end in args.case]
    if (len(set(x[0].lower() for x in cases)) != len(cases)
            or any(not re.fullmatch('[A-Za-z0-9_-]+', case[0]) for case in cases)):
        parser.error('Use unique alphanumeric case IDs')
    linked, excluded = inventory(args.build)
    exe = args.build / 'th04-port.exe'
    manifest = dict(version=1, linked=linked, excluded=excluded, draw=args.draw,
                    control=digest(args.control), exe=digest(exe),
                    notes={p: digest(args.build / OBJECTS / (p + '.gcno')) for p in linked},
                    sources={p: digest(args.build / 'staged' / p) for p in linked},
                    cases=[x[0] for x in cases])
    if manifest['control'] == manifest['exe']:
        parser.error('Control must be a separate plain build')
    args.output.mkdir(parents=True, exist_ok=False)
    save(args.output / 'manifest.json', manifest)
    errors = {}
    with ThreadPoolExecutor(args.jobs) as pool:
        jobs = {pool.submit(run_case, args, c, manifest): c[0] for c in cases}
        for job in as_completed(jobs):
            name = jobs[job]
            try:
                row = job.result()
                print('PASS', name, row['frames'], flush=True)
            except Exception as exc:
                errors[name] = str(exc)
                print('FAIL', name, exc, flush=True)
    if digest(args.control) != manifest['control'] or digest(exe) != manifest['exe']:
        raise RuntimeError('Executable changed during suite')
    save(args.output / 'result.json', dict(errors=errors))
    return int(bool(errors))


if __name__ == '__main__':
    sys.exit(main())
