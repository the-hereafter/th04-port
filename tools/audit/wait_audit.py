"""Check MAIN slowdown requests at their point of use, not after reset."""
from collections import Counter
import json
import struct

from capture_original import HEADER, SIZE

# Stage body, delay factor, AX at AC4B, Count1 at AAF2, AX at AAFE,
# Count2 delta over the wait (16-bit). Count1 and the factor reset immediately.
WAIT = struct.Struct('<6I')


def read_waits(root, count):
    data = (root / 'timing.bin').read_bytes()
    if len(data) != count * WAIT.size or not count:
        raise ValueError('Timing trace missing frames. Rebuild the audit DOSBox-X')
    for i, row in enumerate(WAIT.iter_unpack(data)):
        frame, factor, elapsed, entry, last, ticks = row
        if (i != frame or factor < 1 or last < factor or entry < elapsed or last < entry
                or last - entry > ticks):
            raise ValueError(f'Invalid MAIN wait at frame {i}: {row}')
        yield row


def validate_retail(root, count):
    with (root / 'oracle.bin').open('rb') as f:
        previous = struct.unpack_from('<I', f.read(SIZE), HEADER.size + 0x1860)[0]
        for frame, factor, elapsed, *_ in read_waits(root, count):
            raw = f.read(SIZE)
            current = struct.unpack_from('<I', raw, HEADER.size + 0x1860)[0]
            if (current - previous) % (1 << 32) != int(elapsed >= factor):
                raise ValueError(f'Retail slow frame accumulator mismatch at {frame}')
            previous = current


def compare_waits(src, target, count):
    validate_retail(src, count)
    requests, scans = Counter(), Counter()
    issues = []
    with (target / 'demo.jsonl').open('rb') as f:
        if json.loads(next(f))['type'] != 'stage_init':
            raise ValueError('Missing stage initialization')
        for frame, factor, elapsed, entry, last, ticks in read_waits(src, count):
            row = json.loads(next(f))
            if row['type'] != 'frame' or row['frame'] != frame:
                raise ValueError('Timing frame order changed')
            requests[factor] += 1
            scans[ticks] += 1
            if row['slowdown'] != factor:
                issues.append(dict(frame=frame, original=factor, port=row['slowdown']))
        if f.readline():
            raise ValueError('Extra timing frame')
    result = dict(frames=count, requests=requests, retail_wait_ticks=scans, mismatches=issues)
    (target / 'timing.json').write_text(json.dumps(result, indent=2))
    return result
