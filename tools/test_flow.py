"""Offline tests for continuous retail and port comparisons. No game files needed."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent / 'audit'))
from capture_flow import EVENT, SIZE, check_events, compare_snapshot, timeline
from flow_run import HEADER, SCENE_FIELDS, ScratchCheck, scenes_match
from search_routes import BOSS, SHOTS, observe, wanted


class FlowTests(unittest.TestCase):
    def test_resident_score_and_inventory(self):
        r = bytearray(76)
        r[:11] = b'HUMAConfig\0'
        r[28:37] = bytes([255, 3, 0, 5, 7, 2, 0, 0, 0])
        struct.pack_into('<5H', r, 38, 3354, 22, 5, 1, 0)
        struct.pack_into('<I', r, 68, 3353)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'events.bin').write_bytes(EVENT.pack(2, 0xe85a, 0, 0, 0, 0, 3353, r))
            event, = timeline(root)
            self.assertEqual((event['score'], event['items_collected']), (27503, 5))
            self.assertEqual((event['total_frames'], event['std_frames']), (3353, 3354))

    def test_stage_boundary_required(self):
        names = 'op logo_done title main load play settled load play'.split()
        events = [dict(event=n, stage=4 if i < 6 else 5) for i, n in enumerate(names)]
        check_events(events, 4, 5, 0, False)
        with self.assertRaises(ValueError):
            check_events(events[:6] + events[7:], 4, 5, 0, False)
        events[-1]['stage'] = 4
        with self.assertRaises(ValueError):
            check_events(events, 4, 5, 0, False)

    def test_reject_partial_frame_in_total_and_missing_staff(self):
        stats = dict.fromkeys(SCENE_FIELDS, 0)
        stats.update(stage=6, total_frames=1681, std_frames=1682, sequence=2)
        rows = [[dict(stats, id=i)[key] for key in SCENE_FIELDS] for i in [4, 5, 15, 11, 7, 6, 2]]
        events = [dict(stats, event=name) for name in ('play','maine')]
        scenes_match(events, rows, {}, False, 254)
        with self.assertRaises(ValueError):
            scenes_match(events, rows[:2]+rows[3:], {}, False, 254)
        rows[1][SCENE_FIELDS.index('total_frames')] += 1
        with self.assertRaises(ValueError):
            scenes_match(events, rows, {}, False, 254)

    def test_stack_boundary_never_hides_active_or_decoded_change(self):
        raw = bytearray(SIZE)
        HEADER.pack_into(raw, 0, 1, 0, 0xab9e, 0, 0, 0x32340)
        sp = (1, 0, 0x3e100, 0xffa, 0x32340)
        top = HEADER.size + 0xcdba
        for i in (0, 8192, top - 49, top, SIZE - 1):
            changed = raw.copy()
            changed[i] = 1
            with self.assertRaises(ValueError):
                compare_snapshot(raw, changed, sp, 1, 0)
        changed = raw.copy()
        changed[top - 1] = 1
        with patch('compare.decode', side_effect=[{}, {}]):
            self.assertEqual(compare_snapshot(raw, changed, sp, 1, 0)[0]['offset'], '0xcdb9')
        with patch('compare.decode', side_effect=[{}, {'score': 1}]):
            with self.assertRaises(ValueError):
                compare_snapshot(raw, changed, sp, 1, 0)

    def test_unowned_angles_only_before_first_write(self):
        key = 'boss_private.rightAngle'
        pos = HEADER.size + 0xbced
        raw = bytearray(SIZE)
        raw[pos] = 5
        check = ScratchCheck(2, raw)
        ref = dict(boss_state=[[0,5,17]], boss_private=dict(mode=0), frame=1)
        check.observe(raw, ref, [(key,0,5,0)])
        self.assertFalse(check.evidence)
        raw[pos] = 235
        ref.update(boss_private=dict(mode=1), frame=2)
        check.observe(raw, ref, [])
        self.assertEqual(check.evidence[key]['count'], 1)
        check.observe(raw, ref, [(key,0,235,0)])
        self.assertEqual(check.evidence[key]['count'], 1)

    def test_changed_scratch_before_assignment_is_an_error(self):
        raw = bytearray(SIZE)
        key = 'boss.hp'
        pos = HEADER.size + 0x53d6
        struct.pack_into('<h', raw, pos, -10)
        check = ScratchCheck(5, raw)
        ref = dict(boss_state=[[0,0,1]], boss_private={}, frame=1)
        check.observe(raw, ref, [(key,0,-10,0)])
        raw[pos] = 7
        check.observe(raw, ref, [(key,0,7,0)])
        ref['boss_state'] = [[0,2,0]]
        check.observe(raw, ref, [])
        self.assertFalse(check.evidence)

    def test_search_closes_only_confirmed_goals(self):
        def file(name):
            return dict(functions=[[1, '', name, 3, '0']], lines=[[2, '0']])
        report = dict(files={BOSS:file('CBossStage1::Phase2()'), SHOTS:file('CCharaBullet::AllocateTail()')})
        self.assertEqual(list(wanted(report)), ['orange', 'pool'])
        report['cases'] = [dict(search=dict(target='pool'))]
        self.assertEqual(list(wanted(report)), ['orange'])

    def test_defeat_before_timeout_is_not_success(self):
        rows = [dict(type='frame', frame=i, boss_state=[[0,p,0]], boss_private=dict(turns=15))
                for i,p in enumerate([2,3,4,5])]
        rows[2]['boss_state'][0][2] = 600
        self.assertIsNone(observe(rows, 'orange'))
        rows[2]['boss_state'][0][2] = 601
        self.assertEqual(observe(rows, 'orange')['attack_frames'], 601)

    def test_pool_writes_require_tail(self):
        rows = [dict(type='frame', frame=i, shot_tail=[]) for i in range(3)]
        self.assertIsNone(observe(rows, 'pool'))
        for r in rows[1:]:
            r['shot_tail'] = [[0,1,2,3,4,5,6]]
        self.assertEqual(observe(rows, 'pool')['writes'], [[1,rows[1]['shot_tail']]])
