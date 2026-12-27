"""Replay real historical editor samples and exercise rejection paths."""
from contextlib import redirect_stdout
from io import StringIO
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch
from types import SimpleNamespace

from editor_lifetime import report, reject_swap
from editor_cycles import backing, check_replacement
from editor_stress import focus_editor, sample_tree


class LifetimeTest(unittest.TestCase):
    def setUp(self):
        root = Path(__file__).resolve().parent
        with (root/'results/editor-lifetime.jsonl').open() as stream:
            self.header, *self.rows, self.end = map(json.loads, stream)

    def replay(self):
        with tempfile.TemporaryDirectory() as tmp, redirect_stdout(StringIO()) as output:
            path = Path(tmp)/'samples.jsonl'
            with path.open('w') as stream:
                for row in (self.header, *self.rows, self.end):
                    print(json.dumps(row), file=stream)
            report(path)
            return output.getvalue()

    def test_metrics(self):
        self.assertNotIn('combined sampled PSS', self.replay())
        for r in self.rows:
            i = r['round']
            r.update(pss={'A': 100000+i, 'B': 200000}, ticks={'A': i, 'B': i*2})
            r['seconds']['A'] = i
            r['resources']['A'][-1] = i if i % 20 else 999
        result = self.replay()
        self.assertIn('median and maximum 300120.5 300240', result)
        self.assertIn('median, p95, max 120.5 228 240', result)
        self.assertIn('first and last sample 478', result)
        self.assertIn(' 20.0 999 999', result)
        self.rows[9]['ticks']['B'] = 1
        with self.assertRaisesRegex(ValueError, 'CPU'):
            self.replay()
        self.rows[9]['ticks']['B'] = 20
        del self.rows[9]['pss']
        with self.assertRaisesRegex(ValueError, 'PSS'):
            self.replay()

    def test_tree_accounting(self):
        app = {'proc': SimpleNamespace(pid=os.getpid(), poll=lambda: None)}
        resources, dirty, pss, swap = sample_tree(app)
        self.assertGreaterEqual(resources[-1], dirty)
        self.assertGreater(pss, 0)
        self.assertGreaterEqual(swap, 0)
        readings = [dict(Private_Clean=3, Private_Dirty=7, Pss=12, SwapPss=0),
                    dict(Private_Clean=2, Private_Dirty=5, Pss=8, SwapPss=1)]
        with patch('editor_stress.pilot.tree', return_value=[os.getpid(), os.getppid()]), \
                patch('editor_stress.pilot.rollup', side_effect=readings) as rollup:
            resources, dirty, pss, swap = sample_tree(app)
        self.assertEqual(rollup.call_count, 2)
        self.assertEqual((resources[-1], dirty, pss, swap), (17, 12, 20, 1))
        with self.assertRaisesRegex(ValueError, 'swapped B at startup'):
            reject_swap({'A': 0, 'B': swap}, 'startup')

    def test_interrupted_sample(self):
        app = {'proc': SimpleNamespace(pid=os.getpid(), poll=lambda: None)}
        memory = dict(Private_Clean=3, Private_Dirty=7, Pss=12, SwapPss=0)
        with patch('editor_stress.pilot.tree', side_effect=[[os.getpid(), os.getppid()], [os.getpid()]]), \
                patch('editor_stress.pilot.rollup', side_effect=[memory, ProcessLookupError(), memory]):
            self.assertEqual(sample_tree(app)[1:], (7, 12, 0))
        memory['SwapPss'] = 1
        with patch('editor_stress.pilot.tree', return_value=[os.getpid(), os.getppid()]), \
                patch('editor_stress.pilot.rollup', side_effect=[memory, FileNotFoundError()]), \
                self.assertRaisesRegex(RuntimeError, 'swap'):
            sample_tree(app)

    def test_readiness(self):
        conn = Mock()
        app = dict(proc=SimpleNamespace(poll=lambda: None), window=object(), path=Mock(), env={})
        conn.get_input_focus.side_effect = [SimpleNamespace(focus=None), SimpleNamespace(focus=app['window'])]
        with patch('editor_stress.pilot.focus') as focus:
            focus_editor(conn, app)
            self.assertEqual(focus.call_count, 2)
        before = SimpleNamespace(st_dev=1, st_ino=2)
        app['path'].stat.side_effect = [before, SimpleNamespace(st_dev=1, st_ino=3)]
        with patch('editor_cycles.pilot.check', side_effect=ValueError('wrong cells')) as check, \
                self.assertRaisesRegex(ValueError, 'wrong cells'):
            check_replacement(app, before, 42)
        check.assert_called_once()
        with patch('editor_cycles.read_backing', side_effect=[None, (1, 2, 0), None]):
            self.assertEqual(backing(app, {}, None), (1, 2, 0))
            with self.assertRaisesRegex(RuntimeError, 'missing image'):
                backing(app, {}, None)

    def test_dirty(self):
        for r in self.rows:
            r['dirty'] = {'A': r['round'] if r['round'] % 20 else 900, 'B': 0}
        self.assertIn(' 20.0 900 900', self.replay())
        for bad in [-1, self.rows[3]['resources']['A'][-1]+1, True, None]:
            self.rows[3]['dirty']['A'] = bad
            with self.assertRaisesRegex(ValueError, 'private dirty'):
                self.replay()
        del self.rows[3]['dirty']
        with self.assertRaisesRegex(ValueError, 'private dirty'):
            self.replay()

    def test_rejections(self):
        for field, value, error in [('seconds', float('nan'), 'time'), ('swap', 1, 'swapped')]:
            self.rows[10][field]['A'] = value
            with self.assertRaisesRegex(ValueError, error):
                self.replay()
            self.rows[10][field]['A'] = 1 if field == 'seconds' else 0
        self.rows.pop()
        with self.assertRaisesRegex(ValueError, 'incomplete'):
            self.replay()


if __name__ == '__main__':
    unittest.main()
