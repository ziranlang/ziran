"""Real processes: aggregate memory, descendant cleanup and command diagnostics.

No compiler, SDK build, network or benchmark corpus is needed. Run serially
through desktop_run in the coordinator's shared benchmark lock slot.
"""
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import monotonic, sleep
import unittest

from budget import execute, failure, MemoryBudget, MemoryExceeded
from run import sample


def python(source, *args):
    return [sys.executable, '-B', '-c', source, *map(str, args)]


def alive(pid):
    try:
        text = Path('/proc', str(pid), 'stat').read_text()
        return text[text.rindex(')') + 2:].split()[0] != 'Z'
    except FileNotFoundError:
        return False


class BudgetTest(unittest.TestCase):
    def setUp(self):
        cpus = os.sched_getaffinity(0)
        if len(cpus) < 2:
            raise RuntimeError('Tests need two permitted CPUs for an off-timing-CPU watchdog')
        self.cpu = 31 if 31 in cpus else max(cpus)
        self.work = TemporaryDirectory()
        self.addCleanup(self.work.cleanup)
        self.path = Path(self.work.name)

    def assert_stopped(self, pids):
        deadline = monotonic() + 3
        while monotonic() < deadline and any(alive(pid) for pid in pids):
            sleep(0.02)
        self.assertTrue(all(not alive(pid) for pid in pids), pids)

    def test_nested_aggregate_memory_and_independent_command(self):
        # An unrelated child of this driver contributes RSS but must never be
        # signalled as part of the isolated command being stopped.
        sentinel = subprocess.Popen(python('import time; time.sleep(30)'))
        def stop_sentinel():
            if sentinel.poll() is None:
                sentinel.kill()
            sentinel.wait(timeout=3)
        self.addCleanup(stop_sentinel)
        pids = self.path / 'pids.json'
        allocation = 'import time; time.sleep(.2); buf=bytearray(70*1024*1024); time.sleep(20)'
        manager = ('import subprocess,sys,json,os; '
                   'kids=[subprocess.Popen([sys.executable,"-c",sys.argv[2]]) for _ in range(2)]; '
                   'open(sys.argv[1],"w").write(json.dumps([os.getpid()]+[p.pid for p in kids])); '
                   '[p.wait() for p in kids]')
        outer = ('import subprocess,sys; print("nested allocation",file=sys.stderr,flush=True); '
                 'subprocess.run([sys.executable,"-c",sys.argv[2],sys.argv[1],sys.argv[3]],check=True)')
        with MemoryBudget(128, self.cpu, interval=0.01,
                          record_path=self.path / 'resources.jsonl') as budget:
            with self.assertRaises(MemoryExceeded) as raised:
                execute(python(outer, pids, manager, allocation), phase='nested compiler', timeout=8)
            error = raised.exception
            resource = error.resources
            self.assertEqual(resource['phase'], 'nested compiler')
            violation = resource['memory_failure']
            self.assertGreater(violation['sampled_rss_bytes'], 128 * 1048576)
            self.assertEqual(violation['sampled_overshoot_bytes'],
                             violation['sampled_rss_bytes'] - 128 * 1048576)
            self.assertEqual(failure(error)['phase'], 'nested compiler')
            self.assertLess(violation['largest_process_rss_bytes'], 128 * 1048576)
            self.assertGreaterEqual(violation['process_count'], 4)
            self.assertIn('nested allocation', failure(error)['stderr'])
            self.assert_stopped(json.loads(pids.read_text()))
            self.assertIsNone(sentinel.poll())
            result = execute(python('print("after memory failure")'), phase='independent command', timeout=3)
            self.assertEqual(result.stdout, b'after memory failure\n')
            self.assertGreater(budget.snapshot()['sampled_peak_rss_bytes'], budget.limit)
        sentinel.terminate()
        sentinel.wait(timeout=3)
        rows = [json.loads(row) for row in (self.path / 'resources.jsonl').read_text().splitlines()]
        self.assertEqual([row['phase'] for row in rows], ['nested compiler', 'independent command'])

    def test_timeout_stops_descendant_that_ignores_term(self):
        pidfile = self.path / 'descendant'
        child = ('import os,signal,time; signal.signal(signal.SIGTERM,signal.SIG_IGN); '
                 'open(__import__("sys").argv[1],"w").write(str(os.getpid())); time.sleep(20)')
        parent = ('import subprocess,sys,time; '
                  'subprocess.Popen([sys.executable,"-c",sys.argv[2],sys.argv[1]]); '
                  'print("timeout detail",file=sys.stderr,flush=True); time.sleep(20)')
        start = monotonic()
        with MemoryBudget(256, self.cpu) as budget:
            with self.assertRaises(subprocess.TimeoutExpired) as raised:
                execute(python(parent, pidfile, child), phase='timeout compiler', timeout=0.4)
            self.assertLess(monotonic() - start, 6)
            self.assertIn(b'timeout detail', raised.exception.stderr)
            self.assertTrue(raised.exception.resources['timed_out'])
            self.assert_stopped([int(pidfile.read_text())])
            self.assertEqual(execute(python('print(23)'), phase='next', timeout=3).stdout, b'23\n')
            self.assertFalse(budget.snapshot()['resource_failures'])

    def test_stdout_stderr_exit_and_bounded_diagnostic(self):
        with MemoryBudget(256, self.cpu):
            source = 'import sys; sys.stdout.buffer.write(b"out\\x00data"); sys.stderr.write("diagnostic"); sys.exit(7)'
            proc = execute(python(source), phase='exit check', check=False, timeout=3)
            self.assertEqual((proc.stdout, proc.stderr, proc.returncode), (b'out\x00data', b'diagnostic', 7))
            with self.assertRaises(subprocess.CalledProcessError) as raised:
                execute(python(source), phase='checked exit', timeout=3)
            self.assertEqual(raised.exception.returncode, 7)
            self.assertEqual(raised.exception.stdout, b'out\x00data')
            proc = execute(python('import sys; sys.stderr.write("x"*100000+"TAIL")'),
                           phase='large diagnostic', timeout=3)
            self.assertEqual(len(proc.stderr), 4096)
            self.assertTrue(proc.stderr.endswith(b'TAIL'))
            self.assertEqual(proc.resources['stderr_bytes'], 100004)
            self.assertTrue(proc.resources['stderr_truncated'])
            failed = sample(python('import sys; sys.stderr.write("runtime reason"); sys.exit(9)'), 1, dict(os.environ))
            self.assertEqual(failed['returncode'], 9)
            self.assertEqual(failed['stderr'], 'runtime reason')
            good = sample(python('import json; [print(json.dumps(dict(value=7,ns=123))) for _ in range(8)]'),
                          7, dict(os.environ))
            self.assertEqual(good['ms'], [0.000123] * 5)
            self.assertNotIn('error', good)
            external = python('import json; [print(json.dumps(dict(value=7,ns=123,host_calls=4))) for _ in range(8)]')
            good = sample(external, 7, dict(os.environ), host_calls=4)
            self.assertEqual(good['host_calls'], [4] * 8)
            self.assertIn('error', sample(external, 7, dict(os.environ), host_calls=5))
            missing = python('import json; [print(json.dumps(dict(value=7,ns=123))) for _ in range(8)]')
            self.assertIn('error', sample(missing, 7, dict(os.environ), host_calls=4))

    def test_watcher_does_not_change_child_affinity(self):
        previous = os.sched_getaffinity(0)
        with MemoryBudget(256, self.cpu) as budget:
            try:
                os.sched_setaffinity(0, {self.cpu})
                proc = execute(python('import os,json,time; print(json.dumps(sorted(os.sched_getaffinity(0)))); time.sleep(.1)'),
                               phase='affinity check', timeout=3)
                self.assertEqual(json.loads(proc.stdout), [self.cpu])
                self.assertNotEqual(budget.cpu, self.cpu)
                self.assertGreater(budget.snapshot()['samples'], 1)
            finally:
                os.sched_setaffinity(0, previous)

    def test_driver_allocation_is_enforced(self):
        source = '''import json,sys,time
sys.path.insert(0,sys.argv[1])
from budget import MemoryBudget
budget=MemoryBudget(64,int(sys.argv[2]),interval=.01)
try:
    with budget:
        allocation=bytearray(80*1024*1024)
        time.sleep(4)
except MemoryError:
    print(json.dumps(budget.snapshot()))
else:
    raise SystemExit("driver memory allowance was not enforced")
'''
        result = execute(python(source, Path(__file__).resolve().parent, self.cpu),
                         phase='separate driver allocation', timeout=6)
        receipt = json.loads(result.stdout)
        self.assertGreater(receipt['driver_memory_failure']['sampled_rss_bytes'], 64 * 1048576)
        self.assertTrue(receipt['includes_driver'])
        self.assertFalse(receipt['hard_kernel_limit'])


if __name__ == '__main__':
    unittest.main()
