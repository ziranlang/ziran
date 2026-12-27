"""Check diagnostic coverage and reject incomplete or ambiguous phase logs."""
import unittest

import render_phases as phases


class PhaseTests(unittest.TestCase):
    def test_instrument(self):
        source = phases.run.SOURCE.read_text(encoding='utf-8')
        result = phases.instrument(source)
        self.assertEqual(result.count('phases[#phases + 1] ='), 6)
        self.assertEqual(result.count('    world:update(1 / 60)\n'), 2)
        self.assertIn('for step = 2, 120 do world:update(1 / 60) end', result)
        self.assertIn('for tick = 2, 60 do world:update(1 / 60) end', result)
        self.assertEqual(result.count('world:destroy()'), 2)
        with self.assertRaises(ValueError):
            phases.instrument(source.replace('tick = 1, 60 do world', 'tick = 1, 59 do world'))
        for name in phases.COLUMNS:
            self.assertEqual(result.count(f'"{name}"'), 1)
        with self.assertRaises(ValueError):
            phases.instrument(source.replace('local entities = {}', 'local entities = { }'))
        with self.assertRaises(ValueError):
            phases.instrument(source + '\n    return table.concat(words)')

    def test_samples(self):
        rows = ['\t'.join(['PHASE', name, str(sample), str(tick)] + ['0.0'] * len(fields))
                for name, fields in phases.COLUMNS.items()
                for sample in range(3, 3 + phases.run.SAMPLES)
                for tick in range(1, phases.FRAMES[name] + 1)]
        text = '\n'.join(rows)
        data = phases.parse(text)
        self.assertEqual(len(data['Scrolling scene']), 8 * phases.run.SAMPLES)
        self.assertEqual(len(data['Image copying']), phases.run.SAMPLES)
        for bad in (text + '\n' + rows[-1], '\n'.join(rows[:-1]),
                    text.replace('Entity updates', 'unknown', 1),
                    text.replace('\t3\t1\t', '\t2\t1\t', 1),
                    text.replace('\t0.0', '', 1), text.replace('0.0', '-1', 1),
                    text.replace('0.0', 'nan', 1), text.replace('0.0', 'inf', 1)):
            with self.assertRaises(ValueError):
                phases.parse(bad)


if __name__ == '__main__':
    unittest.main()
