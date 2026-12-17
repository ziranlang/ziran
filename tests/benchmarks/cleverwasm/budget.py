"""Linux sampled aggregate RSS allowance and isolated command cleanup.

RSS is a sum (shared pages can appear in more than one process), not a kernel
allocation limit. Short peaks between samples can be missed or overshoot it.
"""
import json
import math
import os
from pathlib import Path
import signal
import select
import subprocess
import tempfile
import threading
from time import monotonic, monotonic_ns, sleep

DIAGNOSTIC_BYTES = 4096
_current = None


def _processes():
    rows = {}
    with os.scandir('/proc') as entries:
        for entry in entries:
            if not entry.name.isdecimal():
                continue
            try:
                text = Path(entry.path, 'stat').read_text()
                fields = text[text.rindex(')') + 2:].split()
                rows[int(entry.name)] = dict(parent=int(fields[1]), group=int(fields[2]),
                    session=int(fields[3]), born=int(fields[19]),
                    rss=int(fields[21]) * os.sysconf('SC_PAGE_SIZE'), state=fields[0])
            except (FileNotFoundError, ProcessLookupError, PermissionError):
                pass
    return rows


def _descendants(rows, roots):
    selected = set(roots)
    children = {}
    for pid, row in rows.items():
        children.setdefault(row['parent'], []).append(pid)
    pending = list(selected)
    while pending:
        for pid in children.get(pending.pop(), ()):
            if pid not in selected:
                selected.add(pid)
                pending.append(pid)
    return selected & rows.keys()


class _Command:
    def __init__(self, process, phase):
        self.process = process
        self.phase = phase
        self.known = {}
        self.peak = 0
        self.samples = 0
        self.violation = None
        self.lock = threading.RLock()

    def members(self, rows):
        with self.lock:
            return self._members(rows)

    def _members(self, rows):
        roots = {pid for pid, born in self.known.items()
                 if pid in rows and rows[pid]['born'] == born}
        # start_new_session makes this ID private to the submitted command.
        roots.update(pid for pid, row in rows.items()
                     if row['session'] == self.process.pid)
        members = _descendants(rows, roots)
        self.known.update((pid, rows[pid]['born']) for pid in members)
        return members

    def signal(self, sig, rows):
        members = self.members(rows)
        groups = {rows[pid]['group'] for pid in members
                  if rows[pid]['session'] == self.process.pid}
        for group in groups:
            if group == os.getpgrp():
                raise RuntimeError('Refusing to signal the driver process group')
            try:
                os.killpg(group, sig)
            except ProcessLookupError:
                pass
        # Also cover observed descendants that created their own session.
        for pid in members:
            if pid == os.getpid():
                raise RuntimeError('Refusing to signal the driver')
            try:
                # Recheck identity immediately before signalling a remembered PID.
                text = Path('/proc', str(pid), 'stat').read_text()
                if int(text[text.rindex(')') + 2:].split()[19]) == self.known[pid]:
                    os.kill(pid, sig)
            except (FileNotFoundError, ProcessLookupError):
                pass


class MemoryBudget:
    def __init__(self, memory_mib, timing_cpu, interval=0.05, record_path=None):
        if memory_mib <= 0 or interval <= 0:
            raise ValueError('Memory allowance and sampling interval must be positive')
        allowed = os.sched_getaffinity(0)
        candidates = allowed - {timing_cpu}
        if timing_cpu not in allowed or not candidates:
            raise ValueError('Need the timing CPU and a separate permitted watchdog CPU')
        self.limit = int(memory_mib * 1048576)
        self.cpu = min(candidates)
        self.interval = interval
        self.record_path = record_path
        self.peak = self.samples = self.last_rss = 0
        self.failures = []
        self.active = set()
        self.lock = threading.RLock()
        self.stop = threading.Event()
        self.ready = threading.Event()
        self.error = None
        self.driver_violation = None

    def __enter__(self):
        global _current
        if _current is not None:
            raise RuntimeError('A memory budget is already active')
        if threading.current_thread() is not threading.main_thread():
            raise RuntimeError('The refresh memory budget must be owned by the main thread')
        self.previous_signal = signal.signal(signal.SIGUSR1, self._driver_exceeded)
        self.thread = threading.Thread(target=self._watch, name='cleverwasm-rss', daemon=True)
        self.thread.start()
        try:
            self.ready.wait()
            if self.error:
                raise RuntimeError(self.error)
        except BaseException:
            self.stop.set()
            self.thread.join()
            signal.signal(signal.SIGUSR1, self.previous_signal)
            raise
        _current = self
        return self

    def __exit__(self, kind, value, traceback):
        global _current
        self.stop.set()
        self.thread.join()
        signal.signal(signal.SIGUSR1, self.previous_signal)
        _current = None
        if self.error and kind is None:
            raise RuntimeError(self.error)

    def _driver_exceeded(self, number, frame):
        raise MemoryError('Driver RSS allowance exceeded: ' + str(self.driver_violation))

    def _watch(self):
        try:
            os.sched_setaffinity(0, {self.cpu})
            while not self.stop.is_set():
                rows = _processes()
                with self.lock:
                    members = _descendants(rows, {os.getpid()})
                    for command in self.active:
                        members.update(command.members(rows))
                    rss = sum(rows[pid]['rss'] for pid in members)
                    self.samples += 1
                    self.last_rss = rss
                    self.peak = max(self.peak, rss)
                    for command in self.active:
                        command.samples += 1
                        command.peak = max(command.peak, rss)
                    if rss > self.limit:
                        for command in self.active:
                            if command.violation is None:
                                command.violation = dict(reason='aggregate RSS allowance exceeded',
                                    phase=command.phase, sampled_rss_bytes=rss, limit_bytes=self.limit,
                                    sampled_overshoot_bytes=rss - self.limit,
                                    process_count=len(members),
                                    largest_process_rss_bytes=max(rows[pid]['rss'] for pid in members))
                                self.failures.append(command.violation)
                            command.signal(signal.SIGKILL, rows)
                    if rows[os.getpid()]['rss'] > self.limit and self.driver_violation is None:
                        self.driver_violation = dict(reason='driver RSS allowance exceeded', phase='driver',
                            sampled_rss_bytes=rows[os.getpid()]['rss'], limit_bytes=self.limit,
                            sampled_overshoot_bytes=rows[os.getpid()]['rss'] - self.limit)
                        self.failures.append(self.driver_violation)
                        # Python handles this on the main thread, so pure-Python
                        # driver allocations also stop with a saved failure.
                        os.kill(os.getpid(), signal.SIGUSR1)
                self.ready.set()
                self.stop.wait(self.interval)
        except BaseException as error:
            self.error = 'RSS watchdog failed: ' + repr(error)
            with self.lock:
                for command in self.active:
                    command.signal(signal.SIGKILL, _processes())
        finally:
            self.ready.set()

    def snapshot(self):
        with self.lock:
            return dict(mechanism='sampled Linux procfs driver plus managed descendant RSS sum',
                limit_bytes=self.limit, sampled_peak_rss_bytes=self.peak, samples=self.samples,
                sampled_overshoot_bytes=max(0, self.peak - self.limit),
                interval_seconds=self.interval, watcher_cpu=self.cpu,
                includes_driver=True, shared_pages_counted_per_process=True,
                hard_kernel_limit=False, resource_failures=list(self.failures),
                watchdog_error=self.error, driver_memory_failure=self.driver_violation)

    def record(self, row):
        if self.record_path:
            with self.lock, Path(self.record_path).open('a') as stream:
                stream.write(json.dumps(row) + '\n')


class MemoryExceeded(subprocess.CalledProcessError):
    def __init__(self, result):
        super().__init__(result.returncode, result.args, result.stdout, result.stderr)
        self.resources = result.resources


def _cleanup(command):
    # Clean the whole private session even if its leader exited first. No pipe
    # draining can be held open indefinitely by a surviving grandchild.
    rows = _processes()
    if not any(rows[pid]['state'] != 'Z' for pid in command.members(rows)):
        return
    command.signal(signal.SIGTERM, rows)
    deadline = monotonic() + 3
    while monotonic() < deadline:
        rows = _processes()
        if not any(rows[pid]['state'] != 'Z' for pid in command.members(rows)):
            return
        sleep(0.02)
    command.signal(signal.SIGKILL, _processes())


def execute(argv, *, phase, timeout=None, env=None, cwd=None, check=True):
    """Run unchanged argv/affinity, return separate byte stdout and stderr tail.

    stderr is bounded to 4096 bytes, with original size/truncation in resources.
    stdout is retained verbatim. Capturing to files avoids pipe-draining hangs
    and unbounded stderr buffers. elapsed_ns ends when the direct child exits.
    """
    budget = _current
    if budget and budget.last_rss > budget.limit:
        # A just-terminated command can leave the previous sample above the
        # allowance. Wait for a fresh off-CPU sample before admitting the next.
        budget.ready.clear()
        if not budget.ready.wait(2):
            raise RuntimeError('RSS watchdog did not provide a fresh admission sample')
    if budget:
        with budget.lock:
            if budget.error:
                raise RuntimeError(budget.error)
            if budget.last_rss > budget.limit:
                raise RuntimeError('Driver already exceeds aggregate RSS allowance before ' + phase)
    start = monotonic_ns()
    inherited_affinity = sorted(os.sched_getaffinity(0))
    timed_out = False
    with tempfile.TemporaryFile() as stdout, tempfile.TemporaryFile() as stderr:
        process = subprocess.Popen(list(map(str, argv)), env=env, cwd=cwd,
            stdout=stdout, stderr=stderr, start_new_session=True)
        command = _Command(process, phase)
        if budget:
            with budget.lock:
                budget.active.add(command)
        try:
            # A pidfd provides an immediate exit notification without polling
            # on the benchmark CPU or rounding process times to wait()'s sleeps.
            descriptor = os.pidfd_open(process.pid)
            try:
                poller = select.poll()
                poller.register(descriptor, select.POLLIN)
                remaining = None if timeout is None else max(
                    0, math.ceil((timeout - (monotonic_ns() - start) / 1e9) * 1000))
                timed_out = not poller.poll(remaining)
            finally:
                os.close(descriptor)
            if not timed_out:
                process.wait()
            elapsed = monotonic_ns() - start
        finally:
            # Procfs cleanup is outside the timed interval and off the timed
            # CPU too. Only this driver thread moves; child affinity is intact.
            try:
                if budget:
                    os.sched_setaffinity(0, {budget.cpu})
                _cleanup(command)
                process.wait()
            finally:
                if budget:
                    os.sched_setaffinity(0, inherited_affinity)
                    with budget.lock:
                        budget.active.discard(command)
        stderr_size = stderr.tell()
        stderr.seek(max(0, stderr_size - DIAGNOSTIC_BYTES))
        diagnostic = stderr.read(DIAGNOSTIC_BYTES)
        stdout.seek(0)
        result = subprocess.CompletedProcess(argv, process.returncode, stdout.read(), diagnostic)
    result.resources = dict(phase=phase, elapsed_ns=elapsed, timeout_seconds=timeout,
        inherited_child_affinity=inherited_affinity,
        timed_out=timed_out, returncode=result.returncode,
        memory_limit_bytes=budget.limit if budget else None,
        sampled_overshoot_bytes=max(0, command.peak - budget.limit) if budget else None,
        sampled_peak_rss_bytes=command.peak, samples=command.samples,
        memory_failure=command.violation, stderr_bytes=stderr_size,
        stderr_truncated=stderr_size > DIAGNOSTIC_BYTES)
    if budget:
        budget.record(result.resources)
    if command.violation:
        raise MemoryExceeded(result)
    if timed_out:
        error = subprocess.TimeoutExpired(argv, timeout, result.stdout, result.stderr)
        error.resources = result.resources
        raise error
    if check and result.returncode:
        error = subprocess.CalledProcessError(result.returncode, argv, result.stdout, result.stderr)
        error.resources = result.resources
        raise error
    return result


def failure(error):
    resources = getattr(error, 'resources', {})
    return dict(phase=resources.get('phase'), returncode=getattr(error, 'returncode', None),
                stderr=(getattr(error, 'stderr', None) or b'')[-DIAGNOSTIC_BYTES:].decode(errors='replace'),
                resources=resources)
