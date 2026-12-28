"""Check the portable NDK host against Linux independently of the C wrappers."""

import errno
import json
import os
from pathlib import Path
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[3]


def query(name, calls):
    script = '''
        import {nodeNative} from './src/platform/posix/node-host.ts';
        const run = nodeNative(process.argv[1]);
        console.log(JSON.stringify(JSON.parse(process.argv[2]).map(args => run(...args))));
    '''
    return json.loads(subprocess.check_output(
        ['node', '--input-type=module', '-e', script, name, json.dumps(calls)], cwd=ROOT, timeout=30))


@unittest.skipUnless(sys.platform == 'linux', 'Linux host queries')
class LinuxHost(unittest.TestCase):
    def test_process_group_and_user_priorities(self):
        # Node inherits the caller's nice value, group and real user.
        pairs = [(os.PRIO_PROCESS, 0), (os.PRIO_PROCESS, os.getpid()),
                 (os.PRIO_PGRP, 0), (os.PRIO_PGRP, os.getpgrp()),
                 (os.PRIO_USER, 0), (os.PRIO_USER, os.getuid())]
        expected = [[0, os.getpriority(which, who)] for which, who in pairs]
        self.assertEqual(query('host.resources', [[1, *pair] for pair in pairs]), expected)

    def test_priority_errors(self):
        calls = [[1, -1, 0], [1, 3, 0], [1, 0, -1], [1, 0, 1.5], [1, 0, 2**32],
                 [1, 0, 100000000], [1, 1, 100000000]]
        self.assertEqual(query('host.resources', calls), [[errno.EINVAL]] * 5 + [[errno.ESRCH]] * 2)

    def test_affinity_mask_and_current_processor(self):
        # The child inherits our affinity. Compare both its calling thread
        # and an explicit PID with an independent kernel query in the parent.
        allowed = os.sched_getaffinity(0)
        current, child, parent = query('host.scheduler', [[3, 0], [4, 0, 8192], [4, os.getpid(), 8192]])
        self.assertEqual(current[0], 0)
        self.assertIn(current[1], allowed)
        self.assertEqual(child, parent)
        self.assertEqual(child[0], 0)
        mask = child[1].encode('latin1')
        self.assertTrue(0 < len(mask) <= 8192)
        word = 8 if '64' in os.uname().machine or os.uname().machine == 's390x' else 4
        self.assertEqual(len(mask) % word, 0)
        seen = set()
        for i in range(0, len(mask), word):
            bits = int.from_bytes(mask[i:i + word], sys.byteorder)
            seen.update(8 * i + bit for bit in range(8 * word) if bits & (1 << bit))
        self.assertEqual(seen, allowed)
        self.assertEqual(query('host.scheduler', [[4, 0, len(mask)], [4, 0, len(mask) - 1]]),
                         [child, [errno.EINVAL]])

    def test_cpu_and_node(self):
        allowed = os.sched_getaffinity(0)
        current, invalid = query('host.scheduler', [[11, 0], [11, os.getpid()]])
        self.assertEqual(current[0], 0)
        _, cpu, node = current
        self.assertIn(cpu, allowed)
        self.assertTrue(Path(f'/sys/devices/system/node/node{node}/cpu{cpu}').is_dir())
        self.assertEqual(invalid, [errno.EINVAL])

    def test_affinity_errors(self):
        invalid = [[4, 0, size] for size in (0, 1, 127, -8, 1.5, 2**31)] + [[4, 1.5, 128]]
        missing = [[4, pid, 8192] for pid in (-1, 100000000)]
        self.assertEqual(query('host.scheduler', invalid + missing),
                         [[errno.EINVAL]] * len(invalid) + [[errno.ESRCH]] * len(missing))

    def test_monotonic_wait_durations(self):
        invalid = [[6, 1, -1, 0], [6, 1, 0, 1e9], [7, 1, 1, -1], [7, 1, 2**63, 0]]
        self.assertEqual(query('time.clock', invalid), [[errno.EINVAL]] * len(invalid))
        self.assertEqual(query('time.clock', [[6, 1, 0, 1], [7, 1, 0, 1]]), [[0, 0, 0]] * 2)

    def test_timer_deadlines_and_handle_lifetime(self):
        script = '''
            import {nodeNative} from './src/platform/posix/node-host.ts';
            import assert from 'node:assert/strict';
            import {constants} from 'node:os';
            const timer = nodeNative('host.clockTimer');
            const [err, id] = timer(0, 1);
            assert.equal(err, 0);
            const zero = [0, 0, 0, 0, 0];
            assert.deepEqual(timer(3, id), zero);
            assert.deepEqual(timer(4, id, 0, 0, 1000000, 0, 0), zero);
            Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 10);
            assert.deepEqual(timer(3, id), zero);
            // An expired periodic deadline rolls forward by whole intervals.
            assert.deepEqual(timer(4, id, 1, 0, 1, 0, 20000000), zero);
            const [status, sec, ns, interval, sub] = timer(3, id);
            assert.deepEqual([status, sec, interval, sub], [0, 0, 0, 20000000]);
            assert.ok(ns > 0 && ns <= 20000000);
            assert.deepEqual(timer(2, id), [0, 0]);
            // Invalid replacements must leave the active deadline unchanged.
            for (const args of [[0, -1, 0, 0, 0], [0, 0, 1e9, 0, 0],
                                [0, 0, 1, 0, -1], [2**31, 0, 1, 0, 0]]) {
                assert.deepEqual(timer(4, id, ...args), [constants.errno.EINVAL]);
                assert.deepEqual(timer(3, id).slice(3), [0, 20000000]);
            }
            assert.deepEqual(timer(4, id, 0, 0, 0, 0, 0).slice(3), [0, 20000000]);
            assert.deepEqual(timer(3, id), zero);
            assert.deepEqual(timer(1, id), [0]);
            for (const op of [1, 2, 3, 4]) {
                assert.deepEqual(timer(op, id), [constants.errno.EINVAL]);
                assert.deepEqual(timer(op, {}), [constants.errno.EINVAL]);
            }
        '''
        subprocess.run(['node', '--input-type=module', '-e', script], cwd=ROOT, timeout=30, check=True)

    def test_volume_pages(self):
        (result,) = query('host.machine', [[4, 0]])
        self.assertEqual(result[:3], [0, os.sysconf('SC_PAGE_SIZE'), os.sysconf('SC_PHYS_PAGES')])
        self.assertIs(type(result[3]), int)
        self.assertTrue(0 <= result[3] <= result[2])


if __name__ == '__main__':
    unittest.main()
