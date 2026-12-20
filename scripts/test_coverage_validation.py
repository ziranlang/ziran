"""Offline regression checks using saved observations, never publishing them."""

import unittest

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

    def test_partial_publication(self):
        with self.assertRaisesRegex(ValueError, 'Incomplete coverage'):
            evidence.validate_publication(dict(suites=[]))


if __name__ == '__main__':
    unittest.main()
