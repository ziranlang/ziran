"""Offline regression checks using saved observations, never publishing them."""

import unittest
import hashlib
import json
from datetime import datetime, timezone

import coverage_validation as evidence
import site_coverage as site


class CoverageEvidenceTest(unittest.TestCase):
    def test_rejection_credit(self):
        suite = site.read_snapshot('typescript')['typescript']
        observations = [r['backends']['ziran'] for r in suite['results'] if 'ziran' in r['backends']]
        counts = evidence.backends(suite)['ziran']
        self.assertEqual(counts['passed'], observations.count('pass'))
        self.assertEqual(counts.get('rejected', 0), observations.count('reject'))

    def test_inconsistent_observations(self):
        suite = site.read_snapshot('lua')['lua']
        evidence.validate_scores(suite)
        row = next(r for r in suite['results'] if r['status'] == 'pass')
        row['backends']['portable'] = 'unresolved'
        suite['summary']['backends'] = evidence.backends(suite)
        with self.assertRaisesRegex(ValueError, 'unsupported outcome'):
            evidence.validate_scores(suite)

    def test_corpus_exclusions(self):
        suite = site.read_snapshot('javascript')['javascript']
        evidence.corpus_counts(suite)
        suite['sampling']['excluded_files'] += 1
        with self.assertRaisesRegex(ValueError, 'exclusion counts'):
            evidence.corpus_counts(suite)

    def test_changed_input_and_artifact(self):
        snapshot = site.read_snapshot('java')
        suite = snapshot['java']
        baseline = suite['measurement']['capture']
        measured = snapshot['measurements']['java']
        report = dict(format=1, commit=baseline['commit'], generated_at=measured['generated_at'])
        with self.assertRaisesRegex(ValueError, 'changed measurement inputs'):
            evidence.validate(report, suite, baseline, dict(baseline, inputs=baseline['inputs'][1:]))
        measured['freeze']['artifacts'].pop('compiler')
        with self.assertRaisesRegex(ValueError, 'Inconsistent frozen evidence'):
            evidence.provenance(suite, measured)

    def test_c_frozen_artifact_contract(self):
        capture = dict(suite='c', commit='a' * 40,
                       inputs=[dict(path='tests/coverage/c/run.ts', sha256='0' * 64)])
        measurement = dict(capture=capture,
                           capture_sha256=hashlib.sha256(json.dumps(capture, separators=(',', ':')).encode()).hexdigest(),
                           validated_before_and_after_freeze=True, artifacts_stable=True,
                           artifacts={name: '0' * 64 for name in
                                      ('compiler', 'runner', 'worker', 'reference', 'native_runtime', 'native_headers')})
        suite = dict(name='c', measurement=measurement)
        self.assertEqual(site.validated_capture(suite), capture)
        measurement['artifacts'].pop('worker')
        with self.assertRaisesRegex(ValueError, 'Invalid frozen'):
            site.validated_capture(suite)

    def test_c_capture_includes_frozen_runner_inputs(self):
        paths = {item['path'] for item in site.capture('c')['inputs']}
        self.assertTrue({'tests/coverage/freeze.ts', 'tests/coverage/native.ts',
                         'tests/coverage/portable.ts', 'tests/coverage/c/run.ts',
                         'src/compiler/frontends/c99/include/ziran_value.h'} <= paths)

    def test_c_live_report_is_not_frozen_evidence(self):
        capture = dict(suite='c', commit='a' * 40,
                       inputs=[dict(path='tests/coverage/c/run.ts', sha256='0' * 64)])
        report = dict(format=1, commit=capture['commit'],
                      generated_at=datetime.now(timezone.utc).isoformat())
        with self.assertRaisesRegex(ValueError, 'missing frozen artifacts'):
            evidence.validate(report, dict(name='c'), capture, capture)

    def test_partial_publication(self):
        with self.assertRaisesRegex(ValueError, 'Incomplete coverage'):
            evidence.validate_publication(dict(suites=[]))


if __name__ == '__main__':
    unittest.main()
