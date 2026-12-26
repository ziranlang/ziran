"""The four compression scores must partition one measured inventory."""
import json
from pathlib import Path
import unittest
from urllib.parse import quote_plus

import site_coverage as site


class CompressionCards(unittest.TestCase):
    def setUp(self):
        inventory = Path('tests/coverage/compression/inventory.json')
        self.suite = json.loads((site.ROOT / inventory).read_text())
        self.suite['results'] = []
        for feature in self.suite['features']:
            feature['status'] = 'untested'

    def test_filters_and_totals(self):
        self.assertNotIn('compression', site.GROUPS['formats'][1])
        cards = site.compression_cards(self.suite)
        self.assertEqual(tuple(cards), site.GROUPS['compression'][1])
        for key, (category, title, tag) in site.COMPRESSION.items():
            count = sum(f['category'] == category for f in self.suite['features'])
            self.assertIn(f'{title} · 0 passed, 0 failing, {count} untested', cards[key])
            self.assertIn(f'data-tags="{tag}"', cards[key])
            self.assertIn(f'category={quote_plus(category)}&amp;state=all#compression-features', cards[key])

    def test_failure_stays_with_its_standard(self):
        feature = next(f for f in self.suite['features'] if f['category'] == 'GZIP')
        feature['status'] = 'fail'
        self.suite['results'].append(dict(feature=feature['id'], calls=3))
        cards = site.compression_cards(self.suite)
        self.assertIn('1 failing', cards['gzip'])
        self.assertIn('3 calls', cards['gzip'])
        self.assertIn('state=fail&amp;category=GZIP', cards['gzip'])
        self.assertNotIn('1 failing', cards['zlib'])

    def test_missing_standard(self):
        self.suite['features'] = [f for f in self.suite['features'] if f['category'] != 'ZLIB']
        with self.assertRaisesRegex(ValueError, 'own card'):
            site.compression_cards(self.suite)
