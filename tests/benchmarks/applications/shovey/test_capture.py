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
import tomllib
import unittest
from unittest.mock import patch

import capture
import phases
import run
import verify


class EvidenceChecks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.raw = (run.ROOT / 'website/site/assets/shovey-benchmarks-linux.json').read_bytes()
        cls.phase_raw = (run.ROOT / 'website/site/assets/shovey-phases-linux.json').read_bytes()
        cls.report = json.loads(cls.raw)

    def test_campaign_reference(self):
        campaign = self.report['campaign_replay']
        levels = copy.deepcopy(campaign['levels'])
        digest = campaign['runs']['zx'][0]['rows_sha256']
        run.check_campaign_reference(levels, digest)
        with self.assertRaises(ValueError):
            run.check_campaign_reference(levels, '0' * 64)
        levels[0]['actions'] += 1
        with self.assertRaises(ValueError):
            run.check_campaign_reference(levels, digest)

    def test_changed_replay_samples_rejected(self):
        report = json.loads(self.raw)
        report['scenarios'][0]['runs']['love'][1]['moves_ms'][2]['frame'] += 1
        self.reject_changed_report(report, 'Move sequence or frame')
        report = json.loads(self.raw)
        report['scenarios'][0]['runs']['zx'][1]['frames']['intervals_ms'].pop()
        self.reject_changed_report(report, 'Incomplete frame samples')
        report = json.loads(self.raw)
        report['campaign_replay']['levels'][0]['actions'] += 1
        self.reject_changed_report(report, 'Campaign differs')

    def test_private_displays_are_distinct(self):
        first, display = run.start_xvfb()
        try:
            second, other = run.start_xvfb()
            try:
                self.assertNotEqual(display, other)
                for name in (display, other):
                    self.assertTrue(Path('/tmp/.X11-unix', 'X' + name[1:]).is_socket())
            finally:
                second.terminate()
                second.wait(timeout=5)
        finally:
            first.terminate()
            first.wait(timeout=5)

    def test_real_saved_pair(self):
        result = verify.verify_reports(self.raw, self.phase_raw)
        self.assertEqual(result['performance']['pairs'], 7)

    def test_wrong_configuration_rejected_even_with_matching_digest(self):
        report = json.loads(self.raw)
        report['performance']['configuration'] = 'invalid-aot'
        self.reject_changed_report(report, 'ZX01 AOT')

    def test_wrong_image_format_rejected_even_with_matching_digest(self):
        for name in ('image', 'bench_image'):
            with self.subTest(name=name):
                report = json.loads(self.raw)
                report['artifacts']['zx'][name]['format'] = 'invalid'
                self.reject_changed_report(report, 'Image format differs')

    def reject_changed_report(self, report, reason):
        # Exercise the semantic checks independently of the exact-byte check.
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

    def test_preflight_keeps_both_manifests_when_sources_appear(self):
        initial = {key: {} for key in ('files', 'tools', 'libraries', 'luajit', 'environment')}
        changed = dict(initial, files={'generic_types.h': 'new'})
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            with patch.object(capture, 'snapshot', side_effect=[initial, changed]):
                with self.assertRaisesRegex(ValueError, 'inputs changed.*generic_types.h'):
                    capture.stable_inputs(folder)
            self.assertEqual(json.loads((folder / 'preflight.json').read_text()), initial)
            self.assertEqual(json.loads((folder / 'before.json').read_text()), changed)
            with patch.object(capture, 'snapshot', return_value=changed):
                self.assertEqual(capture.stable_inputs(folder), changed)

    def test_capture_rejects_source_drift_between_stages(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'generic_types.h'
            source.write_text('old')
            manifest = Path(folder) / 'before.json'
            capture.save(manifest, {'files': {str(source): run.sha256(source)}})
            run.check_capture_sources(manifest, 'rendered replay')
            source.write_text('new')
            with self.assertRaisesRegex(ValueError, 'before rendered replay.*generic_types.h'):
                run.check_capture_sources(manifest, 'rendered replay')
            source.unlink()
            with self.assertRaisesRegex(ValueError, 'before campaign replay.*generic_types.h'):
                run.check_capture_sources(manifest, 'campaign replay')

    def test_implicit_lua_source_is_frozen(self):
        # An empty dependency graph still consumes the compiler's Lua module.
        with tempfile.TemporaryDirectory() as name, patch.object(run, 'APP', Path(name)):
            (run.APP / 'ziran.lock').write_text('{"packages": {}}')
            before = capture.snapshot()
        lua = str(run.ROOT / 'modules/lua/lua.c')
        self.assertEqual(before['files'][lua], run.sha256(lua))
        for name in [lua, 'src/compiler/frontends/lua/modules.c',
                     'src/compiler/frontends/c99/frontend.mk', 'src/compiler/shared/jvm/calendar.c',
                     'src/platform/files.c', 'src/ui/bidi.c', 'zx-runtime/portable.mk',
                     'zx-runner/desktop.mk']:
            with self.subTest(name=name):
                path = str(run.ROOT / name)
                self.assertEqual(before['files'][path], run.sha256(path))
                after = copy.deepcopy(before)
                after['files'][path] = 'changed'
                with self.assertRaisesRegex(ValueError, 'inputs changed.*' + Path(name).name):
                    capture.unchanged(before, after, allow_build=True)

    def test_installed_native_files_match_the_lock(self):
        with tempfile.TemporaryDirectory() as folder, patch.dict(os.environ, XDG_CACHE_HOME=folder):
            app = Path(folder) / 'app'
            (app / 'modules').mkdir(parents=True)
            stamp = 'a' * 64
            marker = app / 'modules/.ziran-installed'
            marker.write_text(stamp)
            project = hashlib.sha256(str(app.resolve()).encode()).hexdigest()
            source = Path(folder) / 'ziran/projects' / project / 'packages' / stamp / 'ziran/love/module.c'
            source.parent.mkdir(parents=True)
            packages = {'ziran/love': {'files': {'module.c': hashlib.sha256(b'provider').hexdigest()}}}
            with self.assertRaisesRegex(ValueError, 'Empty Shovey lock cache'):
                capture.installed_sources(app, packages)
            source.write_bytes(b'provider')
            self.assertEqual(capture.installed_sources(app, packages), {str(source): run.sha256(source)})
            source.write_bytes(b'changed')
            with self.assertRaisesRegex(ValueError, 'differs from Shovey lock: ziran/love/module.c'):
                capture.installed_sources(app, packages)
            marker.write_text('../outside')
            with self.assertRaisesRegex(ValueError, 'Invalid Shovey installation stamp'):
                capture.installed_sources(app, packages)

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


class ScratchLinks(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        root = Path(directory.name)
        app = root / 'workspace/waozi/shovey'
        app.mkdir(parents=True)
        self.enterContext(patch.object(run, 'APP', app))
        (app / 'main.lua').write_text('return {}\n')
        self.config = app / 'ziran.local.toml'
        self.scratch = root / 'other/score'

    def test_scored_and_phase_links_use_original_packages(self):
        relative = '../../ziran/ziran/modules/lua'
        lua = run.APP.parents[1] / 'ziran/ziran/modules/lua'
        lua.mkdir(parents=True)
        other = lua.parent / 'quoted "package"'
        other.mkdir()
        original = (f'[links]\n"ziran/lua" = "{relative}"\n'
                    f'"test/absolute" = {json.dumps(str(other))}\n')
        self.config.write_text(original)
        scored = run.stage_scratch(self.scratch)
        inputs = run.game_inputs(scored)
        phase = phases.stage_game(self.scratch, self.scratch / 'phases', inputs)
        self.assertEqual(self.config.read_text(), original)
        for tree in (scored, phase):
            config = tree / self.config.name
            links = tomllib.loads(config.read_text())['links']
            self.assertEqual(links, {'ziran/lua': str(lua), 'test/absolute': str(other)})
            self.assertEqual(run.sha256(config), inputs[self.config.name])
        self.assertNotIn(str(run.APP.parents[1]), json.dumps(inputs))
        (scored / self.config.name).write_text(original)
        with self.assertRaisesRegex(SystemExit, 'Game files changed'):
            phases.stage_game(self.scratch, self.scratch / 'changed', inputs)

    def test_missing_original_link_cannot_use_scratch_neighbor(self):
        self.config.write_text('[links]\n"ziran/lua" = "../lua"\n')
        (self.scratch / 'lua').mkdir(parents=True)
        with self.assertRaises(FileNotFoundError):
            run.stage_scratch(self.scratch)

    def test_no_link_file_is_created_for_unlinked_project(self):
        scored = run.stage_scratch(self.scratch)
        self.assertNotIn(self.config.name, run.game_inputs(scored))

    def test_profile_keeps_private_package_paths_out_of_report(self):
        modules = [str(run.APP / 'private/lua.c'), '../../private/app.c',
                   'game/puzzle/rules.lua', 'package://ziran/love/love.c']
        info = {'modules': [{'id': name} for name in modules],
                'functionTable': [{'module': i, 'name': 'read'} for i in range(len(modules))]}
        counts = {str(i): (0, 10 - i) for i in range(len(modules))}
        with patch.object(subprocess, 'check_output', return_value=json.dumps(info)):
            rows = run.top_functions('game.zx', counts, 'compiler')
        self.assertEqual([row['module'] for row in rows], ['lua.c', 'app.c', *modules[2:]])


if __name__ == '__main__':
    unittest.main()
