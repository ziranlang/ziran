"""Check the diagnostic parser, child supervision and journal without touching the compiler."""
import copy
import json
import os
from pathlib import Path
import runpy
import sys
import tempfile
import unittest

app = runpy.run_path(str(Path(__file__).with_name('held-app.py')))


def wire(rounds):
    lines = ['HELD_ROUND ' + json.dumps(r) for r in rounds] + [f'HELD_DONE {len(rounds)}']
    return ('\n'.join(lines) + '\n').encode()


class Test(unittest.TestCase):
    def test_recorded(self):
        for case in ('chain', 'forward', 'replacement', 'snapshot'):
            old = app['REVIEW'][case]
            row = app['parse'](wire(old['round_data']), True)
            self.assertEqual(row['totals'], old['totals'])
            self.assertLessEqual(row['replay_dormant'], row['replay_actions'])
        self.assertEqual(app['parse'](b'', False), {})
        for log in (b'', b'HELD_DONE 0\n', b'HELD_ROUND {}\n', b'unexpected\n'):
            with self.assertRaises(ValueError):
                app['parse'](log, True)

    def test_rejected(self):
        for defect in ('block', 'slots', 'padding', 'fraction', 'extra', 'eligibility', 'unrecognized'):
            rounds = copy.deepcopy(app['REVIEW']['replacement']['round_data'])
            if defect == 'block':
                for r in rounds:
                    r['block_bytes'] += 9232
            elif defect in ('slots', 'padding'):
                for r in rounds:
                    r[defect] += 1
            elif defect in ('fraction', 'extra'):
                for r in rounds:
                    r['result_bytes'] += 1 if defect == 'fraction' else 48
            elif defect == 'eligibility':
                next(row for row in rounds[0]['rows'] if row[3] == 0)[-1] = 1
            else:
                rounds[0]['unknown'] = 1
            with self.assertRaises(ValueError, msg=defect):
                app['parse'](wire(rounds), True)

    def test_journal(self):
        with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
            folder = Path(tmp)
            path = folder/'reserved.json'
            app['publish'](path, {'original': True})
            with self.assertRaises(FileExistsError):
                app['publish'](path, {})
            self.assertEqual(json.loads(path.read_text()), {'original': True})
            with self.assertRaises(FileNotFoundError):
                app['execute'](folder, 'metered')
            failed = folder/'metered.json'
            self.assertFalse(json.loads(failed.read_text())['valid'])
            self.assertTrue((folder/'metered.start.json').exists())
            with self.assertRaises(ValueError):
                app['execute'](folder, 'metered')

    def test_process(self):
        def run(script, timeout=5):
            return app['command']([sys.executable, '-c', script], app['HERE'], {}, metrics, timeout)

        metrics = {}
        self.assertEqual(run('import sys;sys.stderr.write("ok")'), b'ok')
        self.assertEqual(metrics['exit'], 0)
        with self.assertRaises(ValueError):
            run('import sys;sys.stderr.write("Permission denied PRIVATE");sys.exit(2)')
        self.assertEqual(metrics['stderr_categories'], ['permission denied'])
        self.assertNotIn('PRIVATE', json.dumps(metrics))
        for script, timeout in [('raise SystemExit(5)', 5), ('import time;time.sleep(10)', .1),
                                ('import sys;sys.stderr.write("a"*300000)', 5)]:
            with self.assertRaises(ValueError):
                run(script, timeout)
            self.assertLessEqual(metrics['stderr_bytes'], app['LIMIT'] + 8192)
            self.assertNotIn('stderr', metrics)
        self.assertTrue(metrics['overflow'])

    def test_identity(self):
        for fn, fields in [('compare', ('sources', 'references', 'image')),
                           ('match_build', ('inputs', 'revision', 'tools', 'patch', 'config'))]:
            row = dict.fromkeys(fields, 'before')
            app[fn](row, row)
            for key in fields:
                with self.assertRaises(ValueError):
                    app[fn](row, dict(row, **{key: 'after'}))


if __name__ == '__main__':
    unittest.main()
