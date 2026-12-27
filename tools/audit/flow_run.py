"""Replay a retail chain using the offline input driver and the actual Windows scheme switcher."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys

from capture_stage import digest, unpack_plan, rec, HEADER, SIZE
from compare import compare, decode
from run_stage import valid_exit
from capture_flow import read, save, timeline, verify


def launch(exe, assets, target, plan, controls, *, cold=False, end=False, searching=False):
    target.mkdir(parents=True, exist_ok=False)
    first = plan[0]+1
    opt, _ = unpack_plan(plan, first-1)
    if list(controls) != list(range(first, first+len(controls))) or not controls:
        raise ValueError('Missing stage controls')
    (target / 'stage.bin').write_bytes(plan)
    for stage, data in controls.items():
        if not data or len(data)%2 or len(data)>131070:
            raise ValueError('Invalid input length')
        (target / f'keys{stage}.bin').write_bytes(data)
    ticks = sum(len(k)//2+900 for k in controls.values())
    env = {k:v for k,v in os.environ.items() if not k.startswith('TH04_')}
    env.update(TH04_FLOW_KEYS='1', TH04_AUDIT_OBJECTS='1')
    if searching:
        env['TH04_SEARCH']='1'
    cmd = [exe.resolve(), '--assets', assets.resolve(), '--stage', str(first-1),
           '--chara', str(opt['player']), '--shot', str(opt['shot']), '--seed', str(opt['seed']),
           '--mute', '--dump-trace', 'demo.jsonl', '--smoke-frames', str(ticks)]
    if cold:
        if first!=1 or (opt['player'], opt['shot'], opt['seed'])!=(0,0,10):
            raise ValueError('Cold OP requires Reimu A, seed 10')
        env['TH04_FLOW_BOOT']='1'
        local=target/'GENSO'
        local.mkdir()
        for file in ('東方幻想.郷','幻想郷ED.DAT','GENSOU.SCR'):
            if (assets/file).is_file():
                shutil.copyfile(assets/file,local/file)
        cfg=bytearray((assets/'MIKO.CFG').read_bytes())
        cfg[:3]=bytes([opt['rank'],opt['lives'],opt['bombs']])
        cfg[5]=opt['turbo']
        cfg[9]=sum(cfg[:6])
        (local/'MIKO.CFG').write_bytes(cfg)
        cmd=[exe.resolve(),'--assets',local.resolve(),*cmd[cmd.index('--mute'):]]
    if end:
        cmd[-1]=str(ticks+36000)
    with (target / 'windows.log').open('wb') as log:
        subprocess.run(cmd, env=env, cwd=target, stdout=log, stderr=log, check=True, timeout=480)
    scenes = [list(map(int, line.split())) for line in (target/'scenes.txt').read_text().splitlines()]
    if cold:
        shutil.rmtree(local)
    if searching and [s[1] for s in scenes if s[0]==4]==[*controls,max(controls)+1]:
        return []
    if [s[1] for s in scenes if s[0]==4] != list(controls):
        raise ValueError(f'Wrong sequence or missing flow driver: {scenes}')
    return scenes


def terminal(data, stage, frame, row):
    code = data[-256+48]
    h = HEADER.unpack_from(data)
    if len(data)!=SIZE or h[:3]!=(stage,frame,0xe7fd) or not valid_exit(stage,code):
        raise ValueError('Invalid partial MAIN body')
    raw = rec.decode_dgroup(data[HEADER.size:-256], lambda _: data[-256:], False)
    clear = code==255 or (stage,code)==(5,254)
    expected = {k:raw[k] for k in 'frame stage rank px py lives bombs power continues bombs_used score total_frames std_frames'.split()}
    expected.update(misses=raw['miss_count'], stage_exit=1 if clear else 3, next_stage=int(clear),
                    input_key_det=h[3], input_shift=h[4])
    if clear and (not row['boss_state'] or row['boss_state'][0][1]!=255):
        raise ValueError('Boss defeat missing at MAIN exit')
    return code, [(k,None,v,row[k]) for k,v in expected.items() if row[k]!=v]


# Windows original scene IDs plus an audit marker at StartStaff().
SCENE_FIELDS = ('id stage rank char shot lives bombs power score_units continues total_frames '
                'misses bombs_used sequence seed ticks std_frames items_spawned items_collected '
                'points max_points enemies_gone enemies_killed graze score').split()


def scenes_match(events, scenes, settings, cold, code):
    rows = [dict(zip(SCENE_FIELDS, s, strict=True)) for s in scenes]
    play = [e for e in events if e['event']=='play']
    ids = ([1,2,3] if cold else []) + [4]*len(play)
    if code is not None:
        # In the port the replay prompt is an extra scene. ID 14 is the
        # post-registration evaluation for a run that didn't reach an ending.
        if code==0:
            ids += [7,14]
            if 6 in [r['id'] for r in rows]:
                ids.append(6)
            ids.append(2)
        else:
            ids += [5,15,11]
            if any(e['event']=='congratulations' for e in events):
                ids.append(12)
            ids += [7,6,2]
    actual = [r['id'] for r in rows]
    if ids != actual:
        raise ValueError(f'Wrong Windows scene order: {actual}, expected {ids}')
    if cold and rows[2]['seed']!=settings['seed']:
        raise ValueError('Wrong title timer')
    settled=[e for e in events if e['event']=='settled']
    for a,b in zip(settled,play[1:],strict=True):
        if any(a[k]!=b[k] for k in ('stage','rank','char','shot','lives','bombs','misses','bombs_used')):
            raise ValueError('Resident state changed between settlement and next stage')
    for a,b in zip(play, (r for r in rows if r['id']==4), strict=True):
        for key in ('stage','rank','char','shot','lives','bombs'):
            if a[key]!=b[key]:
                raise ValueError(f"Wrong stage {a['stage']} {key}: {a[key]} vs {b[key]}")
    if code is None:
        return {}
    last=next(e for e in events if e['event']=='maine')
    stats=('stage rank char shot lives bombs score misses bombs_used total_frames std_frames '
           'items_spawned items_collected points max_points enemies_gone enemies_killed graze').split()
    first=next(r for r in rows if r['id'] in (5,7))
    for key in stats:
        if first[key]!=last[key]:
            raise ValueError(f'Wrong MAINE {key}: {first[key]} vs {last[key]}')
    if first['sequence']!={0:0,254:2,255:3}[code]:
        raise ValueError('Wrong ending')
    return {k:last[k] for k in stats}


# Previous-stage scratch storage, address relative to DS, type and first
# owning write (phase, post-update timer). Never suppress a comparison.
SCRATCH = {
    2:{'boss_private.rightAngle':(0xbced,'B',5,17), 'boss_private.leftAngle':(0xbcec,'B',5,17)},
    3:{'boss_private.moveAngle':(0x53de,'B',3,1)},
    4:{'boss_private.reflectTick':(0xbceb,'B',2,0)},
    5:{'boss_private.pelletAngle':(0xbced,'B',17,49), 'boss.hp':(0x53d6,'h',2,0)},
    6:{'boss.hp':(0x53d6,'h',2,0)},
}


class ScratchCheck:
    def __init__(self, stage, previous):
        self.active = {}
        self.evidence = {}
        if previous:
            for key,(offset,fmt,phase,timer) in SCRATCH.get(stage,{}).items():
                loc=HEADER.size+offset
                field=struct.Struct('<'+fmt)
                self.active[key]=(field,loc,field.unpack_from(previous,loc)[0],phase,timer,0)

    def observe(self, data, ref, changes):
        for key in list(self.active):
            field,loc,old,phase,timer,count=self.active[key]
            boss=ref['boss_state']
            new=field.unpack_from(data,loc)[0]
            # Stage 2 runs a movement pass at the same phase/timer
            # before FinalStacks owns the two angles (mode 1).
            owner=not key.endswith(('rightAngle','leftAngle')) or ref['boss_private'].get('mode')==1
            if boss and owner and boss[0][1:3]==[phase,timer]:
                # Only label the prefix after observing the owning write
                # align on both sides. Later differences are always failures.
                if count and new!=old and not any(k==key for k,*_ in changes):
                    self.evidence[key]=dict(count=count, previous=old, first_write=ref['frame'],
                                            phase=phase, timer=timer, value=new)
                del self.active[key]
            elif old!=new or (boss and (key,0,old,0) not in changes):
                del self.active[key]
            elif boss:
                self.active[key]=(field,loc,old,phase,timer,count+1)


def compare_chain(src, target, controls, scenes, *, partial=False):
    totals, first = Counter(), {}
    previous=None
    residual=Counter()
    accepted=[]
    events=timeline(src)
    meta=read(src/'flow.json')
    summary = dict(stages=[], differences=totals, first=first, scenes=scenes)
    with (target/'demo.jsonl').open('rb') as stream:
        def record(stage, frame, changes):
            for field, slot, a, b in changes:
                totals[field]+=1
                first.setdefault(field, dict(stage=stage, frame=frame, slot=slot, retail=a, windows=b))
        for stage, keys in controls.items():
            oracle = src/f'oracle{stage}.bin'
            count, rem = divmod(oracle.stat().st_size, SIZE)
            final = stage==max(controls)
            end = final and (src/'terminal.bin').exists() and not partial
            if rem or count<2 or len(keys)!=2*(count-1+end):
                raise ValueError('Unexpected oracle length')
            stats = dict(stage=stage, frames=count-1, keys=digest(target/f'keys{stage}.bin'))
            before = totals.copy()
            scratch=ScratchCheck(stage,previous)
            affected=0
            shot_frames=0
            with oracle.open('rb') as f:
                for i in range(count):
                    row = json.loads(next(stream))
                    data=f.read(SIZE)
                    ref = decode(data, stage, i, single=True, extended=True)
                    if (row['type'],row['frame'],row['stage'])!=(ref['type'],ref['frame'],stage-1):
                        raise ValueError('Wrong frame sequence')
                    if i:
                        k = struct.unpack_from('<H',keys,2*(i-1))[0]
                        if (ref['input_key_det'],ref['input_shift'])!=(k&~192,(k>>6)&1):
                            raise ValueError('Wrong retail controls')
                    changes=list(compare(ref,row))
                    # MAIN byte_256A2, Reimu A/B option firing cycle.
                    if not meta['settings']['player'] and row['burst_index']!=data[HEADER.size+0x4362]:
                        changes.append(('burst_index',None,data[HEADER.size+0x4362],row['burst_index']))
                    if changes:
                        affected+=1
                        shot_frames+=int(any(k.startswith('shot.') for k,*_ in changes))
                    if scratch.active:
                        scratch.observe(data,ref,changes)
                    if i and row['continues']>continues:
                        accepted.append((stage,i-1))
                    continues=row['continues']
                    record(stage,i-1,changes)
                    if not i:
                        stats['entry'] = {k:ref[k] for k in (
                            'score score_delta power lives bombs misses bombs_used continues playperf '
                            'extends_gained total_frames std_frames bomb_frame lcg_seed ring_crc32 ring_p').split()}
                previous=data
                if not final and ref['quit']!=2:
                    raise ValueError('Missing retail Q_NEXT_STAGE')
            if end:
                code, issues = terminal((src/'terminal.bin').read_bytes(),stage,count-1,json.loads(next(stream)))
                record(stage,count-1,issues)
                summary['exit'] = code
                if (7 if code==0 else 5) not in [s[0] for s in scenes]:
                    raise ValueError('Windows did not enter the expected scene')
            stats.update(affected=affected,shot_frames=shot_frames,prior_storage=scratch.evidence)
            residual.update({k:v['count'] for k,v in scratch.evidence.items()})
            stats['differences']=totals-before
            summary['stages'].append(stats)
            print('stage',stage,count-1,dict(stats['differences']),flush=True)
        if stream.readline():
            raise ValueError('Unexpected extra Windows frames')
    if accepted!=[(e['stage'],e['frame']) for e in events if e['event']=='continue']:
        raise ValueError(f'Continue decisions disagree: {accepted}')
    ending=scenes_match(events,scenes,meta['settings'],meta['cold'],summary.get('exit'))
    summary.update(ending=ending,continues=accepted,prior_storage=residual,unexplained=totals-residual,
                   events=[e['event'] for e in events])
    save(target/'logic.json',summary)
    return summary


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('capture',type=Path)
    p.add_argument('output',type=Path)
    p.add_argument('--exe',type=Path,required=True)
    p.add_argument('--genso',type=Path,default=Path('../th04-recorder-kit/GENSO'))
    p.add_argument('--allow-dead-stack', action='store_true')
    p.add_argument('--allow-inactive', action='store_true')
    args=p.parse_args()
    src=args.capture
    proof=verify(src,args.allow_dead_stack)
    meta=read(src/'flow.json')
    for name in ('東方幻想.郷','幻想郷ED.DAT','MIKO.CFG','GENSOU.SCR'):
        if name in meta['assets'] and digest(args.genso/name)!=meta['assets'][name]:
            raise ValueError(f'Asset mismatch: {name}')
    exe_hash=digest(args.exe)
    plan=(src/'stage.bin').read_bytes()
    controls={int(k.stem[-1]):k.read_bytes() for k in sorted(src.glob('keys[1-6].bin'))}
    cold=meta['cold']
    scenes=launch(args.exe,args.genso,args.output,plan,controls,cold=cold,end=(src/'terminal.bin').exists())
    report=compare_chain(src,args.output,controls,scenes)
    if digest(args.exe)!=exe_hash:
        raise ValueError('Windows driver changed')
    save(args.output/'verified.json',dict(repeat=proof,exe=exe_hash,trace=digest(args.output/'demo.jsonl'),
                                    report=digest(args.output/'logic.json'),scenes=digest(args.output/'scenes.txt')))
    return int(bool(report['unexplained' if args.allow_inactive else 'differences']))


if __name__=='__main__':
    sys.exit(main())
