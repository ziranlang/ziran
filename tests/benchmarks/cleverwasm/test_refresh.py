"""Remeasure target selection on the source capture's errored rows.

Pure unit tests on the --indices validation and the receipt's inline-verdict
classification; no compiler, SDK build, network or benchmark corpus is used.
"""
import unittest

from refresh import proven_inlined, remeasure_targets

ERRORED = [10, 11, 32, 60, 64, 65]


class SelectionTest(unittest.TestCase):
    def test_subset_selection(self):
        self.assertEqual(remeasure_targets([32, 10, 11], ERRORED), [10, 11, 32])

    def test_whole_error_set_still_allowed(self):
        self.assertEqual(remeasure_targets(ERRORED, ERRORED), sorted(ERRORED))

    def test_passing_index_rejected(self):
        with self.assertRaisesRegex(ValueError, 'not among the errored rows '
                                    r'\(10,11,32,60,64,65\): 61'):
            remeasure_targets([10, 11, 32, 61], ERRORED)

    def test_duplicate_indices_rejected(self):
        with self.assertRaisesRegex(ValueError, 'Duplicate indices'):
            remeasure_targets([10, 10, 32], ERRORED)

    def test_empty_selection_rejected(self):
        with self.assertRaisesRegex(ValueError, 'Empty index selection'):
            remeasure_targets([], ERRORED)


class VerifiedInlineTest(unittest.TestCase):
    MEASURED = {10: {'build': {'guest_implementation_inlined': True,
                               'guest_implementation_proof': 'unique unconditional wrapper call returning the callee result'}},
                11: {'build': {'guest_implementation_inlined': False,
                               'guest_implementation_proof': 'entered as its own compiled frame'}},
                32: {'build': {}},
                60: {'build': {'guest_implementation_inlined': None,
                               'guest_implementation_proof': 'unproven: no provably unconditional path to the callee'}}}

    def test_only_proven_verdicts_count(self):
        self.assertEqual(proven_inlined([10, 11, 32, 60], self.MEASURED), [10])

    def test_unproven_path_is_not_verified(self):
        self.assertEqual(proven_inlined([60], self.MEASURED), [])


if __name__ == '__main__':
    unittest.main()
