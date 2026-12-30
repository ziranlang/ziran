"""Check the public website verification without making network requests."""
from functools import cache
from hashlib import sha256
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import call, patch
from urllib.error import HTTPError

import site_assets as assets
import site_deploy as deploy

HEAD = 'a' * 40
RECORD = json.dumps({'commit': HEAD}).encode()
CARD = '''<article id="go-card" class="standard-card catalog-card">
    <title id="go-diagram-title">Go · 1 passed, 0 failing, 0 untested</title>
</article>'''
STALE = CARD.replace('1 passed', '0 passed').encode()


CAPTURE = b'["https://ziran.run"]'
CAPTURE_URL = '/assets/coverage/android/captures-0.json?v=' + sha256(CAPTURE).hexdigest()[:16]
MANIFEST = json.dumps({'shards': {'captures': [CAPTURE_URL]}}).encode()
REPORT = '/assets/android-coverage.json?v=' + sha256(MANIFEST).hexdigest()[:12]
PAGE = (f'<script type="application/json" id="snapshot-data">'
        f'{{"android_report": "{REPORT}"}}</script>').encode()
ANDROID = REPORT, {REPORT: MANIFEST, CAPTURE_URL: CAPTURE}


class Publication(unittest.TestCase):
    def test_asset_hashes_are_shared_only_within_one_build(self):
        with TemporaryDirectory() as scratch, patch.object(assets, 'SITE', Path(scratch).resolve()):
            script = assets.SITE / 'sample.js'
            script.write_text('first')
            version = cache(assets.asset_version)
            first = assets.version_urls(assets.SITE / 'index.html', 'src="/sample.js"', version)
            nested = assets.SITE / 'coverage/page.html'
            second = assets.version_urls(nested, 'src="../sample.js?v=old#anchor"', version)
            self.assertEqual(second, f'src="../sample.js?v={assets.asset_version(script)}#anchor"')
            self.assertEqual(version.cache_info().misses, 1)
            self.assertEqual(version.cache_info().hits, 1)
            script.write_text('other')
            refreshed = assets.version_urls(nested, first, cache(assets.asset_version))
            self.assertNotEqual(first, refreshed)
            self.assertIn(deploy.asset_version(script), refreshed)
            script.unlink()
            with self.assertRaisesRegex(ValueError, 'Missing local asset'):
                assets.version_urls(nested, first, version)

    def test_rendered_whitespace(self):
        self.assertEqual(deploy.coverage_scores(CARD.replace('1 passed', '1\n  passed')),
                         {'go': 'Go · 1 passed, 0 failing, 0 untested'})

    def test_missing_duplicate_or_unrelated_score(self):
        for html in ('', CARD + CARD, CARD.replace('go-diagram', 'other-diagram'),
                     CARD.replace('title id=', 'title data-id=')):
            with self.subTest(html=html), self.assertRaises(ValueError):
                deploy.coverage_scores(html)

    def test_missing_record(self):
        with patch.object(deploy, 'public_file', side_effect=[
                HTTPError(deploy.BUILD_RECORD, 404, 'missing', {}, None), b' <html>']):
            self.assertIsNone(deploy.live_commit())
            self.assertIsNone(deploy.live_commit())

    def test_invalid_record(self):
        for body in (b'null', b'{}', b'{"commit":null}', b'{"commit":"abc"}'):
            with patch.object(deploy, 'public_file', return_value=body), self.assertRaises(ValueError):
                deploy.live_commit()

    def test_android_preflight_checks_rendered_links_and_captures(self):
        with TemporaryDirectory() as scratch, patch.object(deploy, 'SITE', Path(scratch)):
            page = deploy.SITE / 'coverage/android.html'
            capture = deploy.SITE / 'assets/coverage/android/captures-0.json'
            page.parent.mkdir()
            capture.parent.mkdir(parents=True)
            (deploy.SITE / 'assets/android-coverage.json').write_bytes(MANIFEST)
            page.write_bytes(PAGE)
            capture.write_bytes(CAPTURE)
            self.assertEqual(deploy.android_assets(), ANDROID)
            capture.write_bytes(b'[]')
            with self.assertRaisesRegex(ValueError, 'Stale Android capture URL'):
                deploy.android_assets()
            page.write_bytes(PAGE.replace(REPORT.encode(), b'old'))
            with self.assertRaisesRegex(ValueError, 'Stale Android report URL'):
                deploy.android_assets()

    @patch.object(deploy.time, 'sleep')
    def test_matching_scores_do_not_hide_stale_android_data(self, sleep):
        for responses, reason in [([b'<html>'], 'Missing Android coverage snapshot'),
                                  ([PAGE.replace(REPORT.encode(), b'old')], 'Stale public Android'),
                                  ([PAGE, b'{}'], 'android-coverage.json'),
                                  ([PAGE, MANIFEST, b'[]'], 'captures-0.json')]:
            with self.subTest(reason=reason), patch.object(
                    deploy, 'public_file', side_effect=([RECORD, CARD.encode()] + responses) * 6), \
                    self.assertRaisesRegex(SystemExit, reason):
                deploy.verify_publication(HEAD, deploy.coverage_scores(CARD), ANDROID)

    @patch.object(deploy.time, 'sleep')
    def test_wait_for_public_routes_without_redeploying(self, sleep):
        reads = [OSError('timeout'), RECORD.replace(b'a', b'b'), RECORD, STALE, RECORD, CARD.encode()]
        reads += [PAGE, MANIFEST, b'[]', RECORD, CARD.encode(), PAGE, MANIFEST, CAPTURE]
        with patch.object(deploy, 'public_file', side_effect=reads) as read, \
                patch.object(deploy.subprocess, 'run') as command:
            deploy.verify_publication(HEAD, deploy.coverage_scores(CARD), ANDROID)
            command.assert_not_called()
        build = call(deploy.BUILD_RECORD)
        coverage = call(deploy.COVERAGE)
        routes = [build, coverage, call(deploy.COVERAGE + '/android'),
                  call(deploy.ORIGIN + REPORT), call(deploy.ORIGIN + CAPTURE_URL)]
        self.assertEqual(read.call_args_list, [build, build, build, coverage] + routes * 2)
        self.assertEqual(sleep.call_count, 4)

    @patch.object(deploy.time, 'sleep')
    def test_stale_scores_fail_with_affected_names(self, sleep):
        with patch.object(deploy, 'public_file', side_effect=[RECORD, STALE] * 6), \
                self.assertRaisesRegex(SystemExit, 'different public scores for go'):
            deploy.verify_publication(HEAD, deploy.coverage_scores(CARD), ANDROID)
        self.assertEqual(sleep.call_count, 5)


if __name__ == '__main__':
    unittest.main()
