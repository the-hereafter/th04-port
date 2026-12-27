"""Compare continuous and direct stage-2 playback, or test a supplied six-stage clear.

Use a fresh directory of just the two game archives. No player saves are used.
"""
import argparse
from itertools import groupby
import json
from pathlib import Path
import struct
import subprocess
import tempfile


def check_replay_menu(exe, assets):
    # Exercise the in-game slot save and catalog independently of --replay-file.
    with tempfile.TemporaryDirectory(prefix='TH04 游玩 ') as tmp:
        work = Path(tmp)

        def play(frames, keys, *args):
            cmd = [exe, '--assets', assets, '--mute', '--trace', '--smoke-frames', str(frames), *args]
            for tick, key in keys:
                cmd.extend(['--key', f'{tick}-{tick + 2}:{key}'])
            return subprocess.run(cmd, cwd=work, check=True, capture_output=True, timeout=30).stdout

        # Pause, select Save and Exit, select slot 00, then confirm End.
        play(800, [(450, 27), (470, 40), (490, 40), (510, 90),
                   (600, 90), (650, 37), (670, 38), (690, 90)], '--stage', '0', '--seed', '1234')
        slot = work / 'replay/replay00.rpy'
        assert slot.read_bytes().startswith(b'RPY ') and not slot.with_suffix('.rpy.tmp').exists()
        # A non-ASCII subfolder and filename must survive catalog enumeration too.
        nested = slot.parent / '录像' / '测试.rpy'
        nested.parent.mkdir()
        slot.rename(nested)
        trace = play(800, [(15, 90), (58, 90), (340, 40), (350, 40),
                           (360, 40), (390, 90), (520, 90), (560, 90)])
        assert b'scheme=4 rep=1' in trace, trace[-400:]
        print('PASS replay menu save and playback in Unicode paths')


def check(exe, assets):
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)

        def run(name, frames, args):
            trace = work / (name + '.jsonl')
            subprocess.run([exe, '--assets', assets, '--mute', '--smoke-frames', str(frames),
                            '--dump-trace', trace, *args], cwd=work, check=True, timeout=60)
            return list(map(json.loads, trace.read_bytes().splitlines()))

        def play(name, stage=0):
            return run(name, 3200 if stage else 15700,
                       ['--replay-file', name + '.rpy', '--replay-stage', str(stage)])

        keys = ['--key', '10-18000:90', '--key', '5000-18000:162']
        for f in (3165, 6060, 7030, 7520, 7810, 8100, 8400, 8700, 9000, 9300, 9600, 9900, 10200):
            keys.extend(['--key', f'{f}-{f+3}:88'])
        live = run('record', 15700, ['--stage', '0', '--seed', '318', '--chara', '1',
                                    '--shot', '1', *keys, '--save-replay', 'live.rpy'])
        data = (work / 'live.rpy').read_bytes()
        assert data[53:55] == bytes([2, 1]) and data[-288:-284] == b'TCR4'
        assert live == play('live')
        second = [r for r in live if r['stage'] == 1]
        last = [r for r in live if r['stage'] == 0][-1]
        assert second[0]['score_delta_frame'] == last['score_delta_frame'] > 0
        direct = play('live', 1)
        assert len(second) == len(direct) > 1000 and second[0]['type'] == 'stage_init'
        assert second[0]['misses'] and second[0]['bombs_used']
        # Direct stage-2 replay starts RunStats frame counters from zero, whereas continuous play accumulates stage 1.
        strip_run_counters = lambda rows: [{k: v for k, v in r.items() if k not in ('total_frames', 'std_frames')} for r in rows]
        assert strip_run_counters(second) == strip_run_counters(direct)
        print('PASS live / continuous / direct including rank counters', len(live), len(direct))

        # A larger stage bonus can leave points rolling after the fade.
        carry = len(data) - 280 + 40
        assert struct.unpack_from('<I', data, len(data) - 284)[0] == 3
        assert data[carry + 21] == second[0]['bomb_frame'] == last['bomb_frame'] == 227
        pending = bytearray(data)
        debt = min(70001, second[0]['score'] // 10)
        assert debt > 0
        struct.pack_into('<H', pending, carry + 18, debt & 65535)
        struct.pack_into('<H', pending, carry + 22, debt >> 16)
        (work / 'pending.rpy').write_bytes(pending)
        init, body = play('pending', 1)[:2]
        assert init['score_delta'] == debt and init['score'] == second[0]['score'] - debt * 10
        assert body['score'] == init['score'] + body['score_delta_frame'] * 10
        print('PASS unpaid score on direct stage entry')

        # Old replays reset the inactive Bomb timer on stage entry.
        old = bytearray(data)
        struct.pack_into('<I', old, len(data) - 284, 2)
        old[carry + 17] = old[carry + 21] = 0
        (work / 'carry2.rpy').write_bytes(old)
        legacy_rows = play('carry2')
        assert next(r for r in legacy_rows if r['stage'] == 1)['bomb_frame'] == 0
        assert [dict(r, bomb_frame=0) for r in legacy_rows] == [dict(r, bomb_frame=0) for r in live]
        print('PASS TCR4 v2 continuous playback')

        # V1 has zero high bytes. Sequential playback must preserve live totals.
        struct.pack_into('<I', old, len(data) - 284, 1)
        for i in range(7):
            for offset in (14, 18, 22):
                struct.pack_into('<H', old, len(old) - 280 + 40*i + offset, 0)
        (work / 'carry1.rpy').write_bytes(old)
        assert play('carry1') == legacy_rows
        print('PASS TCR4 v1 continuous playback')

        # First stage-2 input holds left and right. MAIN retries without
        # the previous direction, so the opposite key moves by 4 pixels.
        count, = struct.unpack_from('<I', data, 340)
        first_key = 344 + count * 2 + 4
        for previous, delta in ((4, 64), (8, -64), (0, 0)):
            conflict = bytearray(data)
            conflict[-280 + 40 + 9] = previous  # TCR4 stage 2, movement byte
            struct.pack_into('<H', conflict, first_key, 12)
            (work / 'conflict.rpy').write_bytes(conflict)
            initial, body = play('conflict', 1)[:2]
            assert body['px'] - initial['px'] == delta, (previous, initial['px'], body['px'])
        print('PASS opposing directions on the first input of stage 2')

        # Check the boundary independently of perfectly matching previous results.
        # Change the recorded starting stock and dynamic difficulty in a scratch copy.
        changed = bytearray(data)
        struct.pack_into('<i', changed, 60 + 4, second[0]['lives'] + 1)
        struct.pack_into('<i', changed, 256 + 4, second[0]['playperf'] + 1)
        (work / 'stock.rpy').write_bytes(changed)
        boundary = next(r for r in play('stock') if r['stage'] == 1)
        assert boundary['lives'] == second[0]['lives'] + 1, boundary['lives']
        assert boundary['playperf'] == second[0]['playperf'] + 1, boundary['playperf']
        print('PASS recorded next-stage stock and dynamic difficulty')

        # Before TCR4, normal sequential play retained the shot hit counter
        # but refilled the random ring using the per-stage seed.
        (work / 'legacy.rpy').write_bytes(data[:-288])
        legacy = next(r for r in play('legacy') if r['stage'] == 1)
        assert legacy['shot_hit_counter'] == second[0]['shot_hit_counter'] != 0
        assert legacy['ring_crc32'] == play('legacy', 1)[0]['ring_crc32']
        print('PASS legacy sequential shot counter and per-stage seed')


def check_campaign(exe, assets, replay):
    """Start at each stage separately and let the engine advance to the end."""
    data = replay.read_bytes()
    if len(data) < 340 or data[53:60] != bytes([2] * 6 + [0]):
        raise ValueError('Expected a cleared six-stage story RPY')
    ranks = struct.unpack_from('<6i', data, 256)
    scores = struct.unpack_from('<6i', data, 284)
    offset = 340
    ticks = []
    for _ in range(6):
        count, = struct.unpack_from('<i', data, offset)
        offset += 4 + 2 * count
        if count <= 0 or offset > len(data):
            raise ValueError('Invalid stage input count')
        ticks.append(count)

    with tempfile.TemporaryDirectory() as tmp:
        trace = Path(tmp) / 'campaign.jsonl'
        reference = {}
        for start in range(6):
            # Allow for fades and other ticks without gameplay inputs.
            frames = sum(ticks[start:]) + 1000 * (6 - start)
            subprocess.run([exe, '--assets', assets, '--mute', '--smoke-frames', str(frames),
                            '--dump-trace', trace, '--replay-file', replay, '--replay-stage',
                            str(start)], cwd=tmp, check=True, timeout=180)
            seen = []
            with trace.open('rb') as stream:
                for stage, rows in groupby(map(json.loads, stream), lambda r: r['stage']):
                    seen.append(stage)
                    first = next(rows)
                    assert first['type'] == 'stage_init' and first['playperf'] == ranks[stage], (
                        start + 1, stage + 1, first['playperf'], ranks[stage])
                    last = first
                    for last in rows:
                        pass
                    result = (last['frame'], last['score'], last['lives'], last['bombs'],
                              last['misses'] - first['misses'], last['bombs_used'] - first['bombs_used'])
                    assert last['boss'] == 255 and not last['cont'] and last['score'] == scores[stage] * 10, (
                        start + 1, stage + 1, result, scores[stage] * 10)
                    assert reference.setdefault(stage, result) == result, (start + 1, stage + 1, result)
            assert seen == list(range(start, 6)), (start + 1, seen)
            print('PASS start', start + 1, 'through stage 6, final score', reference[5][1], flush=True)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--exe', required=True, type=Path)
    cli.add_argument('--assets', required=True, type=Path)
    cli.add_argument('--campaign', type=Path, help='also check a full six-stage RPY from each start')
    opts = cli.parse_args()
    check_replay_menu(opts.exe.resolve(), opts.assets.resolve())
    check(opts.exe.resolve(), opts.assets.resolve())
    if opts.campaign:
        check_campaign(opts.exe.resolve(), opts.assets.resolve(), opts.campaign.resolve())
