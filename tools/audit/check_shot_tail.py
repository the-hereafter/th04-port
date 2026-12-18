"""Verify TH04's post-pool writes on the fixed Extra Reimu B audit route."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from capture_original import HEADER, SIZE

PLAN = 'b4f800744c45ef66892446fbf77a253867664edba767233f9ffbf96eec28355e'
# th04_main.asm:30375-30397. These records overlap other data, so the
# decoding below is specific to this route, before any boss transition.
TAIL = HEADER.size + 0xb55e + 68 * 18
SHOT = struct.Struct('<BBhh4xhhHBx')
EXPECTED = {8158: 2, 8224: 3, 8230: 4, 8302: 6, 8320: 7}


def verify(capture, run):
    if hashlib.sha256((capture / 'stage.bin').read_bytes()).hexdigest() != PLAN:
        raise ValueError('Expected the frozen extra-reimu-b-tail.plan (logic only)')
    changes = {}
    count = 0
    with (capture / 'oracle.bin').open('rb') as retail, (run / 'demo.jsonl').open('rb') as trace:
        for index in range(8351):
            snapshot = retail.read(SIZE)
            if len(snapshot) != SIZE:
                raise ValueError(f'Short retail snapshot {index}')
            row = json.loads(next(trace))
            frame = index - 1  # Both formats include one initialization snapshot.
            if index and row['frame'] != frame:
                raise ValueError(f'Unexpected frame at snapshot {index}')
            expected = []
            for i in range(10):
                flag, age, *values = SHOT.unpack_from(snapshot, TAIL + i * SHOT.size)
                if flag:
                    if flag != 1 or age or i != len(expected):
                        raise ValueError(f'Unexpected retail tail at frame {frame}, slot {i}')
                    expected.append([i, *values])
            actual = row.get('shot_tail', [])
            if actual != expected:
                raise ValueError(f'Frame {frame}: retail {expected}, port {actual}')
            if len(expected) != count:
                count = changes[frame] = len(expected)
        if retail.read(1) or trace.read(1) or changes != EXPECTED:
            raise ValueError(f'Unexpected capture length or write sequence: {changes}')
    print('8350 frames verified, cumulative tail writes', changes)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('run', type=Path)
    args = parser.parse_args()
    verify(args.capture, args.run)
