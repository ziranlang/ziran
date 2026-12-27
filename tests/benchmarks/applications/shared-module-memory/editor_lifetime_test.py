"""Replay real historical editor samples and exercise rejection paths."""
from contextlib import redirect_stdout
from io import StringIO
import json
from pathlib import Path
import tempfile
import unittest

from editor_lifetime import report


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
