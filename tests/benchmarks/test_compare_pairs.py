"""Exercise the offline comparison on the actual page baselines."""
from pathlib import Path
import unittest

from compare_pairs import ASSETS, CATALOG, SOURCE, distill_run, gui_delta, read, runtime_delta


class ComparisonTest(unittest.TestCase):
    def test_baseline_against_itself(self):
        old = read(SOURCE)
        result = runtime_delta(old, old)
        self.assertEqual(result['samples'], 3776)
        self.assertEqual(len(result['rows']), 59)
        for row in result['rows']:
            self.assertFalse(row['new'])
            for metric in row['metrics'].values():
                self.assertEqual(metric['change_pct'], 0 if metric['before'] else None)

    def test_reject_incompatible_input_and_corrupted_samples(self):
        old, new = read(SOURCE), read(SOURCE)
        new['stdin']['bytes'] += 1
        with self.assertRaisesRegex(ValueError, 'stdin'):
            runtime_delta(old, new)
        new['stdin'] = old['stdin']
        new['matrix']['io']['zx01']['samples'].pop()
        with self.assertRaisesRegex(ValueError, 'Incomplete sample'):
            runtime_delta(old, new)

    def test_latest_gui_pairs(self):
        run = distill_run(SOURCE.with_name('gui.json'))
        result = gui_delta(read(ASSETS / 'gui-benchmarks.json'), run, read(Path(CATALOG)))
        self.assertFalse(result['missing'])
        self.assertEqual(len({row['app'] for row in result['rows']}), 6)
        for row in result['rows']:
            for side in ('native', 'web'):
                self.assertEqual(row[side]['before'], row[side]['after'])

    def test_only_full_gui_pairs(self):
        old = read(ASSETS / 'gui-benchmarks.json')
        old['runs'] = [run for run in old['runs'] if run['id'] == 'gui-current-20261218']
        run = distill_run(Path(__file__).parent / 'suites/gui-current-20261218.json')
        result = gui_delta(old, run, read(Path(CATALOG)))
        self.assertEqual(set(result['missing']), {'diary', 'practice', 'breeze', 'mui'})
        self.assertEqual({row['app'] for row in result['rows']}, {'counter', 'account-forms'})
        for row in result['rows']:
            for side in ('native', 'web'):
                self.assertEqual(row[side]['before'], row[side]['after'])
        run['apps']['counter']['web']['visits'] = 2
        with self.assertRaisesRegex(ValueError, 'Incomplete web'):
            gui_delta(old, run, read(Path(CATALOG)))


if __name__ == '__main__':
    unittest.main()
