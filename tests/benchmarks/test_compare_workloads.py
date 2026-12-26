"""Exercise comparison rules on the page's own indexed reference captures."""
import copy
import json
import unittest

from compare_workloads import baselines, compare


class Compare(unittest.TestCase):
    def test_all_indexed_samples(self):
        total = 0
        for group, (suite, path) in baselines():
            with self.subTest(group=group):
                capture = json.loads(path.read_bytes())
                size = len(capture['workloads'])
                self.assertEqual(compare(suite, capture, capture)['counts'], {'equal': size})
                total += size
        self.assertEqual(total, 151)

    def setUp(self):
        self.old = json.loads(dict(baselines())['cui'][1].read_bytes())
        self.new = copy.deepcopy(self.old)

    def test_both_directions_and_row_order(self):
        self.new['workloads'].reverse()
        for row, factor in zip(self.new['workloads'], [2, .5]):
            for batch in row['zx']:
                batch['ms'] = [x * factor for x in batch['ms']]
        report = compare('cui', self.old, self.new)
        self.assertEqual(report['counts'], {'equal': 6, 'faster': 1, 'slower': 1})
        self.assertEqual(report['workloads'][-1]['zx_time_change_pct'], 100)

    def test_changed_frames_or_hardware_exclude_deltas(self):
        self.new['workloads'][0]['rgbaSha256'].reverse()
        self.assertEqual(compare('cui', self.old, self.new)['counts']['not comparable'], 1)
        self.new['cpu'] = 'different'
        result = compare('cui', self.old, self.new)
        self.assertEqual(result['counts']['not comparable'], 8)
        self.assertNotIn('zx_time_change_pct', result['workloads'][1])

    def test_invalid_measurement_or_workload(self):
        for edit in ('sample', 'missing', 'protocol', 'duplicate'):
            new = copy.deepcopy(self.old)
            if edit == 'sample':
                new['workloads'][0]['zx'][0]['ms'][0] = float('nan')
            elif edit == 'missing':
                new['workloads'].pop()
            elif edit == 'protocol':
                new['pairs'] = 1
            else:
                new['workloads'].append(new['workloads'][0])
            with self.subTest(edit=edit), self.assertRaises(ValueError):
                compare('cui', self.old, new)

    def test_browser_patch_is_reported_and_other_platform_changes_exclude_deltas(self):
        old = json.loads(dict(baselines())['love-web'][1].read_bytes())
        device = 'Chromium 156.0.8078.114 built on Debian GNU/Linux 13 (trixie)'
        old['platform']['device'] = device
        new = copy.deepcopy(old)
        new['platform']['device'] = device.replace('.114 ', '.159 ')
        result = compare('love', old, new)
        self.assertEqual(result['counts'], {'equal': 24})
        self.assertEqual(result['environment_changes']['platform'], [old['platform'], new['platform']])
        for key, value in [('device', device.replace('8078.', '8079.')), ('arch', 'arm64'),
                           ('execution', 'native'), ('os', 'Windows')]:
            new['platform'] = {**old['platform'], key: value}
            with self.subTest(key=key):
                self.assertEqual(compare('love', old, new)['counts'], {'not comparable': 24})


if __name__ == '__main__':
    unittest.main()
