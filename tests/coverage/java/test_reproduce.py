"""Reject incomplete passing evidence and changed source/artifact identities."""
import copy
import hashlib
import json
from pathlib import Path
import tempfile
import unittest

import reproduce


class Reproducibility(unittest.TestCase):
    def test_reviewed_inventory(self):
        result = reproduce.command(['node', '--input-type=module', '-e',
            "import {cases} from './tests/coverage/java/cases.ts'; console.log(JSON.stringify(cases.map(x=>x.id)));"], None)
        self.assertEqual(result['status'], 0, result['stderr'])
        ids = json.loads(result['stdout'])
        reproduce.verify_inventory(ids)
        for changed in (ids[:-1], ids[::-1], ids[:-1] + [ids[0]], ids[:-1] + ['replacement']):
            with self.assertRaisesRegex(RuntimeError, 'fixture IDs'):
                reproduce.verify_inventory(changed)

    def test_mixed_batch_result_order(self):
        script = """
import assert from 'node:assert/strict';
import { cases } from './tests/coverage/java/cases.ts';
import { fixtureBatches, inFixtureOrder } from './tests/coverage/java/run.ts';
const standalone = cases.filter(test => !test.field && !test.batch);
const batched = cases.filter(test => test.field || test.batch);
const executed = [...standalone, ...batched];
const ordered = inFixtureOrder(executed);
assert.ok(ordered.every((row, index) => row === cases[index]));
const programs = standalone.map(test => [test]);
const groups = [...fixtureBatches(batched)];
assert.deepEqual(groups.flat(), batched);
assert.ok(groups.every(g => g.length <= 128 && g.every(t => t.declarations === g[0].declarations)));
const header = {declarations: 'class Helper {}'};
const split = [...fixtureBatches([{}, header, header, {}, ...Array(128).fill({})])];
assert.deepEqual(split.map(g => g.length), [1, 2, 128, 1]);
programs.push(...groups);
const workers = Array.from({length: 6}, (_, index) =>
    structuredClone(programs.filter((_, i) => i % 6 === index)));
assert.deepEqual(inFixtureOrder(workers.reverse().flat(2)), cases);
assert.throws(() => inFixtureOrder(executed.slice(1)), /inventory/);
assert.throws(() => inFixtureOrder(executed.with(0, executed[1])), /inventory/);
assert.throws(() => inFixtureOrder(executed.with(0, {id: 'unexpected'})), /Missing Java result/);
console.log(JSON.stringify(ordered.map(row => row.id)));
"""
        result = reproduce.command(['node', '--input-type=module', '-e', script], None)
        self.assertEqual(result['status'], 0, result['stderr'])
        reproduce.verify_inventory(json.loads(result['stdout']))

    def test_java_rejects_invalid_worker_limits_before_build(self):
        script = """
import assert from 'node:assert/strict';
import { availableParallelism } from 'node:os';
import { java } from './tests/coverage/java/run.ts';
for (const limit of ['0', '-1', '1.25', 'NaN', String(availableParallelism() + 1)]) {
    await assert.rejects(java(process.cwd(), process.argv[1], {ZIRAN_COVERAGE_JOBS: limit}), /ZIRAN_COVERAGE_JOBS/);
}
"""
        directory = Path(self.scratch.name)
        result = reproduce.command(['node', '--input-type=module', '-e', script, str(directory)], None)
        self.assertEqual(result['status'], 0, result['stderr'])
        self.assertFalse((directory / 'java').exists())

    def setUp(self):
        self.scratch = tempfile.TemporaryDirectory()
        self.addCleanup(self.scratch.cleanup)
        self.source = Path(self.scratch.name) / 'source.java'
        self.source.write_text('class Source {}')
        self.before = {'artifacts': {'compiler': '1' * 64, 'runner': '2' * 64},
                       'inputs_sha256': '3' * 64}
        self.capture = {'suite': 'java', 'inputs': [
            {'path': str(self.source), 'sha256': reproduce.digest(self.source)}]}
        imports = ['modules/time/gregorian.h', 'src/compiler/frontends/c99/include/math.h',
                   'src/compiler/frontends/java/archives.c', 'src/compiler/shared/jvm/calendar.c',
                   'src/compiler/frontends/java/numeric.c', 'src/compiler/shared/jvm/tables.bin']
        self.capture['inputs'].extend({'path': name, 'sha256': reproduce.digest(reproduce.ROOT / name)}
                                      for name in imports)
        self.measurement = {
            'frozen_imports_sha256': hashlib.sha256(json.dumps(
                self.capture['inputs'][1:], separators=(',', ':')).encode()).hexdigest(),
            'artifacts': dict(self.before['artifacts'], worker='4' * 64,
                              reference='5' * 64, native_runtime='6' * 64,
                              native_headers='7' * 64, image_reader='a' * 64),
            'capture': self.capture,
            'capture_sha256': hashlib.sha256(json.dumps(
                self.capture, separators=(',', ':')).encode()).hexdigest(),
            'validated_before_and_after_freeze': True,
            'artifacts_stable': True, 'imports_stable': True}
        self.results = [{'id': 'regression', 'status': 'pass',
                         'backends': dict.fromkeys(['compile', 'zx', 'portable', 'native'], 'pass')}]

    def check(self, results=None, measurement=None):
        return reproduce.check_results(results or self.results, ['regression'],
                                       measurement or self.measurement, self.before)

    def test_complete_evidence(self):
        self.assertEqual(self.check(), [])

    def test_reader_and_imports_required(self):
        measurement = copy.deepcopy(self.measurement)
        del measurement['artifacts']['image_reader']
        with self.assertRaisesRegex(RuntimeError, 'artifact inventory'):
            self.check(measurement=measurement)
        measurement = dict(self.measurement, frozen_imports_sha256='0' * 64)
        with self.assertRaisesRegex(ValueError, 'import digest'):
            self.check(measurement=measurement)

    def test_lowering_alone_cannot_pass(self):
        results = copy.deepcopy(self.results)
        results[0]['backends'] = {'compile': 'pass'}
        with self.assertRaisesRegex(RuntimeError, 'Unsupported passing claim'):
            self.check(results=results)

    def test_swapped_compiler_rejected(self):
        measurement = copy.deepcopy(self.measurement)
        measurement['artifacts']['compiler'] = '8' * 64
        with self.assertRaisesRegex(RuntimeError, 'Frozen compiler differs'):
            self.check(measurement=measurement)

    def test_duplicate_or_missing_case_rejected(self):
        with self.assertRaisesRegex(RuntimeError, 'result inventory'):
            self.check(results=self.results * 2)

    def test_changed_capture_rejected(self):
        measurement = copy.deepcopy(self.measurement)
        measurement['capture']['inputs'][0]['sha256'] = '9' * 64
        with self.assertRaisesRegex(RuntimeError, 'capture digest mismatch'):
            self.check(measurement=measurement)

    def test_source_edit_identified(self):
        self.source.write_text('class Changed {}')
        self.assertEqual(self.check()[0]['path'], str(self.source))

    def test_build_evidence_requires_observation_and_unchanged_production_source(self):
        self.assertFalse(reproduce.build_measurement_matches({}, self.before, None))
        self.assertFalse(reproduce.build_measurement_matches(self.measurement, self.before, None))
        self.assertTrue(reproduce.build_measurement_matches(self.measurement, self.before, 'a' * 32))
        self.assertTrue(reproduce.build_measurement_matches(self.measurement, self.before, 'b' * 36))
        self.source.write_text('class Changed {}')
        self.assertFalse(reproduce.build_measurement_matches(self.measurement, self.before, 'a' * 32))

    def test_cache_retention_is_separate_from_execution_identity(self):
        before = {'artifacts': {'compiler': '1' * 64},
                  'manifests': {'compiler': {'sha256': '2' * 64, 'archive_sha256': '3' * 64}}}
        after = copy.deepcopy(before)
        after['manifests']['compiler']['archive_sha256'] = None
        self.assertEqual(reproduce.execution_identity(before), reproduce.execution_identity(after))
        after['artifacts']['compiler'] = '4' * 64
        self.assertNotEqual(reproduce.execution_identity(before), reproduce.execution_identity(after))


if __name__ == '__main__':
    unittest.main()
