"""Regression checks for stale and incomplete coverage publications."""
import json
from pathlib import Path
import unittest
from unittest.mock import patch

import site_network_text as reports


class PublicationTest(unittest.TestCase):
    def test_published(self):
        self.assertEqual(reports.publication_problems(reports.ROOT / 'site'), [])

    def test_unformatted_website_build(self):
        import site_coverage as site
        cards = {}
        reports.publish(cards, site.catalog_card, site.reference_tag_anchor,
                        lambda *args: None, site.coverage_ring)
        original = Path.read_text
        catalog = ''.join(cards.values())

        def rendered(path):
            return catalog if path == site.SITE / 'coverage.html' else original(path)

        with patch.object(Path, 'read_text', rendered):
            self.assertEqual(reports.publication_problems(site.SITE), [])
            catalog = catalog.replace('0 failing', '1 failing')
            errors = reports.publication_problems(site.SITE)
            self.assertEqual(len(errors), len(cards))
            self.assertTrue(all(error.endswith('coverage card') for error in errors))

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
