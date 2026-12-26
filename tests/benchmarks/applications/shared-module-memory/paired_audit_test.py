"""Headless audit regression tests with small, generated JSONL ledgers."""
import gzip
import json
from pathlib import Path
import tempfile
import unittest

from paired_audit import review, stats


class AuditTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.generate('AB')

    def generate(self, scenario, count=1):
        self.path = self.root / (scenario + '.jsonl')
        self.pairs, self.rows = [], []
        for i in range(count):
            order = scenario if i % 2 == 0 else scenario[::-1]
            pair = dict(index=i, order=order, inputs={'werk': 'a' * 64}, arms={}, reject=[], extra=1)
            self.pairs.append(pair)
            active = []
            stages = {}
            for app in order:
                active.append(app)
                stages['launch-' + app] = stages['frame-' + app] = active.copy()
            for stage in ('recalc', 'undo-save', 'idle'):
                stages[stage] = active.copy()
            for app in order:
                active.remove(app)
                stages['closed-' + app] = active.copy()
            for mode in (('eager', 'borrowed') if i % 4 < 2 else ('borrowed', 'eager')):
                name = f'{scenario}-{i}-{mode}'
                run = dict(run=name, startup={a: dict(frame_ms=5) for a in order},
                           exit=dict.fromkeys(order, 0), pss={}, reject=[])
                pair['arms'][mode] = run
                size = 10 if mode == 'eager' else 8
                for stage, apps in stages.items():
                    run['pss'][stage] = size * len(apps)
                    for app in apps:
                        edited = not stage.startswith(('launch-', 'frame-'))
                        digest = f'{ord(app) + 10 * edited:064x}' if app in 'AB' else None
                        self.rows.append(dict(run=name, arm=app, checkpoint=stage, pid=ord(app),
                                              start_ticks=1, sample_ns=len(self.rows), category='rollup',
                                              frame_ms=None if stage == 'launch-' + app else 5,
                                              document=digest, Pss=size, Rss=20, Private_Dirty=3,
                                              outside=[], SwapPss=0, optional=True))

    def audit(self):
        self.path.write_text(''.join(json.dumps(pair) + '\n' for pair in self.pairs))
        with gzip.open(str(self.path) + '.gz', 'wt') as stream:
            for row in self.rows:
                print(json.dumps(row), file=stream)
        return review(self.path)

    def test_primary(self):
        self.generate('AB', 12)
        for pair in self.pairs:
            pair['planned'] = 12
        result = self.audit()
        self.assertFalse(result['exploratory'])
        self.assertEqual(result['accepted_balance']['first']['BA']['borrowed'], 3)
        idle = result['metrics']['idle_kib']
        self.assertEqual(idle['bootstrap95'], [4, 4])
        self.assertEqual(idle['paired_percent'], 20)

    def test_percent_uses_eager_median(self):
        self.generate('B', 2)
        for row in self.rows:
            if row['run'] == 'B-1-eager' and row['checkpoint'] == 'idle':
                row['Pss'] = 20
        self.pairs[1]['arms']['eager']['pss']['idle'] = 20
        # Median saving 7 KiB over median eager 15 KiB.
        self.assertEqual(self.audit()['metrics']['idle_kib']['paired_percent'], 46.667)

    def test_statistics_are_paired(self):
        result = stats([(10, 9), (100, 101), (101, 1)])
        self.assertEqual(result['paired'], 1)
        self.assertEqual(result['bootstrap95'], [-1, 100])
        self.assertEqual(result['p95'], [101, 101])

    def test_rejection(self):
        self.generate('B', 4)
        pair = self.pairs[-1]
        pair['reject'] = ['borrowed']
        run = pair['arms']['borrowed']
        run.update(reject=['TimeoutExpired'], pss={}, startup={}, exit={})
        self.rows = [r for r in self.rows if r['run'] != run['run']]
        result = self.audit()
        self.assertEqual(result['accepted'], 3)
        self.assertEqual(result['rejected'][0]['reasons'], {'borrowed': ['TimeoutExpired']})
        self.assertTrue(result['attempted_balance']['balanced'])
        self.assertFalse(result['accepted_balance']['balanced'])
        pair['reject'] = []
        with self.assertRaisesRegex(ValueError, 'rejection'):
            self.audit()

    def test_unrelated(self):
        self.generate('CD')
        self.assertEqual(self.audit()['accepted'], 1)
        self.rows[0]['document'] = 'a' * 64
        with self.assertRaisesRegex(ValueError, 'unexpected document'):
            self.audit()

    def test_document_separation(self):
        for row in self.rows:
            if row['arm'] == 'B':
                row['document'] = f"{int(row['document'], 16) - 1:064x}"
        with self.assertRaisesRegex(ValueError, 'shared document'):
            self.audit()

    def test_corrupt_rollups(self):
        for field, value in [('Pss', 9), ('SwapPss', 1), ('outside', ['Rss']),
                             ('frame_ms', 99), ('document', None), ('start_ticks', 7)]:
            with self.subTest(field=field), self.assertRaises(ValueError):
                self.generate('AB')
                self.rows[1][field] = value
                self.audit()
        self.generate('AB')
        self.rows.append(self.rows[0])
        with self.assertRaisesRegex(ValueError, 'duplicate'):
            self.audit()

    def test_order_and_inputs(self):
        self.generate('AB', 4)
        self.pairs[1]['inputs'] = {'werk': 'b' * 64}
        with self.assertRaisesRegex(ValueError, 'inputs'):
            self.audit()
        self.pairs[1]['inputs'] = self.pairs[0]['inputs']
        self.pairs[1]['arms'] = dict(reversed(self.pairs[1]['arms'].items()))
        with self.assertRaisesRegex(ValueError, 'mode order'):
            self.audit()


if __name__ == '__main__':
    unittest.main()
