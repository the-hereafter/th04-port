"""Collect one continuous retail OP -> MAIN -> MAINE -> OP journey, or a stage prefix."""
import argparse
import json
from pathlib import Path
import os
import shutil
import struct
import subprocess
import tempfile

from capture_stage import DB, HERE, REVISION, SIZE, digest, encode, rec, unpack_plan

PROGRAMS = {'MAIN.EXE':rec.RETAIL_MAIN_SHA256,
            'OP.EXE':'8fc3b67fa8470de15b4f2844d5623d0a93d7922fac16d82a25a90a378b516b0f',
            'MAINE.EXE':'670de6ba907a2edbc1592de810acd92e5b89541d3dc35b70210171166d1713f8'}
EVENT = struct.Struct('<7I76s')
SITES = {
    1:{0xb3bc:'op',0xb40d:'logo_done',0xb44e:'title',0xa917:'select',0xa91e:'selected'},
    2:{0xab25:'main',0xaf4a:'load',0xab9e:'play',0xb29e:'settled',0xe7ca:'continue',
       0xe7d8:'give_up',0xe7fd:'exit',0xe85a:'save_stats'},
    3:{0xa117:'maine',0xa16c:'ending',0xa16f:'staff',0xa172:'verdict',0xa187:'congratulations',
       0xc814:'register',0xa281:'back',0xc0f8:'evaluation'}
}


def read(path):
    return json.loads(path.read_text(encoding='utf8'))


def save(path, obj):
    path.write_text(json.dumps(obj,indent=2),encoding='utf8')


def timeline(root):
    out = []
    for program,ip,poll,key,ds,res,body,r in EVENT.iter_unpack((root/'events.bin').read_bytes()):
        name = SITES[program].get(ip)
        if not name:
            continue
        if r[:11]!=b'HUMAConfig\0':
            raise ValueError('Missing resident signature')
        if name=='title' and out and out[-1]['event']=='title':
            continue
        out.append(dict(event=name, module=('OP','MAIN','MAINE')[program-1], ip=hex(ip), frame=body,
                        input_polls=poll, stage=r[17]+1, char=r[18]-48, shot=r[25], rank=r[15],
                        seed=struct.unpack_from('<I',r,20)[0], lives=r[11], bombs=r[13], misses=r[49],
                        bombs_used=r[50], end=r[48], score=sum(v*10**i for i,v in enumerate(r[29:37])), turbo=r[73],
                        std_frames=struct.unpack_from('<H',r,38)[0],
                        items_spawned=struct.unpack_from('<H',r,40)[0],
                        items_collected=struct.unpack_from('<H',r,42)[0],
                        points=struct.unpack_from('<H',r,44)[0],
                        max_points=struct.unpack_from('<H',r,46)[0],
                        enemies_gone=struct.unpack_from('<H',r,52)[0],
                        enemies_killed=struct.unpack_from('<H',r,54)[0],
                        graze=struct.unpack_from('<H',r,56)[0],
                        total_frames=struct.unpack_from('<I',r,68)[0]))
    return out


def check_events(events, first, last, code, cold):
    names=[e['event'] for e in events]
    chain=['op','logo_done','title']
    if cold:
        chain+=['select','selected']
    chain+=['main']
    for n in range(first,last+1):
        chain+=['load','play']
        if n!=last:
            chain+=['settled']
    if code>=256:
        chain+=['exit','save_stats','maine']
        if code in (510,511):
            chain+=['ending','staff','verdict']
            if code==511 or events[names.index('maine')]['rank']==0:
                chain+=['congratulations']
        chain+=['register','back','op','logo_done']
    ordered=[n for n in names if n not in ('continue','give_up','evaluation')]
    plays=[e for e in events if e['event']=='play']
    if ordered!=chain or [e['stage'] for e in plays]!=list(range(first,last+1)):
        raise ValueError(f'Wrong scene sequence: {ordered} vs {chain}')
    if cold:
        selected=events[names.index('selected')]
        start=events[names.index('main')]
        if any(selected[k]!=start[k] for k in ('char','shot','rank','seed','turbo')):
            raise ValueError('OP selection changed before MAIN')
    if code>=256:
        end=events[names.index('save_stats')]
        entry=events[names.index('maine')]
        if end['end']!=code-256 or any(end[k]!=entry[k] for k in (
                'end','char','shot','rank','stage','lives','bombs','score','misses','bombs_used','total_frames',
                'std_frames','items_spawned','items_collected','points','max_points','enemies_gone','enemies_killed','graze')):
            raise ValueError('MAIN -> MAINE resident transfer mismatch')


def capture(assets, root, exe, plan, inputs, *, cold=False, guide=False, timeout=3000):
    start=plan[0]+1
    opt,keys=unpack_plan(plan,start-1)
    last=start+len(inputs)
    if last>6 or list(inputs)!=list(range(start+1,last+1)) or plan[40] or (cold and start!=1):
        raise ValueError('Expected a non-video chain, stages 1..6')
    for n,b in inputs.items():
        if len(b)%2:
            raise ValueError('Truncated controls')
        encode(dict(opt,stage=n-1),[k for k, in struct.iter_unpack('<H',b)],False)
    if any(digest(assets/name)!=expected for name,expected in PROGRAMS.items()):
        raise ValueError('Unexpected retail binary')
    root.mkdir(parents=True,exist_ok=False)
    (root/'stage.bin').write_bytes(plan)
    files=list(PROGRAMS)+['東方幻想.郷','幻想郷ED.DAT','MIKO.CFG','GAME.BAT','GENSOU.SCR']
    files+=[p.name for p in assets.glob('*.COM')]
    meta=dict(version=1,complete=False,cold=cold,guided=guide,settings=opt,last=last,revision=REVISION,
              exe=digest(exe),assets={n:digest(assets/n) for n in sorted(files) if (assets/n).is_file()},
              hooks={n:digest(HERE/n) for n in ('th04_stage.inc','th04_flow.inc','build_dosbox.py')})
    save(root/'flow.json',meta)
    with tempfile.TemporaryDirectory(prefix='flow-',dir=root) as tmp:
        work=Path(tmp)
        guest=work/'GENSO'
        shutil.copytree(assets,guest)
        if cold:
            cfg=guest/'MIKO.CFG'
            data=bytearray(cfg.read_bytes())
            if len(data)!=10 or opt['rank']>3 or not 1<=opt['lives']<=6 or opt['bombs']>2:
                raise ValueError('Invalid regular-game config')
            data[:3]=bytes([opt['rank'],opt['lives'],opt['bombs']])
            data[5]=opt['turbo']
            data[9]=sum(data[:6])
            cfg.write_bytes(data)
            meta['config']=digest(cfg)
        font=assets.parent/'dosbox-x/FREECG98.bmp'
        if font.is_file():
            shutil.copy2(font,work)
            meta['font']=digest(font)
        rec.write_conf(work/'oracle.conf',guest,True,maximize=False,output='openglnb')
        meta['conf']=digest(work/'oracle.conf')
        (work/'stage.bin').write_bytes(plan)
        for n,data in inputs.items():
            (work/f'input{n}.bin').write_bytes(data)
        env={k:v for k,v in os.environ.items() if not k.startswith('TH04_')}
        env.update(TH04_FLOW=str(last),TH04_AUDIT='1',TH04_STAGE='1',TH04_FAST='1')
        if cold:
            env['TH04_COLD']='1'
        if guide:
            env['TH04_GUIDE']='1'
        with (root/'dosbox.log').open('wb') as log:
            proc=subprocess.Popen([exe,'-conf','oracle.conf','-fastlaunch'],cwd=work,env=env,
                                  stdout=log,stderr=log)
            try:
                proc.wait(timeout=timeout)
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    proc.wait()
                for f in work.glob('*.bin'):
                    if f.name!='stage.bin':
                        f.replace(root/f.name)
            if proc.returncode:
                raise RuntimeError(f'DOSBox-X failed: {proc.returncode}')
    count,code=struct.unpack('<II',(root/'complete.bin').read_bytes())
    stages=sorted(int(f.stem[-1]) for f in root.glob('oracle?.bin'))
    if stages!=list(range(start,last+1)) or not count or (code>=256)!=(root/'terminal.bin').exists():
        raise ValueError(f'Route ended early or failed at {stages}')
    for n in stages:
        length=(root/f'keys{n}.bin').stat().st_size
        if not length or length%2 or (root/f'oracle{n}.bin').stat().st_size!=SIZE*(length//2+1-int(n==last and code>=256)):
            raise ValueError(f'Invalid stage length: {n}')
        if not guide:
            source=plan[44:] if n==start else inputs[n]
            if (root/f'keys{n}.bin').read_bytes()!=source[:length]:
                raise ValueError('Scripted input changed')
    if (root/f'oracle{last}.bin').stat().st_size!=SIZE*(count+1):
        raise ValueError('Truncated last stage')
    events=timeline(root)
    save(root/'events.json',events)
    check_events(events,start,last,code,cold)
    if digest(exe)!=meta['exe']:
        raise ValueError('Emulator changed')
    meta.update(complete=True,exit=code,files={p.name:digest(p) for p in sorted(root.glob('*.bin'))})
    save(root/'flow.json',meta)
    return meta


STACK = struct.Struct('<5I')


def compare_snapshot(a, b, stack, stage, index):
    """Explicit opt-in only. Never ignore live stack, header, resident or decoded changes."""
    from compare import decode, HEADER
    n, frame, ss, sp, ds = stack
    if ((n, frame) != (stage, index) or ds != HEADER.unpack_from(a)[5]
            or ss-ds != 0xbdc0 or sp != 0xffa):
        raise ValueError('Unexpected stack at frame boundary')
    top = HEADER.size + ss - ds + sp
    # Restrict exceptions to the 48 bytes immediately below the observed SP.
    if len(a) != SIZE or len(b) != SIZE or a[:top-48] != b[:top-48] or a[top:] != b[top:]:
        raise ValueError(f'Non-stack difference in stage {stage} record {index}')
    if decode(a, stage, index, single=True, extended=True) != decode(b, stage, index, single=True, extended=True):
        raise ValueError('Decoded game state changed between runs')
    return [dict(stage=stage, record=index, offset=hex(i-HEADER.size), first=a[i], second=b[i])
            for i in range(top-48,top) if a[i]!=b[i]]


def verify(root, allow_dead_stack=False):
    other=root.with_name(root.name+'-repeat')
    a,b=[read(d/'flow.json') for d in (root,other)]
    if not (a['complete'] and b['complete']) or b['guided'] or any(a.get(k)!=b.get(k) for k in
            ('version','cold','settings','last','revision','exe','assets','hooks','config','font','conf','exit')):
        raise ValueError('Unverified flow metadata')
    first=a['settings']['stage']+1
    stages=range(first,a['last']+1)
    for d,m in ((root,a),(other,b)):
        if {p.name:digest(p) for p in sorted(d.glob('*.bin'))}!=m['files']:
            raise ValueError('Flow data changed after collection')
        if m['revision']!=REVISION or any(m['assets'].get(k)!=v for k,v in PROGRAMS.items()):
            raise ValueError('Wrong retail binaries or emulator revision')
        plan=(d/'stage.bin').read_bytes()
        if unpack_plan(plan,first-1)[0]!=m['settings'] or plan[40]:
            raise ValueError('Initial settings differ from plan')
        events=timeline(d)
        check_events(events,first,m['last'],m['exit'],m['cold'])
        if m['cold']:
            selected=next(e for e in events if e['event']=='selected')
            if any(selected[k]!=m['settings'][k] for k in ('shot','rank','seed','turbo')) or selected['char']!=m['settings']['player']:
                raise ValueError('Unexpected OP selection')
        count,code=struct.unpack('<II',(d/'complete.bin').read_bytes())
        if code!=m['exit'] or (code>=256)!=(d/'terminal.bin').is_file():
            raise ValueError('Missing completion boundary')
        for stage in stages:
            keys=(d/f'keys{stage}.bin').read_bytes()
            controls=plan[44:] if stage==first else (d/f'input{stage}.bin').read_bytes()
            if not keys or len(keys)%2 or (not m['guided'] and keys!=controls[:len(keys)]):
                raise ValueError('Missing or changed stage controls')
            frames=len(keys)//2-int(stage==m['last'] and code>=256)
            if ((d/f'oracle{stage}.bin').stat().st_size!=SIZE*(frames+1)
                    or (stage==m['last'] and frames!=count)):
                raise ValueError('Invalid stage length')
    def outputs(meta):
        return {k:v for k,v in meta['files'].items() if k!='stage.bin' and not k.startswith('input')}
    left,right=outputs(a),outputs(b)
    changed={k for k in left if left[k]!=right.get(k)}
    result=dict(identical=not changed,first=left,repeat=right,dead_stack=[])
    if left.keys()!=right.keys() or changed and (not allow_dead_stack or 'stack.bin' not in left
            or not changed.issubset({f'oracle{n}.bin' for n in stages})):
        raise ValueError('Non-reproducible outputs: '+str(sorted(changed)))
    if changed:
        stack=iter(STACK.iter_unpack((root/'stack.bin').read_bytes()))
        for n in stages:
            k=f'oracle{n}.bin'
            length=(root/k).stat().st_size//SIZE
            with (root/k).open('rb') as f,(other/k).open('rb') as g:
                for i in range(length):
                    boundary=next(stack)
                    if boundary[:2]!=(n,i):
                        raise ValueError('Misaligned stack log')
                    if k in changed:
                        x,y=f.read(SIZE),g.read(SIZE)
                        if x!=y:
                            result['dead_stack'].extend(compare_snapshot(x,y,boundary,n,i))
        if next(stack,None) is not None or not result['dead_stack']:
            raise ValueError('Unexplained snapshot difference')
    return result


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('genso',type=Path)
    p.add_argument('output',type=Path)
    p.add_argument('--exe',type=Path,default=DB/'bin/x64/Release/dosbox-x.exe')
    p.add_argument('--plan',type=Path,help='Override initial stage only, or use cold OP by default')
    p.add_argument('--next',type=Path,nargs='*',default=[],help='One raw keyboard file per subsequent stage')
    p.add_argument('--rank',type=int,choices=range(4),default=1)
    p.add_argument('--lives',type=int,choices=range(1,7),default=6)
    p.add_argument('--allow-dead-stack',action='store_true')
    p.add_argument('--repeat',action='store_true')
    p.add_argument('--ending',choices=['good','bad','score','prefix'],required=True)
    args=p.parse_args()
    src,root,exe=args.genso.resolve(),args.output.resolve(),args.exe.resolve()
    cold=not args.plan
    if cold:
        if args.next:
            p.error('Use --plan with --next')
        settings=dict(stage=0,rank=args.rank,player=0,shot=0,lives=args.lives,bombs=2,power=1,turbo=1,seed=10)
        plan=encode(settings,[0]*30000,False)
        inputs={n:bytes(60000) for n in range(2,7)}
    else:
        plan=args.plan.read_bytes()
        inputs={i:f.read_bytes() for i,f in enumerate(args.next,plan[0]+2)}
    m=capture(src,root,exe,plan,inputs,cold=cold,guide=cold)
    if m['exit']!={'good':511,'bad':510,'score':256,'prefix':0}[args.ending]:
        raise ValueError('Target ending not reached')
    if args.repeat:
        keys={n:(root/f'keys{n}.bin').read_bytes() for n in [plan[0]+1,*inputs]}
        first=keys.pop(plan[0]+1)
        fixed=encode(m['settings'],[k for k, in struct.iter_unpack('<H',first)],False)
        capture(src,root.with_name(root.name+'-repeat'),exe,fixed,keys,cold=cold)
        save(root/'repeat.json',verify(root,args.allow_dead_stack))
    print('Verified' if args.repeat else 'Captured',args.ending,'stage chain',plan[0]+1,'to',m['last'])


if __name__=='__main__':
    main()
