"""No game files or emulator required for these workflow checks."""
import copy
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent / 'audit'))
from boundary_routes import evidence, first_miss
from coverage_cases import OBJECTS, inventory, r10, verify_counts, verify_input
from coverage_report import add_file, files_report, new_stats, viewer
from capture_stage import encode
from wait_audit import HEADER, SIZE, WAIT, compare_waits, read_waits, validate_retail


class WorkflowTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)

    def test_catalog_and_plan(self):
        catalog = list(r10(self.root))
        self.assertEqual(len(catalog), 37)
        self.assertEqual(len(set(x[0] for x in catalog)), 37)
        settings = dict(stage=3, rank=1, shot=0, player=0, power=1, lives=3,
                        bombs=2, seed=318, turbo=0, count=2)
        (self.root / 'stage.bin').write_bytes(encode(settings, [0, 16], False))
        meta = dict(settings=settings, termination='input_end', frames=2, complete=True)
        (self.root / 'capture.json').write_text(json.dumps(meta))
        with self.assertRaises(ValueError):
            verify_input(self.root, 4, 'input_end')
        (self.root / 'repeat.json').write_text('{}')
        self.assertEqual(verify_input(self.root, 4, 'input_end'), meta)
        with self.assertRaises(ValueError):
            verify_input(self.root, 4, 'bad')
        settings['turbo'] = 1
        (self.root / 'capture.json').write_text(json.dumps(meta))
        with self.assertRaises(ValueError):
            verify_input(self.root, 4, 'input_end')

    def test_scenario_uses_consumed_controls_and_retail_character(self):
        from coverage_report import scenario
        settings = dict(stage=0, rank=1, shot=0, player=1, power=128,
                        lives=3, bombs=2, seed=318, turbo=1)
        init = dict(type='stage_init', resident_stage=0, resident_rank=1, shottype=0,
                    playchar_ascii=49, power=128, lives=3, bombs=2, turbo_mode=1)
        frame = dict(type='frame', frame=0, segment=1, input_key_det=32, input_shift=0)
        p = self.root / 'input.jsonl'
        p.write_text(json.dumps(init) + '\n' + json.dumps(frame))
        first = scenario(p, settings, 1)
        self.assertEqual(first, scenario(p, dict(settings, video=1, count=200), 1))
        with self.assertRaises(ValueError):
            scenario(p, dict(settings, shot=1), 1)
        frame['input_shift'] = 1
        p.write_text(json.dumps(init) + '\n' + json.dumps(frame))
        self.assertNotEqual(first, scenario(p, settings, 1))

    def test_distinct_weapon_effect_required(self):
        from unittest.mock import patch
        from boundary_routes import weapon_plan, weapons
        for player in (0, 1):
            for shot in (0, 1):
                p = self.root / f'p{player}{shot}'
                p.mkdir()
                (p / 'stage.bin').write_bytes(weapon_plan(player, shot))

        def fire(path, stage):
            return [dict(shots=[[int(path.name[-1])]], shot_laser=[],
                         shot_level=9, input_key_det=32)]*120
        with patch('boundary_routes.read_frames', side_effect=fire):
            self.assertEqual(len(weapons(self.root)), 4)
        with patch('boundary_routes.read_frames', return_value=fire(self.root / 'p00', 1)):
            with self.assertRaisesRegex(ValueError, 'No observable difference'):
                weapons(self.root)

    def test_requires_all_linked_objects_only(self):
        (self.root / 'th04-coverage.sources').write_text('Game/a.cpp\nGame/b.cpp\n')
        (self.root / 'th04-coverage.map').write_text('libth04_engine.a(a.cpp.obj)\n')
        linked, excluded = inventory(self.root)
        self.assertEqual((linked, excluded), (['Game/a.cpp'], ['Game/b.cpp']))
        d = self.root / 'counts' / OBJECTS / 'Game'
        d.mkdir(parents=True)
        with self.assertRaises(ValueError):
            verify_counts(self.root, linked)
        (d / 'a.cpp.gcda').touch()
        verify_counts(self.root, linked)
        (d / 'b.cpp.gcda').touch()
        with self.assertRaises(ValueError):
            verify_counts(self.root, linked)

    def test_union_and_exception_edges(self):
        stats = new_stats()
        edges = [dict(source_block_id=i//2, destination_block_id=i+2,
                      count=int(i==0), throw=i==3) for i in range(4)]
        item = dict(functions=[dict(start_line=1, end_line=2, name='f', demangled_name='f()',
                                    execution_count=1)],
                    lines=[dict(line_number=2, function_name='f', count=1, branches=edges)])
        add_file(stats, item, 1)
        add_file(stats, item, 1)
        edges[0]['count'], edges[1]['count'] = 0, 1
        add_file(stats, item, 1 << 40)
        result = files_report({'a':stats})['a']
        self.assertEqual(result['lines'], [[2, str(1 + (1 << 40))]])
        self.assertEqual(len(result['functions']), 1)
        self.assertEqual(len(result['exception']), 2)
        self.assertEqual([r[-1] for r in result['branches']], ['1', str(1 << 40)])

    def test_viewer_escapes_code(self):
        (self.root / 'staged').mkdir()
        (self.root / 'staged/x.cpp').write_text('// </script><script>bad()</script>\n')
        viewer(self.root, {'files':{'x.cpp':{'lines':[[1, '1']]}}}, self.root)
        html = (self.root / 'index.html').read_text(encoding='utf8')
        self.assertNotIn('<script>bad()', html)
        self.assertNotIn('__DATA__', html)

    def test_deadline_is_an_event_not_just_a_frame(self):
        base = dict(hit=0, invinc=0, miss_time=0, lives=3, misses=0, bombs=2, bombing=0)
        frames = [dict(base, hit=1), dict(base, miss_time=33),
                  dict(base, miss_time=32, misses=1), dict(base, miss_time=31, misses=1),
                  dict(base, lives=2, invinc=1), dict(base, lives=2)]
        self.assertEqual(first_miss(frames), (0, 2))
        self.assertEqual(evidence(frames, 0, 2, False)['vulnerable'], 5)
        with self.assertRaises(ValueError):
            evidence(frames[:-1], 0, 2, False)
        with self.assertRaises(ValueError):
            evidence(frames, 0, 2, True)
        rescue = copy.deepcopy(frames)
        rescue[2] = dict(base, bombs=1, bombing=1)
        self.assertEqual(evidence(rescue, 0, 2, True)['rescued'], 2)
        with self.assertRaises(ValueError):
            first_miss([base])

    def test_retail_delay_before_reset(self):
        (self.root / 'timing.bin').write_bytes(WAIT.pack(0, 2, 0, 0, 2, 2)
                                               + WAIT.pack(1, 1, 1, 1, 1, 0))
        raw = bytearray(3*SIZE)
        struct.pack_into('<I', raw, 2*SIZE + HEADER.size + 0x1860, 1)
        (self.root / 'oracle.bin').write_bytes(raw)
        win = [dict(type='stage_init'), dict(frame=0, type='frame', slowdown=2),
               dict(frame=1, type='frame', slowdown=1)]
        def evaluate():
            (self.root / 'demo.jsonl').write_text('\n'.join(map(json.dumps, win)))
            return compare_waits(self.root, self.root, 2)['mismatches']
        self.assertEqual(evaluate(), [])
        win[1]['slowdown'] = 1
        self.assertEqual(evaluate(), [dict(frame=0, original=2, port=1)])
        (self.root / 'oracle.bin').write_bytes(bytes(3*SIZE))
        with self.assertRaises(ValueError):
            validate_retail(self.root, 2)

    def test_wrong_wait_reaches_standard_issue_report(self):
        from compare import audit, decode
        oracle, port = bytearray(), []
        for idx in (0, 1):
            raw = bytearray(SIZE)
            HEADER.pack_into(raw, 0, 1, idx, 0xacf7 if idx else 0xab9e, 0, 0, 0x40000)
            raw[HEADER.size + 0x538a] = idx
            raw[HEADER.size + 0xba89] = 5
            raw[-256:-245] = b'HUMAConfig\0'
            oracle.extend(raw)
            row = decode(raw, 1, idx, single=True, extended=True)
            port.append(json.dumps(dict(row, demo=0)))
        (self.root / 'oracle.bin').write_bytes(oracle)
        (self.root / 'demo.jsonl').write_text('\n'.join(port))
        waits = dict(mismatches=[dict(frame=0, original=2, port=1)])
        report = audit(self.root, self.root, 1, False, 1, single=True, extended=True, timing=waits)
        self.assertEqual(report['affected'], {'wait_request': 1})
        self.assertEqual(json.loads((self.root / 'issues.jsonl').read_text())['frame'], 0)

    def test_wait_stream_rejects_truncation_wrong_order_and_early_exit(self):
        for data in (b'', WAIT.pack(1, 1, 0, 0, 1, 1), WAIT.pack(0, 2, 0, 0, 1, 1)):
            (self.root / 'timing.bin').write_bytes(data)
            with self.assertRaises(ValueError):
                list(read_waits(self.root, 1))
