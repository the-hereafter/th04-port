"""Exercise quick states with the real Windows host and privately supplied assets."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from PIL import Image


def check(exe, assets):
    with tempfile.TemporaryDirectory() as scratch:
        root = Path(scratch)

        def run(frames, *args, reject=False):
            trace = root / 'frames.jsonl'
            result = subprocess.run(
                [exe, '--assets', assets, '--mute', '--smoke-frames', str(frames),
                 '--dump-trace', trace, *args], cwd=root,
                env=dict(os.environ, TH04_AUDIT_OBJECTS='1'), timeout=60,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            if result.returncode != int(reject) or (reject and b'not eligible' not in result.stdout):
                raise AssertionError((args, result.returncode, result.stdout[-500:]))
            return [json.loads(line) for line in trace.read_bytes().splitlines()
                    if b'"type":"frame"' in line]

        def same(a, b):
            assert len(a) == len(b) and a
            for expected, actual in zip(a, b):
                assert actual == expected, (expected['frame'], actual['frame'],
                                            [k for k in expected if expected[k] != actual[k]])

        # A clean profile uses the original thprac keys. Change the setting through
        # the actual title menu and reopen the application to exercise persistence.
        cfg = root / 'th04_game.cfg'
        slot0 = root / 'th04_slot0.state'

        def toggle_states():
            args = ['--key', '20-23:90']
            for index, key in enumerate([38, 38, 38, 90, 40, 40, 40, 40, 40, 40, 39, 88]):
                tick = 395 + index * 10
                args += ['--key', f'{tick}-{tick+2}:{key}']
            run(526, *args)

        def original_keys():
            for key in range(112, 119):
                run(221, '--stage', '0', '--key', f'190-191:{key}',
                    '--save-replay', 'tool.rpy', reject=True)
            assert not slot0.exists()

        original_keys()
        toggle_states()
        assert cfg.read_bytes()[-2] == 1  # shortPress follows quickStates
        toggle_states()
        assert cfg.read_bytes()[-2] == 0
        # Old saves ended with the About unlock flag.
        cfg.write_bytes(cfg.read_bytes()[:-2])
        original_keys()
        toggle_states()
        assert cfg.read_bytes()[-2] == 1
        print('PASS default, disabled and legacy keys, option persistence')

        # The key event captures the last completed frame and does not advance on load.
        start = ('--stage', '0', '--seed', '1234', '--key', '150-275:90',
                 '--key', '233-246:37', '--key', '254-257:88')
        baseline = run(410, *start)
        original = run(410, *start, '--key', '290-291:113', '--save-replay', 'normal.rpy')
        same(baseline, original)
        saved = slot0.read_bytes()
        # F6 wraps back from 0 to 9. F7 returns to 0. Neither enables a tool.
        run(315, *start, '--key', '281-282:117', '--key', '290-291:113',
            '--key', '295-296:118', '--save-replay', 'slots.rpy')
        assert (root / 'th04_slot9.state').exists()
        assert slot0.read_bytes() == saved
        for key in range(112, 119):
            run(221, '--stage', '0', '--key', '189-192:162', '--key', f'190-191:{key}',
                '--save-replay', 'tool.rpy', reject=True)
        assert slot0.read_bytes() == saved
        print('PASS Ctrl+F1..F7 tools and F6/F7 slot navigation')
        assert saved.startswith(b'TH04QS1\0') and (root / 'normal.rpy').exists()
        # A different process, stage and character must not affect reconstruction.
        other = ('--stage', '4', '--chara', '1', '--seed', '5678')
        loaded = run(126, *other, '--key', '5-6:115')
        same(original[-120:], loaded)
        # Repeated loads, a second slot and a save made after a load.
        repeats = run(233, *other, '--key', '1-2:115', '--key', '3-4:118',
                      '--key', '42-43:113', '--key', '122-123:115', '--key', '178-179:115')
        same(original[-120:], repeats[:120])
        same(original[-80:-25], repeats[120:175])
        same(original[-80:-26], repeats[175:])
        slot1 = root / 'th04_slot1.state'
        assert slot1.exists() and slot0.read_bytes() == saved
        run(30, *other, '--key', '3-4:115', '--save-replay', 'ineligible.rpy', reject=True)
        assert not (root / 'ineligible.rpy').exists()
        # A damaged file must not replace the current game or affect replay eligibility.
        damaged = bytearray(saved)
        damaged[-1] ^= 1
        # Also exercise rollback *after* the replacement stage has been built.
        # This run has no touches, tool changes or continues, so the final
        # uint16 is its last input. Recompute the TH04QS1 payload checksum.
        divergent = bytearray(saved)
        divergent[-2] ^= 4  # Change the last horizontal move.
        checksum = 2166136261
        for byte in divergent[12:]:
            checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
        struct.pack_into('<I', divergent, 8, checksum)
        for invalid in (damaged, saved[:40], b'', divergent):
            slot0.write_bytes(invalid)
            same(baseline, run(410, *start, '--key', '245-246:115', '--save-replay', 'safe.rpy'))
        print('PASS campaign, cross-stage, resave, corruption and replay eligibility')

        # At this seed the third miss occurs just before the stage 1 midboss.
        # The two menu confirmations are deliberately outside the replay stream.
        after_credit = run(3911, '--stage', '0', '--seed', '1234',
                           '--key', '3350-3355:90', '--key', '3365-3370:90',
                           '--key', '3500-3501:113', '--key', '3790-3791:115')
        assert after_credit[-1]['continues'] == 1
        same(after_credit[-410:-290], after_credit[-120:])
        print('PASS restored after continue')

        # Load from the title in a fresh process, decline Continue, then finish
        # name entry. Loading must preserve any stars imported from GENSOU.SCR.
        run(2702, '--stage', '0', '--seed', '1234', '--key', '155-2800:90',
            '--key', '2700-2701:113')
        finish = ('--key', '20-23:90', '--key', '395-396:115',
                  '--key', '2010-2014:90', '--key', '2025-2029:27', '--key', '2420-2423:27')
        scores = root / 'th04_score.dat'
        previous_flags = scores.read_bytes()[-10:]
        run(2450, *finish)
        data = scores.read_bytes()
        assert struct.unpack_from('<i', data, 10*15+10)[0]*10 == 106650
        assert struct.unpack_from('<i', data, 11*15+10)[0]*10 == 100000
        assert data[-10:] == previous_flags
        # Reset first place in this scratch profile so the same score would qualify.
        # Even a brief use of invincibility before the save must still count.
        data = bytearray(data)
        struct.pack_into('<i', data, 10*15+10, 10000)
        scores.write_bytes(data)
        run(2702, '--stage', '0', '--seed', '1234', '--key', '155-2800:90',
            '--key', '4-12:162', '--key', '5-6:112', '--key', '10-11:112', '--key', '2700-2701:113')
        run(2450, *finish)
        assert scores.read_bytes() == data
        print('PASS restored score persisted, clear flags unchanged, assisted score excluded')

        fairy = run(450, '--stage', '5', '--practice', '--warp', '1', '--seed', '147',
                    '--key', '330-331:113')
        assert fairy[0]['frame'] == 1400 and slot0.read_bytes().startswith(b'TH04QS2\0')
        same(fairy[-120:], run(122, *other, '--key', '1-2:115'))
        print('PASS stage 6 red fairy quick state')

        for stage in range(7):
            # Exercise each boss, practice start, invincibility and an in-flight bomb.
            start = ('--stage', str(stage), '--chara', str(stage % 2), '--practice',
                     '--warp', '2', '--section', '0', '--seed', '147',
                     '--key', '3-6:163', '--key', '4-5:112', '--key', '16-272:90', '--key', '187-202:39',
                     '--key', '283-285:88', '--key', '330-331:113')
            slot0.unlink(missing_ok=True)
            # Capture only the last frame so host render timings cannot affect
            # the trace. Compare all game pixels except the slot notice and FPS.
            live, restored = root / 'live.png', root / 'restored.png'
            first = run(450, *start, '--capture', f'449:{live}')
            assert slot0.exists(), stage
            second = run(122, *other, '--key', '1-2:115', '--capture', f'121:{restored}')
            same(first[-120:], second)
            with Image.open(live) as a, Image.open(restored) as b:
                assert a.size == b.size == (640, 480)
                rect = (0, 56, 640, 456)
                assert a.crop(rect).tobytes() == b.crop(rect).tobytes(), ('restored image', stage)
            print('PASS practice stage', stage+1, 'frames', len(second))


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--exe', type=Path, default=Path('build/th04-port.exe'))
    p.add_argument('--assets', type=Path, default=Path('build/GENSO'))
    args = p.parse_args()
    check(args.exe.resolve(), args.assets.resolve())
