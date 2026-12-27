"""Exercise the archive checks on measured samples without launching any timing runs."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import verify


class ReplayTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        suite = verify.benchmark.suite
        with TemporaryDirectory() as tmp:
            _, _, command = suite.replay_sources(Path(tmp), suite.reference())
            cls.reference = suite.lines(*command)

    def test_reference_checkpoints(self):
        self.assertEqual(len(self.reference), 54 * 6)
        game = verify.benchmark.suite.replay_result(self.reference, {})
        verify.check_replay(game)
        for change in (dict(checkpoints=53), dict(ticks=539), dict(mismatches=[{'tick': 10}]),
                       dict(final={**game['final'], 'missed': '2'})):
            with self.assertRaisesRegex(ValueError, 'Petal Catch'):
                verify.check_replay({**game, **change})

    def test_rejects_incomplete_or_changed_client_trace(self):
        for engine in ('java-zx', 'typescript-zx'):
            outputs = {key: self.reference[:] for key in verify.ENGINES}
            outputs[engine][6] = '99'
            with self.assertRaisesRegex(ValueError, 'Petal Catch diverged'):
                verify.benchmark.validate_outputs(None, outputs)
            outputs[engine] = self.reference[:-1]
            with self.assertRaises(ValueError):
                verify.benchmark.validate_outputs(None, outputs)


class EvidenceTests(unittest.TestCase):
    def setUp(self):
        self.report = json.loads(Path(__file__).with_name('executable-probes.json').read_text())

    def test_recorded_samples(self):
        verify.check_samples(self.report)

    def test_api_timing_rejects_wrong_and_missing_output(self):
        probe = ('com.badlogic.gdx.utils.IntArray', 'get(int)', 'a.get(0)')
        outputs = {key: ['16777216'] for key in verify.ENGINES}
        check = verify.benchmark.validate_outputs
        self.assertEqual(check([probe], outputs), {'cases': 1})
        outputs['java-zx'] = ['16777217']
        with self.assertRaisesRegex(ValueError, 'mismatches'):
            check([probe], outputs)
        outputs['java-zx'] = []
        with self.assertRaisesRegex(ValueError, 'returned 0 of 1'):
            check([probe], outputs)

    def test_no_engine_may_be_skipped_before_timing(self):
        for missing in verify.ENGINES:
            outputs = {key: ['7'] for key in verify.ENGINES if key != missing}
            for probes in (None, [('com.badlogic.gdx.utils.IntArray', 'get(int)', 'a.get(0)')]):
                with self.subTest(missing=missing, replay=probes is None), self.assertRaisesRegex(ValueError, 'exactly'):
                    verify.benchmark.validate_outputs(probes, outputs)

    def test_missing_round(self):
        self.report['samples_ns']['java-zx'].pop()
        with self.assertRaisesRegex(ValueError, 'six positive'):
            verify.check_samples(self.report)

    def test_incorrect_median(self):
        self.report['median_ns']['libgdx-jvm'] += 1
        with self.assertRaisesRegex(ValueError, 'median'):
            verify.check_samples(self.report)

    def test_missing_engine(self):
        del self.report['samples_ns']['typescript-zx']
        with self.assertRaisesRegex(ValueError, 'exactly'):
            verify.check_samples(self.report)

    def test_layout_requires_the_pinned_backend(self):
        for key in ('layout', 'tables', 'scroll', 'viewports', 'textures', 'regions', 'polygon-sprites', 'nine-patch', 'drawables', 'shaders', 'gl-profile', 'executable-probes'):
            for digest in (None, '0' * 64):
                report = dict(self.report, headless_sha256=digest,
                              natives_sha256=None if key not in ('scroll', 'viewports', 'shaders', 'executable-probes') else verify.benchmark.suite.NATIVES_SHA)
                with self.assertRaisesRegex(ValueError, 'reference library'):
                    verify.check_report(report, key, report['scope'], report['cases'], report['inputs'], report['java'])

    def test_missing_native_reference(self):
        for key in ('clipping', 'ray-queries', 'frustum', 'matrix4', 'cameras', 'scroll', 'viewports', 'shaders', 'executable-probes'):
            headless = key not in ('clipping', 'ray-queries', 'frustum', 'matrix4', 'cameras')
            for digest in (None, '0' * 64):
                report = dict(self.report, natives_sha256=digest,
                              headless_sha256=verify.benchmark.suite.HEADLESS_SHA if headless else None)
                with self.assertRaisesRegex(ValueError, 'reference library'):
                    verify.check_report(report, key, report['scope'], report['cases'], report['inputs'], report['java'])

    def test_geometry_accepts_the_pinned_native_reference(self):
        report = dict(self.report, headless_sha256=None,
                      natives_sha256=verify.benchmark.suite.NATIVES_SHA)
        for key in ('clipping', 'ray-queries'):
            with self.subTest(key=key):
                verify.check_report(report, key, report['scope'], report['cases'],
                                    report['inputs'], report['java'])

    def test_incomplete_scope(self):
        with self.assertRaisesRegex(ValueError, 'cases'):
            verify.check_report(self.report, 'executable-probes', self.report['scope'],
                                self.report['cases'] + 1, self.report['inputs'], self.report['java'])


if __name__ == '__main__':
    unittest.main()
