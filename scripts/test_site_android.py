"""Check ordered, digest-protected Android probe and result downloads."""

import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import coverage_shards
import site_android


class AndroidShards(unittest.TestCase):
    def test_enum_member_signatures(self):
        owner = 'android/database/CursorJoiner$Result'
        source = 'android.database.CursorJoiner.Result'
        methods = [f'values()[L{owner};', f'valueOf(Ljava/lang/String;)L{owner};']
        inventory = {f'{owner}#{member}' for member in methods}
        field = dict(id=f'{owner}#LEFT:L{owner};', name=f'{source}.LEFT', kind='field')
        site_android.check_enum(field, inventory)
        for method in methods:
            site_android.check_enum(dict(id=f'{owner}#{method}', name=f'{source}.{method}', kind='method'), inventory)
        with self.assertRaisesRegex(ValueError, 'enum owner'):
            site_android.check_enum(field, set())
        for invalid in (dict(field, id=f'{owner}#LEFT:Ljava/lang/Object;'), dict(field, kind='method'),
                        dict(field, name=f'{source}.RIGHT'), dict(field, id=f'{owner}#getName()V', kind='method')):
            with self.assertRaisesRegex(ValueError, 'enum member'):
                site_android.check_enum(invalid, inventory)

    def test_shared_enum_owners(self):
        for owner in ('javax/net/ssl/SSLEngineResult$Status', 'javax/net/ssl/SSLEngineResult$HandshakeStatus',
                      'java/time/Month', 'javax/unrelated/Status'):
            source = owner.replace('/', '.').replace('$', '.')
            methods = [f'values()[L{owner};', f'valueOf(Ljava/lang/String;)L{owner};']
            inventory = {f'{owner}#{member}' for member in methods}
            row = dict(id=f'{owner}#{methods[0]}', name=f'{source}.{methods[0]}', kind='method')
            with self.subTest(owner=owner):
                if owner.startswith('javax/net/ssl/'):
                    site_android.check_enum(row, inventory)
                else:
                    with self.assertRaisesRegex(ValueError, 'enum owner'):
                        site_android.check_enum(row, inventory)

    def test_measured_report_round_trip(self):
        report = site_android.read_report()
        with tempfile.TemporaryDirectory() as scratch:
            site = Path(scratch)
            manifest = site / 'assets/android-coverage.json'
            with patch.object(coverage_shards, 'SITE', site), patch.object(site_android, 'REPORT', manifest):
                site_android.publish(report)
                self.assertEqual(site_android.read_report(), report)
                for path in site.rglob('*.json'):
                    self.assertLessEqual(path.stat().st_size, coverage_shards.LIMIT)
                urls = json.loads(manifest.read_text())['shards']
                key = 'probes' if any(p.get('types') for p in report['probes']) else 'results'
                path = site / urls[key][0].lstrip('/').split('?')[0]
                with path.open('ab') as out:
                    out.write(b' ')
                with self.assertRaisesRegex(ValueError, 'digest mismatch'):
                    site_android.read_report()


if __name__ == '__main__':
    unittest.main()
