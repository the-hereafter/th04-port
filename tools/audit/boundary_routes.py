"""Search the retail game for a miss, then bracket the deathbomb deadline."""
import argparse
import json
from pathlib import Path

from capture_stage import encode, run, verify_repeat
from compare import decode, SIZE


def read_frames(folder, stage):
    with (folder / 'oracle.bin').open('rb') as stream:
        index = 0
        while raw := stream.read(SIZE):
            row = decode(raw, stage, index, single=True, extended=True)
            if index:
                yield row
            index += 1


def first_miss(frames):
    hit = None
    for i, row in enumerate(frames):
        if row['hit'] and not row['invinc']:
            hit = i
        if row['misses']:
            if hit is None or i <= hit or row['miss_time'] != 32:
                raise ValueError('Unrecognized first miss')
            return hit, i
    raise ValueError('No miss found in search budget')


def evidence(frames, hit, deadline, saved):
    if (len(frames) <= deadline + 1 or not frames[hit]['hit']
            or frames[deadline-1]['miss_time'] != 33):
        raise ValueError('Missing hit or wrong precondition')
    before = frames[deadline-1]
    if saved:
        after = frames[deadline]
        if (not after['bombing'] or after['bombs'] != before['bombs'] - 1
                or after['miss_time'] or after['misses'] or after['lives'] != before['lives']):
            raise ValueError('Deathbomb failed at expected boundary')
        return dict(hit=hit, rescued=deadline)
    if (frames[deadline]['miss_time'] != 32 or frames[deadline]['misses'] != 1
            or frames[deadline+1]['bombing'] or frames[deadline+1]['bombs'] != before['bombs']):
        raise ValueError('Late bomb did not leave the player in the miss sequence')
    respawn = next((i for i in range(deadline+1, len(frames))
                    if frames[i]['lives'] == before['lives'] - 1 and not frames[i]['miss_time']
                    and frames[i]['invinc']), None)
    if respawn is None:
        raise ValueError('No respawn')
    off = next((i for i in range(respawn+1, len(frames)) if not frames[i]['invinc']), None)
    if off is None:
        raise ValueError('Did not see invincibility end')
    return dict(hit=hit, miss=deadline, respawn=respawn, vulnerable=off)


def capture_pair(assets, folder, plan):
    second = folder.with_name(folder.name + '-repeat')
    run(assets, folder, plan)
    run(assets, second, plan)
    receipt = verify_repeat(folder, second)
    (folder / 'repeat.json').write_text(json.dumps(receipt, indent=2))


def generate(assets, root, stage, budget, search=None):
    settings = dict(stage=stage-1, rank=1, player=0, shot=0, lives=3, bombs=2, power=1, turbo=1, seed=318)
    seed = encode(settings, [0]*budget, False)
    if search is None:
        search = root / f'search{stage}'
        run(assets, search, seed)
    elif (search / 'stage.bin').read_bytes() != seed:
        raise ValueError('Wrong search conditions')
    hit, deadline = first_miss(read_frames(search, stage))
    cases = []
    for suffix, delay, turbo in [('save', 0, 1), ('late', 1, 1), ('slow', 1, 0)]:
        keys = [0]*(deadline+201)
        keys[deadline+delay] = 16
        name = f's{stage}-{suffix}'
        folder = root / name
        plan = encode(dict(settings, turbo=turbo), keys, False)
        capture_pair(assets, folder, plan)
        frames = list(read_frames(folder, stage))
        if len(frames) != len(keys) or frames[deadline+delay]['input_key_det'] != 16:
            raise ValueError('Truncated boundary probe or missing bomb')
        proof = evidence(frames, hit, deadline, delay == 0)
        target = dict(name=name, stage=stage, end='input_end', turbo=turbo,
                      bomb=deadline+delay, events=proof)
        (folder / 'goal.json').write_text(json.dumps(target, indent=2))
        print(target, flush=True)
        cases.append(target)
    return cases


def weapon_plan(player, shot):
    settings = dict(stage=0, rank=1, player=player, shot=shot, lives=3, bombs=2,
                    power=128, turbo=1, seed=318)
    return encode(settings, [32]*120, False)


def weapons(root, assets=None):
    cases = []
    for player in (0, 1):
        outcomes = []
        for shot in (0, 1):
            name = f'p{player}{shot}'
            folder = root / name
            plan = weapon_plan(player, shot)
            if assets is not None:
                capture_pair(assets, folder, plan)
            if (folder / 'stage.bin').read_bytes() != plan:
                raise ValueError('Unexpected full-power input')
            frames = list(read_frames(folder, 1))
            if (len(frames) != 120 or not frames[0]['shots'] or
                    any(f['input_key_det'] != 32 or f['shot_level'] != 9 for f in frames)):
                raise ValueError('Missing full-power fire')
            outcomes.append([(f['shots'], f['shot_laser']) for f in frames])
            cases.append((name, folder, 1, 'input_end'))
            print(name, 'opening shots', len(frames[0]['shots']),
                  'lasers', len(frames[0]['shot_laser']), flush=True)
        if outcomes[0] == outcomes[1]:
            raise ValueError('No observable difference between weapons')
    return cases


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('genso', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--stage', type=int, choices=[4, 5], nargs='+', default=[4, 5])
    parser.add_argument('--budget', type=int, default=1400)
    parser.add_argument('--weapons', action='store_true',
                        help='Instead probe both weapons at maximum power on stage 1')
    args = parser.parse_args()
    root = args.output.resolve()
    root.mkdir(parents=True, exist_ok=False)
    if args.weapons:
        weapons(root, args.genso.resolve())
        return
    cases = []
    for stage in dict.fromkeys(args.stage):
        cases.extend(generate(args.genso.resolve(), root, stage, args.budget))
    (root / 'cases.json').write_text(json.dumps(cases, indent=2))


if __name__ == '__main__':
    main()
