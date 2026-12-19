#!/usr/bin/env python3
"""Check publication guards against real historical evidence and corruptions."""

import copy
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import capture
import run
import verify


class EvidenceChecks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.raw = (run.ROOT / 'site/assets/shovey-benchmarks-linux.json').read_bytes()
        cls.phase_raw = (run.ROOT / 'site/assets/shovey-phases-linux.json').read_bytes()
        cls.report = json.loads(cls.raw)

    def test_real_saved_pair(self):
        result = verify.verify_reports(self.raw, self.phase_raw, saved=True)
        self.assertEqual(result['performance']['pairs'], 7)

    def test_archived_measurements_cannot_be_a_new_capture(self):
        if self.report['performance']['configuration'] == 'zx04-aot':
            with self.assertRaisesRegex(ValueError, 'ZX01 AOT'):
                verify.verify_reports(self.raw, self.phase_raw)

    def reject_changed_report(self, report, reason):
        # Exercise the semantic checks independently of the exact-byte check.
        report['performance']['configuration'] = 'zx01-aot'
        for key in ('image', 'bench_image'):
            report['artifacts']['zx'][key]['format'] = 'ZX01'
        raw = json.dumps(report).encode()
        phases = json.loads(self.phase_raw)
        phases['report_sha256'] = hashlib.sha256(raw).hexdigest()
        with self.assertRaisesRegex(ValueError, reason):
            verify.verify_reports(raw, json.dumps(phases).encode())

    def test_output_paths_apply_the_same_publication_guards(self):
        for flag in ('--json', '--output'):
            for path, reason in ((run.DEFAULT_JSON, 'public report needs seven pairs'),
                                 ('private.json', '--runs must be positive')):
                with self.subTest(flag=flag, path=path):
                    result = subprocess.run(
                        [sys.executable, '-B', run.__file__, flag, str(path), '--runs', '0'],
                        capture_output=True, text=True)
                    self.assertEqual(result.returncode, 2)
                    self.assertIn(reason, result.stderr)

    def test_real_header_preflight(self):
        headers = run.luajit_headers()
        self.assertTrue(headers['headers'])
        self.assertTrue(any(name.endswith('/lauxlib.h') for name in headers['headers']))
        with patch.dict(os.environ, CC='/bin/false'):
            with self.assertRaisesRegex(SystemExit, 'header check failed'):
                run.luajit_headers()

    def test_existing_receipt_prevents_execution(self):
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            receipt = folder / 'capture.json'
            receipt.write_text('existing evidence')
            result = subprocess.run([sys.executable, '-B', str(run.HERE / 'capture.py'), name,
                                     '--lock', str(folder / 'unused.lock'), '--memory-mib', '8192', '--scratch-mib', '4096'], capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('Existing capture receipt', result.stderr)
            self.assertEqual(receipt.read_text(), 'existing evidence')
            self.assertFalse((folder / 'unused.lock').exists())

    def test_parent_bytes_are_exact(self):
        with self.assertRaisesRegex(ValueError, 'parent SHA'):
            verify.verify_reports(self.raw + b' ', self.phase_raw)

    def test_wrong_checkpoint_and_inactive_jit(self):
        for side, field, value in [('zx', 'game', {}), ('love', 'jit_enabled', False)]:
            report = copy.deepcopy(self.report)
            report['scenarios'][0]['runs'][side][1][field] = value
            self.reject_changed_report(report, 'checkpoint' if side == 'zx' else 'LuaJIT')

    def test_partial_metrics_and_wrong_score(self):
        for change in ('metrics', 'score'):
            report = copy.deepcopy(self.report)
            if change == 'metrics':
                report['metrics'].pop()
            else:
                report['performance']['median_us']['zx'] += 1
            self.reject_changed_report(report, '26 distinct metrics' if change == 'metrics' else 'score field')

    def test_body_attribution(self):
        for module in ('../../../../ziran/modules/lua/lua.c', '/sdk/modules/lua/lua.c',
                       'package://ziran/love/love.c'):
            self.assertEqual(verify.body_group(module), 'dependencies')
        self.assertEqual(verify.body_group('bench/hooks.lua'), 'harness')
        self.assertEqual(verify.body_group('game/puzzle/json.lua'), 'game')
        self.assertEqual(verify.body_group('main.lua'), 'game')

    def test_campaign_order_is_verified(self):
        report = copy.deepcopy(self.report)
        report['campaign_replay']['runs']['love'][1]['position'] = 2
        self.reject_changed_report(report, 'Campaign launch order')
        report = copy.deepcopy(self.report)
        report['campaign_replay']['levels'][-1]['level'] = 175
        self.reject_changed_report(report, 'campaign level order')

    def test_implicit_lua_source_is_frozen(self):
        # An empty dependency graph still consumes the compiler's Lua module.
        with tempfile.TemporaryDirectory() as name, patch.object(run, 'APP', Path(name)):
            (run.APP / 'ziran.lock').write_text('{"packages": {}}')
            before = capture.snapshot()
        lua = str(run.ROOT / 'modules/lua/lua.c')
        self.assertEqual(before['files'][lua], run.sha256(lua))
        after = copy.deepcopy(before)
        after['files'][lua] = 'changed'
        with self.assertRaisesRegex(ValueError, 'inputs changed'):
            capture.unchanged(before, after, allow_build=True)

    def test_changed_source_and_tool_are_rejected(self):
        snapshot = {'files': {'x': 'old'}, 'libraries': {}, 'luajit': {}, 'environment': {},
                    'tools': {'cc': 'same', 'ziran-compile': 'before'}}
        rebuilt = copy.deepcopy(snapshot)
        rebuilt['tools']['ziran-compile'] = 'after'
        capture.unchanged(snapshot, rebuilt, allow_build=True)
        with self.assertRaisesRegex(ValueError, 'Toolchain'):
            capture.unchanged(snapshot, rebuilt)
        rebuilt['files']['x'] = 'changed'
        with self.assertRaisesRegex(ValueError, 'inputs changed'):
            capture.unchanged(snapshot, rebuilt, allow_build=True)


if __name__ == '__main__':
    unittest.main()
