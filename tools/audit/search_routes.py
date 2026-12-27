"""Use a coverage gap to choose an input search, then verify the goal on retail frames."""
import argparse
from pathlib import Path
import json
import struct
import tempfile

from capture_stage import encode, unpack_plan, run, verify_repeat, digest, HERE
from compare import SIZE, decode
from flow_run import launch
from check_shot_tail import SHOT, TAIL

BOSS='Game/Stage/Boss/BossStage1.cpp'
SHOTS='Game/Stage/CharaBullet/CharaBullet.cpp'


def wanted(report):
    files=report['files']
    confirmed={c['search']['target'] for c in report.get('cases',[]) if 'search' in c}
    for path,name,needle in [(BOSS,'orange','CBossStage1::Phase2()'),
                              (SHOTS,'pool','CCharaBullet::AllocateTail()')]:
        if name in confirmed:
            continue
        group=files[path]
        fn,=[r for r in group['functions'] if r[2].endswith(needle)]
        if any(fn[0]<=n<=fn[3] and not int(m) for n,m in group['lines']):
            yield name


def candidates(goal, path):
    if goal not in ('orange','pool'):
        raise ValueError('Unknown search goal')
    if goal=='orange':
        opt,keys=unpack_plan(path.read_bytes(),0)
        if len(keys)<6500:
            raise ValueError('Need a first-stage prefix through frame 6500')
        for stop in (6500,6300,6000):
            for movement in (0,4,8):
                yield encode(dict(opt,lives=6),keys[:stop]+[movement]*(11086-stop),False)
    else:
        opt,keys=unpack_plan(path.read_bytes(),6)
        if len(keys)<8300:
            raise ValueError('Need an Extra prefix through frame 8300')
        for stop in (8050,8100,8140,8200,8300):
            for direction in (0,1,2,4,8):
                yield encode(opt,keys[:stop]+[32|direction]*(8350-stop),False)


def retail_rows(folder,stage):
    with (folder/'oracle.bin').open('rb') as f:
        i=0
        while raw:=f.read(SIZE):
            r=decode(raw,stage,i,single=True,extended=True)
            if stage==7:
                # Only valid before Extra's boss aliases these bytes.
                if r['boss_state']:
                    raise ValueError('Shot tail probe reached overlapping boss storage')
                r['shot_tail']=[]
                for j in range(10):
                    flag,age,*fields=SHOT.unpack_from(raw,TAIL+j*SHOT.size)
                    if flag:
                        if flag!=1 or age or j!=len(r['shot_tail']):
                            raise ValueError('Ambiguous Extra tail')
                        r['shot_tail'].append([j,*fields])
            yield r
            i+=1


def observe(rows,goal):
    turns=0
    phases={}
    top=0
    transition=[]
    last=None
    for row in rows:
        if row['type']!='frame':
            continue
        if goal=='pool':
            tail=row.get('shot_tail',[])
            if tail!=last and tail:
                transition.append([row['frame'],tail])
            last=tail
        elif row['boss_state']:
            boss=row['boss_state'][0]
            phase=boss[1]
            if phase==2:
                turns=max(turns,row['boss_private']['turns'])
            if phase==4:
                top=max(top,boss[2])
            phases.setdefault(str(phase),row['frame'])
    if goal=='pool':
        return dict(writes=transition) if transition else None
    if turns==15 and top==601 and '3' in phases and '5' in phases:
        return dict(phases=phases,last_turn=turns,attack_frames=top)
    return None


def search(exe,assets,path,goal,dest,budget):
    dest.mkdir(parents=True,exist_ok=False)
    stage=1 if goal=='orange' else 7
    for trial,plan in enumerate(candidates(goal,path),1):
        if trial>budget:
            break
        with tempfile.TemporaryDirectory(dir=dest) as t:
            d=Path(t)/'win'
            if not launch(exe,assets,d,plan,{stage:plan[44:]},searching=True):
                continue
            with (d/'demo.jsonl').open() as f:
                proof=observe(map(json.loads,f),goal)
        if proof:
            (dest/'candidate.plan').write_bytes(plan)
            record=dict(target=goal,trial=trial,budget=budget,source=digest(path),exe=digest(exe),
                        candidate=digest(dest/'candidate.plan'),proof=proof)
            (dest/'search.json').write_text(json.dumps(record,indent=2))
            print(goal,trial,str(proof)[:180],flush=True)
            return plan,record
    raise ValueError(f'No candidate reached {goal} in budget')


def confirm(assets,folder,db):
    record=json.loads((folder/'search.json').read_text())
    if digest(folder/'candidate.plan')!=record['candidate']:
        raise ValueError('Candidate changed after search')
    plan=(folder/'candidate.plan').read_bytes()
    first,second=folder/'retail',folder/'retail-repeat'
    for d in (first,second):
        run(assets,d,plan,exe=db)
    receipt=verify_repeat(first,second)
    proof=observe(retail_rows(first,plan[0]+1),record['target'])
    if not proof or proof!=record['proof']:
        raise ValueError('Goal differs on retail')
    (first/'repeat.json').write_text(json.dumps(receipt,indent=2))
    (first/'search.json').write_text(json.dumps(record,indent=2))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('coverage',type=Path)
    p.add_argument('output',type=Path)
    p.add_argument('--exe',type=Path,required=True)
    p.add_argument('--genso',type=Path,default=Path('../th04-recorder-kit/GENSO'))
    p.add_argument('--stage1',type=Path,help='Frozen first-stage route, tested with normal1rb')
    p.add_argument('--extra',type=Path,default=HERE/'extra-reimu-b-tail.plan')
    p.add_argument('--target',choices=['orange','pool','all'],default='all')
    p.add_argument('--budget',type=int,default=25)
    p.add_argument('--confirm',action='store_true')
    p.add_argument('--dosbox',type=Path)
    args=p.parse_args()
    report=json.loads(args.coverage.read_text())
    for goal in wanted(report):
        if args.target not in ('all',goal):
            continue
        src=args.stage1 if goal=='orange' else args.extra
        if not src:
            p.error('Pass --stage1 for the Orange search')
        out=(args.output/goal).resolve()
        search(args.exe,args.genso,src,goal,out,args.budget)
        if args.confirm:
            confirm(args.genso.resolve(),out,args.dosbox.resolve() if args.dosbox else None)


if __name__=='__main__':
    main()
