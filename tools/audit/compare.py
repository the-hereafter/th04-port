"""Compare PC-98 MAIN.EXE after score_update_and_render against CStage::FinishFrame."""
from collections import Counter
import argparse
import json
from pathlib import Path
import struct
import sys

from capture_original import HEADER, SIZE, rec
from zmbv_reader import T4FRReader

# th04_main.asm:8484-8492, retail module+0x11f3d clears 0xB2C dwords.
# th04/main/bullet/bullet.inc:51-79 and GAME=4 bullet.hpp:187-195.
BULLET = struct.Struct('<BBhh4xhh2xBBBB4xH')
BULLET_FIELDS = 'slot flag age x y vx vy speed angle spawn move patnum'.split()
# Retail zero-fill list, th04/main/enemy/enemy.inc and th04/main/spark.inc.
POOLS = (
    ('bullets','bullet',0x5a22,440,26,BULLET,BULLET_FIELDS),
    ('enemies','enemy',0x8a92,32,64,struct.Struct('<BBhh4xhh2xH8xBB34xB'),
     'slot flag age x y vx vy hp wait loop autofire'.split()),
    ('sparks','spark',0x53e2,96,16,struct.Struct('<BBhh4xhh'),
     'slot flag age x y vx vy'.split()),
    # th04/main/player/shots[bss].asm, th04/main/item/items[bss].asm.
    ('shots','shot',0xb55e,68,18,struct.Struct('<BBhh4xhhHB'),
     'slot flag age x y vx vy patnum damage'.split()),
    ('items','item',0xaf34,32,20,struct.Struct('<Bxhh4xhhBxHH'),
     'slot flag x y vx vy type patnum pulled'.split()),
)
OBJECTS = [(name,kind,count,fields) for name,kind,_,count,_,_,fields in POOLS] + [
    ('midboss','midboss',1,'slot phase frame x y vx vy hp'.split()),
    ('shot_laser','shot_laser',1,'slot style duration x y cycle'.split()),
]
STAGE_FIELDS = 'next_stage scroll_line scroll_speed scroll_fraction scroll_delta'.split()
CIRCLES = ('circles','circle',16,'slot flag age x y radius delta'.split())
BOSS = ('boss_state','boss',1,'slot phase frame x y vx vy hp patnum end_hp'.split())
FIELDS = ('stage rank turbo_mode px py input_key_det input_shift score score_delta score_delta_frame '
          'power lives bombs continues ring_p ring_crc32 lcg_seed playperf playperf_min playperf_max '
          'hit invinc respawn miss_time bombing bomb_frame shot_hit_counter stage_graze stage_point_items '
          'item_playperf_raise item_playperf_lower extends_gained item_drop_cycle bullet_template_angle '
          'misses bombs_used dream dream_score power_overflow').split()


def decode(raw, demo, index, *, single=False):
    if len(raw) != SIZE:
        raise ValueError(f'Incomplete record {demo}/{index}')
    num, frame, ip, key, shift, ds = HEADER.unpack_from(raw)
    if (num,frame,ip)!=(demo,index,0xacf7 if index else 0xab9e):
        raise ValueError(f'Expected DEMO{demo} record {index}, got {num}/{frame} @ {ip:x}')
    dg, resident = raw[HEADER.size:-256], raw[-256:]
    row = rec.decode_dgroup(dg, lambda _: resident, not index)
    if (not row or row['demo_num']!=(0 if single else demo) or row['frame']!=index or
            (single and (row['stage']!=demo-1 or row['resident_stage']!=demo-1+int(row['quit']==2)))):
        raise ValueError('Invalid resident or stage frame')
    row.update(type='frame' if index else 'stage_init', segment=demo, frame=max(0,index-1),
               input_key_det=key if index else 0, input_shift=shift if index else 0,
               input_source='stage_script' if single else 'post_DemoPlay', misses=row['miss_count'])
    for name,_,base,count,stride,layout,_ in POOLS:
        row[name]=[[i,*layout.unpack_from(dg,pos)] for i in range(count)
                   if dg[pos:=base+i*stride]]
    # th04/main/midboss/{funcs,vars}[bss].asm and th04_main.asm:1936-1963.
    x,y,vx,vy,hp,phase,t = struct.unpack_from('<hh4xhh2xhxBH',dg,0x53b4)
    row['midboss'] = [[0,phase,t,x,y,vx,vy,hp]] if dg[0x46b2] else []
    t,style,x,y = struct.unpack_from('<HBxhh',dg,0x42c8)
    row['shot_laser'] = [[0,style,t,x,y,dg[0x18da]]] if t else []
    if single:
        row['next_stage']=int(row['quit']==2)
        if not index:
            # option[bss].asm remains zero until the first player update.
            row['option_x'],row['option_y']=struct.unpack_from('<hh',dg,0x466c)
        # th04/main/circle.cpp:11-29. Circles store integer screen pixels.
        row['circles']=[]
        for i in range(16):
            flag,age,x,y,r,dr=struct.unpack_from('<BBhhhh',dg,0x9594+10*i)
            if flag:
                row['circles'].append([i,flag,age,(x-32)*16,(y-16)*16,r,dr])
        # sub_CCD6 writes the scroll accumulator after rendering.
        row['scroll_fraction'],row['scroll_speed'],row['scroll_line'],row['scroll_delta']=struct.unpack_from('<BBHh',dg,0x4276)
        # th04_main.asm:381-383,20253-20275 and th04/main/dialog/shared.cpp.
        # The update function is installed after the synchronous pre-boss dialog.
        active=dg[0xbcd0:0xbcd4]==dg[0xbcd8:0xbcdc] and any(dg[0xbcd0:0xbcd4])
        # TH04 boss.cpp:283-293 switches boss_update to gengetsu_update
        # without replacing the saved Mugetsu entry. Check both the switch
        # flag and the far address in the pinned retail MAIN image.
        # Retail MAIN+1E5B1 and +1E821 write BSB_gengetsu_started at BCDE.
        if not active and demo==7 and dg[0xbcde] and index:
            off,seg=struct.unpack_from('<HH',dg,0xbcd0)
            active=(16*seg+off==ds-0x21340+0x2026A)
        x,y,vx,vy,hp,pat,phase,t,end_hp=struct.unpack_from('<hh4xhhhBBH4xh',dg,0x53ca)
        row['boss_state']=[[0,phase,t,x,y,vx,vy,hp,pat,end_hp]] if active else []
    if index:
        del row['resident_hex']
    return row


def compare(a,b):
    for key in (FIELDS+STAGE_FIELDS if 'next_stage' in a else FIELDS):
        if key not in a or key not in b:
            raise ValueError('Unavailable: '+key)
        if a[key]!=b[key]:
            yield (key,None,a[key],b[key])
    for name,kind,count,fields in (OBJECTS+[BOSS,CIRCLES] if 'boss_state' in a else OBJECTS):
        def slots(row):
            pool = {obj[0]:obj for obj in row[name]}
            if (len(pool)!=len(row[name]) or any(len(obj)!=len(fields) or
                    not 0<=obj[0]<count for obj in pool.values())):
                raise ValueError('Invalid '+kind+' layout')
            return pool
        g,p=slots(a),slots(b)
        for slot in sorted(g.keys()|p.keys()):
            if slot not in g or slot not in p:
                yield (kind+'.presence',slot,g.get(slot),p.get(slot))
            elif g[slot]!=p[slot]:
                for key,x,y in zip(fields,g[slot],p[slot]):
                    if x!=y:
                        yield (kind+'.'+key,slot,x,y)


def audit(path, target, demo, video=True, count=3996, *, single=False):
    first, mismatches, affected = {}, Counter(), Counter()
    totals=Counter()
    if video:
        with T4FRReader(path/'oracle.t4fr', validate_rle=False) as g, T4FRReader(target/'demo.t4fr',validate_rle=False) as p:
            if [i for _,i in g.frames_in(demo)]!=list(range(count)) or p.frame_keys!=[(demo,i) for i in range(count)]:
                raise ValueError('Missing frame in video')
    with (path/'oracle.bin').open('rb') as src, (target/'demo.jsonl').open() as win, (target/'trace.jsonl').open('w') as trace, (target/'issues.jsonl').open('w') as issues:
        if not single:
            src.seek((demo-1)*3997*SIZE)
        for index in range(count+1):
            a=decode(src.read(SIZE),demo,index,single=single)
            b=json.loads(next(win))
            if (b['demo'],b['type'],b['frame'])!=(a['demo_num'],a['type'],a['frame']):
                raise ValueError('Windows trace sequence mismatch')
            trace.write(json.dumps(a,separators=(',',':'))+'\n')
            totals.update({pool[0]:len(a[pool[0]]) for pool in (OBJECTS+[BOSS,CIRCLES] if single else OBJECTS)})
            seen=set()
            for key,slot,x,y in compare(a,b):
                label=key if index else 'init.'+key
                issue=dict(frame=index-1,key=label,slot=slot,original=x,port=y)
                first.setdefault(label,issue)
                mismatches[label]+=1
                seen.add(label)
                issues.write(json.dumps(issue)+'\n')
            affected.update(seen)
        if (single or count==3996) and win.readline():
            raise ValueError('Unexpected additional Windows frame')
    report=dict(demo=0 if single else demo,segment=demo,frames=count,objects=totals["bullets"],pools=totals,affected=affected,mismatches=mismatches,first=first)
    (target/'logic.json').write_text(json.dumps(report,indent=2))
    print(demo,count,dict(totals),dict(affected))
    return report


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('original',type=Path)
    parser.add_argument('port',type=Path)
    args=parser.parse_args()
    manifest=json.loads((args.original/'capture.json').read_text())
    if not manifest['complete']:
        raise ValueError('Incomplete capture')
    reports=[audit(args.original,args.port/f'demo{i}',i) for i in range(1,manifest['count']+1)]
    sys.exit(int(any(r['affected'] for r in reports)))
