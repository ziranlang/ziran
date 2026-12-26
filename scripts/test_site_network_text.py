"""Regression checks for stale and incomplete coverage publications."""
import json
from pathlib import Path
import unittest
from unittest.mock import patch

import site_network_text as reports


class PublicationTest(unittest.TestCase):
    def test_published(self):
        self.assertEqual(reports.publication_problems(reports.ROOT / 'site'), [])

    def test_missing_language(self):
        data = json.loads(reports.ASSET.read_text())
        data['examples']['ip/wire'].remove('java')
        with self.assertRaisesRegex(ValueError, 'language evidence'):
            reports.rows(data)

    def test_stale_measurement(self):
        original = Path.read_text

        def stale(path):
            return original(path).replace('network-text.json?v=', 'network-text.json?v=old-')

        with patch.object(Path, 'read_text', stale):
            errors = reports.publication_problems(reports.ROOT / 'site')
        self.assertEqual(len(errors), len(reports.INFO))
        self.assertTrue(all(error.endswith('report') for error in errors))
