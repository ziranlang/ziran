import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

import object_fields
import summary


class ObjectFieldsTest(unittest.TestCase):
    def test_android_initializers(self):
        script = '''import {descriptors} from './tests/coverage/java/descriptors.ts';
          console.log(JSON.stringify(descriptors));'''
        cases = json.loads(subprocess.check_output(['node', '--input-type=module', '-e', script], cwd=summary.ROOT))
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            report = object_fields.build(root, cases)
            for outer in object_fields.NESTED:
                self.assertFalse((root / 'patch/java.base' / (outer + '.class')).exists())
            self.assertEqual(report['modules'], ['java.base', 'java.desktop', 'java.logging', 'java.xml'])
            inventory = {row['id'] for row in summary.site_android.read_report()['results']}
            selected = object_fields.field_ids(inventory)
            probes = report['probes']
            self.assertEqual({k: v['ids'] for k, v in probes.items()}, object_fields.batches(selected))
            observed = {key: value for probe in probes.values()
                        for key, value in zip(probe['ids'], probe['output'].splitlines(), strict=True)}
            self.assertEqual(len(observed), 152)
            self.assertEqual(observed[selected['java.awt.font.TextAttribute.WEIGHT_BOLD']], '20000')
            self.assertEqual(observed[selected['java.util.logging.Level.WARNING']], 'WARNING/900')
            self.assertEqual(observed[selected['java.text.DateFormat.Field.YEAR']], 'java.text.DateFormat$Field(year)')
