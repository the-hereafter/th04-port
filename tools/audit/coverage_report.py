"""Build source and branch reachability from verified, disjoint TH04 gcov runs."""
import argparse
from collections import defaultdict
import csv
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from coverage_cases import OBJECTS, digest, inventory, read, save, verify_counts
from compare import FIELDS, STAGE_FIELDS, pools
from capture_stage import PLAN_FIELDS


def scenario(path, settings, frames):
    # Ignore surplus input past the exit, video options and timing sidecars.
    key = hashlib.sha256(json.dumps([settings[k] for k in PLAN_FIELDS]).encode())
    with path.open('rb') as f:
        init = json.loads(next(f))
        expected = dict(resident_stage=settings['stage'], resident_rank=settings['rank'],
                        playchar_ascii=48 + settings['player'], shottype=settings['shot'],
                        power=settings['power'], lives=settings['lives'],
                        bombs=settings['bombs'], turbo_mode=settings['turbo'])
        if init['type'] != 'stage_init' or any(init[k] != v for k, v in expected.items()):
            raise ValueError('Retail stage entry disagrees with input plan')
        for i in range(frames):
            row = json.loads(next(f))
            if row['type'] != 'frame' or row['frame'] != i or row['segment'] != settings['stage'] + 1:
                raise ValueError('Input order changed')
            key.update(row['input_key_det'].to_bytes(2, 'little') + bytes([row['input_shift']]))
        if f.readline():
            raise ValueError('Unexpected extra input')
    return key.hexdigest()


def validate(build, suite):
    m = read(suite / 'manifest.json')
    result = read(suite / 'result.json')
    linked, excluded = inventory(build)
    if (m['version'] != 1 or m['linked'] != linked or m['excluded'] != excluded or
            m['exe'] != digest(build / 'th04-port.exe') or m['exe'] == m['control']):
        raise ValueError('Wrong build, manifest or control')
    if not m['cases'] or len(m['cases']) != len(set(m['cases'])) or any(
            not name.isascii() or not name.replace('-', '').replace('_', '').isalnum()
            for name in m['cases']):
        raise ValueError('Empty or duplicate route list')
    if not set(result['errors']) <= set(m['cases']):
        raise ValueError('Unexpected case errors')
    for src in linked:
        if (digest(build / 'staged' / src) != m['sources'][src] or
                digest(build / OBJECTS / (src + '.gcno')) != m['notes'][src]):
            raise ValueError('Rebuilt or stale source: ' + src)
    rows = []
    for name in m['cases']:
        if name in result['errors']:
            continue
        d = suite / name
        v, logic, run = [read(d / s) for s in ('verified.json', 'logic.json', 'run.json')]
        if (v['name'] != name or v['frames'] != logic['frames'] or v['frames'] <= 0 or
                v['trace'] != digest(d / 'demo.jsonl') or run['exe_sha256'] != m['exe'] or
                run['skip_render'] == m['draw'] or not run['repeat'] or logic['mismatches'] or
                v['input'] != run['repeat']['sha256']['stage.bin'] or
                run['oracle']['termination'] != v['end'] or v['settings'] != run['oracle']['settings']):
            raise ValueError('Unverified result: ' + name)
        if run['oracle'].get('timing'):
            waits = read(d / 'timing.json')
            if v.get('timing') != waits or waits['mismatches'] or waits['frames'] != v['frames']:
                raise ValueError('Unverified timing: ' + name)
        if run['oracle']['quit'] >= 256:
            terminal = read(d / 'terminal.json')
            if terminal['retail_code'] + 256 != run['oracle']['quit']:
                raise ValueError('Unverified terminal: ' + name)
        verify_counts(d, linked)
        for src in linked:
            if digest(d / 'counts' / OBJECTS / (src + '.gcda')) != v['counts'][src]:
                raise ValueError('Changed counters: ' + name + '/' + src)
        v['scenario'] = scenario(d / 'input.jsonl', v['settings'], v['frames'])
        v.pop('counts')
        v.update(pools=logic['pools'], private=logic['boss_private_samples'])
        rows.append(v)
    if not rows:
        raise ValueError('No verified cases')
    return m, rows, result['errors']


def gcov_files(build, counts, sources, gcov):
    # A fresh scratch folder lets gcov pair the exact note and count files.
    # Object basenames were checked for collisions in inventory().
    with tempfile.TemporaryDirectory() as tmp:
        names = []
        for src in sources:
            for root, ext in ((build, '.gcno'), (counts, '.gcda')):
                shutil.copyfile(root / OBJECTS / (src + ext), Path(tmp) / (Path(src).name + ext))
            names.append(Path(src).name + '.gcda')
        command = [gcov, '-t', '-j', '-b', '-c', *names]
        seen = set()
        with tempfile.TemporaryFile() as log, subprocess.Popen(
                command, cwd=tmp, stdout=subprocess.PIPE, stderr=log) as proc:
            for line in proc.stdout:
                obj = json.loads(line)
                name = obj['data_file']
                if name in seen or name not in names:
                    raise ValueError('Unexpected gcov object: ' + name)
                seen.add(name)
                for file in obj['files']:
                    yield file
            status = proc.wait()
            log.seek(0)
            error = log.read(4096)
            if status or error or seen != set(names):
                raise ValueError('Missing or invalid gcov data: ' + error.decode(errors='replace')[:500])


def add_file(stats, data, bit):
    # Count each line once, including inlined code reported in several objects.
    # Keep functions separate by GCC symbol (overloads, local lambdas, etc.).
    for f in data['functions']:
        key = (f['start_line'], f['name'], f['demangled_name'], f['end_line'])
        stats['functions'][key] |= bit if f['execution_count'] else 0
    for line in data['lines']:
        n = line['line_number']
        stats['lines'][n] |= bit if line['count'] else 0
        # Omit the entire exceptional dispatch, including its normal successor.
        # The remaining edges are compiler CFG edges, not source-level decisions.
        branches = line['branches']
        exceptions = {b['source_block_id'] for b in branches if b['throw']}
        for i, b in enumerate(branches):
            group = 'exception' if b['source_block_id'] in exceptions else 'branches'
            key = (n, line.get('function_name', ''), b['source_block_id'], b['destination_block_id'], i)
            stats[group][key] |= bit if b['count'] else 0


GROUPS = ('lines', 'functions', 'branches', 'exception')


def new_stats():
    return {g: defaultdict(int) for g in GROUPS}


def aggregate(build, suites, manifest, rows, gcov):
    staged = build / 'staged'
    stats = defaultdict(new_stats)
    for i, row in enumerate(rows):
        name = row['name']
        print(f'{i+1}/{len(rows)} {name}', flush=True)
        for item in gcov_files(build, suites[name] / name / 'counts', manifest['linked'], gcov):
            p = Path(item['file'])
            if not p.is_relative_to(staged):
                continue
            rel = p.relative_to(staged)
            if rel.parts[0] in ('Game', 'gameLib', 'portable'):
                add_file(stats[rel.as_posix()], item, 1 << i)
    if not stats:
        raise ValueError('No staged project sources. Check GCC and gcov versions.')
    return stats


def files_report(stats):
    output = {}
    for path, info in sorted(stats.items()):
        group = {}
        for kind, entries in info.items():
            if kind == 'lines':
                group[kind] = [[n, str(mask)] for n, mask in sorted(entries.items())]
            else:
                group[kind] = [[*k, str(mask)] for k, mask in sorted(entries.items())]
        output[path] = group
    return output


def summarize(files, rows, out):
    with (out / 'files.csv').open('w', newline='', encoding='utf-8-sig') as stream:
        w = csv.writer(stream)
        w.writerow(['file', *(g + s for g in GROUPS for s in ('_hit','_all'))])
        for path, info in files.items():
            w.writerow([path, *(v for g in GROUPS for v in
                                (sum(int(x[-1]) != 0 for x in info[g]), len(info[g])))])
    with (out / 'functions.csv').open('w', newline='', encoding='utf-8-sig') as stream:
        w = csv.writer(stream)
        w.writerow(['file','first','last','function','routes'])
        for path, info in files.items():
            for first, _, func, last, mask in info['functions']:
                names = [r['name'] for i,r in enumerate(rows) if int(mask) & (1 << i)]
                w.writerow([path, first, last, func, ' '.join(names)])


def viewer(build, report, output):
    template = Path(__file__).with_name('coverage_view.html').read_text(encoding='utf8')
    source = {}
    for path, info in report['files'].items():
        lines = (build / 'staged' / path).read_text(encoding='utf8').split('\n')
        if any(n < 1 or n > len(lines) for n, _ in info['lines']):
            raise ValueError('Line outside staged source: ' + path)
        source[path] = lines
    payload = json.dumps(dict(report, source=source), ensure_ascii=False, separators=(',', ':'))
    html = template.replace('__DATA__', payload.replace('<', r'\u003c'))
    (output / 'index.html').write_text(html, encoding='utf8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('suite', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--gcov', default='gcov')
    parser.add_argument('--also', type=Path, action='append', default=[],
                        help='Add another suite from the same build and draw mode')
    parser.add_argument('--baseline-cases', type=int, help='Compare later cases to the first N verified cases in suite order')
    args = parser.parse_args()
    build, suite = args.build.resolve(), args.suite.resolve()
    manifest, rows, errors = validate(build, suite)
    baseline = len(rows)
    suites = dict.fromkeys(manifest['cases'], suite)
    for extra in args.also:
        extra = extra.resolve()
        other, additional, failed = validate(build, extra)
        if any(manifest[k] != other[k] for k in manifest if k != 'cases'):
            raise ValueError('Different build or render mode')
        if set(suites).intersection(other['cases']):
            raise ValueError('Duplicate case names between suites')
        suites.update(dict.fromkeys(other['cases'], extra))
        rows.extend(additional)
        errors.update(failed)
    if args.baseline_cases is not None:
        if errors or not 1 <= args.baseline_cases <= len(rows):
            parser.error('Explicit baseline needs complete suites and a valid case count')
        baseline = args.baseline_cases
    stats = aggregate(build, suites, manifest, rows, args.gcov)
    files = files_report(stats)
    fields = dict(scalars=FIELDS + STAGE_FIELDS, objects={name: columns for name, _, _, columns in pools(True, True)},
                  timing_excluded=['slow_frames'], timing_optional=['slowdown'])
    report = dict(version=1, cases=rows, errors=errors, files=files, fields=fields, baseline=baseline,
                  no_lines=sorted(set(manifest['linked']) - set(files)),
                  excluded=manifest['excluded'], draw=manifest['draw'], exe=manifest['exe'],
                  control=manifest['control'])
    args.output.mkdir(parents=True, exist_ok=False)
    save(args.output / 'coverage.json', report)
    summarize(files, rows, args.output)
    viewer(build, report, args.output)
    print(len(files), 'sources,', len(rows), 'verified routes,', len(errors), 'excluded routes')
    return int(bool(errors))


if __name__ == '__main__':
    sys.exit(main())
