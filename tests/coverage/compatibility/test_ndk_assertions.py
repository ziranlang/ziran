"""Validate the exit observer independently of any published NDK captures."""

import unittest

import ndk_assertions as probe
import ndk_behavior as behavior


class AssertionObservation(unittest.TestCase):
    output = 'N 0\nA 0\n' + ''.join(f'{i} 0\n' for i in range(8))

    def test_normal_exit_is_an_uncredited_control(self):
        values = probe.parse(self.output)
        self.assertEqual(values, {'abort': [1], '__assert': [1] * 4, '__assert2': [1] * 4})
        self.assertEqual({name: len(labels) for name, labels in probe.groups().items()},
                         {'abort': 1, '__assert': 4, '__assert2': 4})
        behavior.check_moto_results(probe, set(probe.groups()), values)

    def test_incomplete_reordered_or_invalid_observations_are_rejected(self):
        for invalid in ('', self.output[4:], self.output[:-4], self.output * 2,
                        self.output.replace('N 0', 'N 4'), self.output.replace('A 0', 'A 7'),
                        self.output.replace('2 0', '1 0'), self.output.replace('6 0', '6 00')):
            with self.subTest(text=invalid), self.assertRaises(ValueError):
                probe.parse(invalid)

    def test_failed_child_stays_with_its_export_and_blocks_capture(self):
        for mode, export, index in [('A', 'abort', 0), ('2', '__assert', 2), ('7', '__assert2', 3)]:
            for code in range(1, 7):
                with self.subTest(mode=mode, code=code):
                    failed = probe.parse(self.output.replace(f'{mode} 0', f'{mode} {code}'))
                    self.assertEqual(failed[export][index], 0)
                    self.assertEqual(sum(map(sum, failed.values())), 8)
                    with self.assertRaisesRegex(ValueError, export):
                        behavior.check_moto_results(probe, set(probe.groups()), failed)


if __name__ == '__main__':
    unittest.main()
