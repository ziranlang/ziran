"""Focused checks for measurement isolation without building the aggregate clients."""
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

import run
import verification as v

sys.path.insert(0, str(run.ROOT / 'scripts'))
import site_coverage


class Stages(unittest.TestCase):
    def setUp(self):
        scratch = TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.sdk = self.root / 'sdk'
        self.sdk.mkdir()
        self.fixture = self.write('src/compiler/tests/control.c')
        self.header = self.write('modules/process/platform-host.h')
        self.generator = self.write('tools/web-library.py')
        self.tool = self.write('build/ziran-run', '#!/bin/sh\ncat "$1"\n')
        self.tool.chmod(0o700)
        self.run = v.Verification(self.sdk, self.root, self.root, self.capture, self.runtime_sources, True)
        self.run.tools = v.stage_tools(self.tool.parent, self.root, ['ziran-run'])
        self.run.initial = self.capture('libgdx')
        self.run.main = v.hashes(self.run.initial)
        self.run.additional = self.run.observed = {}
        self.run.live = self.run.runtime()
        self.run.identity = v.key(self.run.main)
        self.image = self.run.work / 'test.zx'
        self.image.write_text('original')

    def write(self, name, text='initial'):
        path = self.sdk / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        return path

    def capture(self, name):
        return dict(inputs=[dict(path=str(p.relative_to(self.sdk)), sha256=v.digest(p))
                            for p in self.sdk.rglob('*') if p.is_file() and 'build' not in p.parts])

    def runtime_sources(self):
        return {'tools/web-library.py', *site_coverage.directory_inputs(self.sdk, 'modules/process')}

    def execute(self):
        return self.run.run([self.sdk / 'ziran', 'run', self.image], check=True).stdout

    def test_fixture_ignored_by_runtime_but_strict_at_staging_and_finish(self):
        self.fixture.write_text('new')
        self.assertEqual(self.execute(), 'original')
        for phase in ('staging', 'final'):
            with self.assertRaisesRegex(RuntimeError, phase + '.*control.c'):
                self.run.check(phase)

    def test_generator_and_live_header(self):
        for path in (self.generator, self.header):
            path.write_text('changed')
            with self.assertRaisesRegex(RuntimeError, path.name):
                self.execute()
            path.write_text('initial')
        self.header.unlink()
        with self.assertRaisesRegex(RuntimeError, 'platform-host.h'):
            self.execute()
        self.write('modules/process/platform-host.h')
        self.write('modules/process/added.c')
        with self.assertRaisesRegex(RuntimeError, 'added.c'):
            self.execute()

    def test_trace_resolves_aliases_but_distinguishes_untracked_reads(self):
        alias = self.sdk / 'alias.h'
        alias.symlink_to(self.header)
        trace = self.root / 'open.log'
        trace.write_text(''.join(f'openat(AT_FDCWD, "{p}", O_RDONLY) = 3<{p}>\n'
                                 for p in (self.header, self.tool, self.generator)))
        reads = v.trace_reads(trace, self.sdk, {'alias.h'}, {'alias.h'}, {self.tool})
        self.assertEqual(reads['outside_site'], ['build/ziran-run', 'tools/web-library.py'])
        self.assertEqual(reads['outside_observation'], ['tools/web-library.py'])

    def test_staged_tool_and_generated_image(self):
        self.tool.write_text('replaced shared executable')
        self.assertEqual(self.execute(), 'original')
        self.image.write_text('different')
        with self.assertRaisesRegex(RuntimeError, 'test.zx'):
            self.execute()
        (self.root / 'ziran-run').write_text('replaced staged executable')
        with self.assertRaisesRegex(RuntimeError, 'tool changed'):
            self.execute()

    def test_client_providers_are_staged_and_verified(self):
        for name in v.SDK_TOOLS:
            if name != self.tool.name:
                self.write('build/' + name)
        self.run.tools = v.stage_tools(self.tool.parent, self.root)
        for name in ('zx-http.so', 'zx-audio.so'):
            provider = self.root / name
            self.assertIn(provider, self.run.tools)
            provider.unlink()
            with self.assertRaisesRegex(RuntimeError, name):
                self.execute()
            provider.write_text('initial')

    def test_mid_command_replacement_preserves_evidence(self):
        self.execute()
        with self.assertRaisesRegex(RuntimeError, 'tool changed'), self.run.session():
            self.run.run(['/bin/sh', '-c', 'echo replacement > "$BUILD_DIR/ziran-run"'], check=True)
        self.assertIn('tool changed', (self.root / 'failure.json').read_text())
        self.assertEqual(len(list(self.root.glob('0*.json'))), 1)

    def test_interrupted_write(self):
        path = self.root / 'stage.json'
        v.publish(path, ['previous'])
        class Interrupted(list):
            def __iter__(self):
                yield 'partial'
                raise KeyboardInterrupt
        with self.assertRaises(KeyboardInterrupt):
            v.publish(path, Interrupted([1]))
        self.assertEqual(json.loads(path.read_text()), ['previous'])

    def test_interrupted_comparison_is_diagnostic_only(self):
        probes = [('com.badlogic.gdx.utils.CharArray', 'append(int,int)', 'probe()')]
        for expected, values in [([], ['1']), (['1'], []), (['1'], ['1', '2'])]:
            with self.assertRaisesRegex(RuntimeError, 'Incomplete'):
                run.compare_stage(self.run, 'Java on web', probes, expected, values)
        self.assertEqual(self.run.outputs, {})
        run.compare_stage(self.run, 'Java on web', probes, ['01'], ['1'])
        record = json.loads((self.root / '001-comparison.json').read_text())
        self.assertEqual(record['inputs']['arguments'], ['Java on web'])
        self.assertEqual((record['count'], record['mismatches']), (1, 1))
        self.assertEqual(record['examples'][0][-2:], ['01', '1'])
        self.assertFalse((self.root / 'report.json').exists())

    def test_order_and_upstream_digest(self):
        self.run.record('clients', ['a', 'b'], 'one')
        self.run.record('clients', ['b', 'a'], 'two')
        first, second = [json.loads(p.read_text()) for p in sorted(self.root.glob('0*.json'))]
        self.assertNotEqual(first['key'], second['key'])
        self.assertEqual(second['inputs']['upstream'], {'001-clients': 'one'})


@unittest.skipUnless(os.getenv('GDX_TEST_TARGETS') == '1', 'requires Chromium')
class Browser(unittest.TestCase):
    def test_stopped_client(self):
        with TemporaryDirectory() as tmp:
            entry = Path(tmp) / 'probe'
            entry.with_suffix('.html').write_text('<script>console.error("warning"); console.log("one")</script>'
                                                  '<pre role="alert">ziran: out of memory</pre>')
            command = ['node', Path(__file__).with_name('browser.ts'), entry]
            failure = subprocess.run([*command, '2', '60000'], capture_output=True, text=True, timeout=15)
            self.assertNotEqual(failure.returncode, 0)
            self.assertIn('Browser stopped after 1/2 results. ziran: out of memory', failure.stderr)
            success = subprocess.run([*command, '1'], capture_output=True, text=True, timeout=15, check=True)
            self.assertEqual(success.stdout, 'one\n')


@unittest.skipUnless(os.getenv('ZIRAN_LUAJIT_REFERENCE'), 'requires the independent LuaJIT reference')
class Controls(unittest.TestCase):
    def test_replay(self):
        lua = os.environ['ZIRAN_LUAJIT_REFERENCE']
        with TemporaryDirectory() as tmp:
            directory = Path(tmp)
            check = v.Verification(run.ROOT, directory, directory, site_coverage.capture, site_coverage.libgdx_runtime_sources, True)
            with check.session():
                jar = run.reference()
                targets = os.getenv('GDX_TEST_TARGETS') == '1'
                check.prepare([lua], targets, [jar])
                staging = json.loads((directory / 'staging-reads.json').read_text())
                self.assertIn('Makefile', staging['reads'])
                self.assertFalse(check.additional)
                self.assertTrue(run.frontend_checks(check.work, targets, lua)['passed'])
                game = run.replay(check.work, jar)
                self.assertEqual((game['ticks'], game['checkpoints'], game['mismatches']), (540, 54, []))
                reads = [json.loads(p.read_text()) for p in directory.glob('0*.json')]
                self.assertTrue(any('examples/gdx/Catch.java' in r['reads'] for r in reads))
                self.assertEqual(sorted({s for r in reads for s in r['outside_observation']})[:40], [])
                check.check('final')


class Validator(unittest.TestCase):
    def test_descendant_requires_exact_metadata(self):
        from coverage_validation import same_standalone_inputs
        suite = dict(name='libgdx')
        entry = dict(path='src/compiler/file.c', sha256='a' * 64, tracked=True, modified=False)
        before = dict(suite='libgdx', commit=site_coverage.git('rev-parse', 'HEAD^'), inputs=[entry])
        after = dict(before, commit=site_coverage.git('rev-parse', 'HEAD'))
        self.assertTrue(same_standalone_inputs(suite, before, after))
        for edit in (dict(tracked=False), dict(modified=True), dict(source_url='moved')):
            self.assertFalse(same_standalone_inputs(suite, before, dict(after, inputs=[dict(entry, **edit)])))

    def test_validator_rejects_partial_targets_and_replay(self):
        from coverage_validation import validate_scores
        jar = run.reference()
        api, _ = run.core_inventory(run.lines('java', '-cp', jar, run.HERE / 'Inventory.java', jar))
        inventory = run.suite_data(api, {})['inventory']
        feature = next(iter(api))
        backends = {f'{language} on {target}': 'pass' for language in ('Java', 'TypeScript')
                    for target in ('ZX', 'native', 'web')}
        row = dict(id=feature + '/1', feature=feature, status='pass', backends=backends)
        game = dict(ticks=540, checkpoints=54, mismatches=[])
        suite = dict(inventory, name='libgdx', inventory_version=run.VERSION, results=[row], summary={}, replay=game)
        for edit in (dict(ticks=539), dict(checkpoints=53), dict(mismatches=[1])):
            with self.assertRaisesRegex(ValueError, 'divergent replay'):
                validate_scores(dict(suite, replay=dict(game, **edit)))
        for missing in backends:
            row['backends'] = {k: v for k, v in backends.items() if k != missing}
            with self.assertRaisesRegex(ValueError, 'inconsistent execution targets'):
                validate_scores(suite)
