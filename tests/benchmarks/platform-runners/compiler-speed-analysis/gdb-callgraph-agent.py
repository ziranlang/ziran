"""Run only inside batch GDB on Linux. Never request stack text or argument values."""
from collections import Counter
import gdb
import hashlib
import json
import os
from pathlib import Path
import signal
import struct
import threading
import time
import traceback

REPORT = Path(os.environ.pop('GRAPH_REPORT'))
LIMIT = 512
DEPTH = 64
INTERVAL = 10_000_000


def digest(path):
    with open(path, 'rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def verify_elf(path):
    with open(path, 'rb') as stream:
        header = stream.read(64)
        if header[:6] != b'\x7fELF\x02\x01' or struct.unpack_from('<HH', header, 16) != (3, 62):
            raise ValueError('requires x86-64 ELF PIE or shared object')
        offset, = struct.unpack_from('<Q', header, 32)
        size, count = struct.unpack_from('<HH', header, 54)
        for i in range(count):
            stream.seek(offset + i * size)
            kind, _, file_offset, vaddr = struct.unpack('<IIQQ', stream.read(24))
            if kind == 1:
                if file_offset or vaddr:
                    raise ValueError('nonzero first load segment')
                return
    raise ValueError('no load segment')


def mappings(pid):
    # Linux PIE/shared objects whose first PT_LOAD maps offset zero at vaddr zero.
    base, executable = {}, []
    with open(f'/proc/{pid}/maps') as stream:
        for line in stream:
            parts = line.rstrip().split(None, 5)
            if len(parts) != 6 or not parts[5].startswith('/'):
                continue
            bounds, perms, offset, _, _, path = parts
            lo, hi = (int(s, 16) for s in bounds.split('-'))
            if int(offset, 16) == 0:
                if path in base:
                    raise ValueError('ambiguous object mapping')
                base[path] = lo
            if 'x' in perms:
                executable.append((lo, hi, path))
    return [(lo, hi, path, base[path]) for lo, hi, path in executable if path in base]


def chain(images, objects):
    frames = []
    frame = gdb.newest_frame()
    while frame is not None and len(frames) < DEPTH:
        pc = frame.pc()
        for lo, hi, path, base in images:
            if lo <= pc < hi:
                label = Path(path).name
                if label not in objects:
                    verify_elf(path)
                if objects.setdefault(label, path) != path:
                    raise RuntimeError('ambiguous object label')
                frames.append((label, frame.name() or '??', pc - base))
                break
        else:
            frames.append(('unmapped', '??', None))
        older = frame.older()
        if older is None:
            reason = frame.unwind_stop_reason()
            return tuple(frames), ('complete' if reason in (gdb.FRAME_UNWIND_OUTERMOST,
                                                            gdb.FRAME_UNWIND_NO_REASON)
                                   else 'unwind_' + str(reason))
        frame = older
    return tuple(frames), 'depth_limit'


def resume(pid, fd, deadline, sample):
    # Linux MAKE_PROCESS_CPUCLOCK(pid, CPUCLOCK_SCHED). GDB and its timer
    # consume no part of this clock. A pidfd binds signals to this inferior.
    clock = (~pid << 3) | 2
    target = time.clock_gettime_ns(clock) + INTERVAL
    done = threading.Event()
    fired = []

    def timer():
        try:
            while not done.wait(0.001):
                if time.monotonic() >= deadline:
                    signal.pidfd_send_signal(fd, signal.SIGKILL)
                    return
                if sample and not fired and time.clock_gettime_ns(clock) >= target:
                    signal.pidfd_send_signal(fd, signal.SIGINT)
                    fired.append(True)
        except (ValueError, OSError):
            # A dead process can invalidate the clock before GDB sees exit.
            # Terminate a still-live inferior if the timer itself failed.
            try:
                signal.pidfd_send_signal(fd, signal.SIGKILL)
            except ProcessLookupError:
                pass

    with gdb.blocked_signals():
        worker = threading.Thread(target=timer)
        worker.start()
    try:
        gdb.execute('continue', to_string=True)
    finally:
        done.set()
        worker.join()
    return bool(fired)


def collect():
    for command in ('set confirm off', 'set pagination off', 'set print frame-arguments none',
                    'set print frame-info location', 'set startup-with-shell off',
                    'set disable-randomization off', 'set inferior-tty /dev/null',
                    'handle SIGINT stop nopass'):
        gdb.execute(command, to_string=True)
    gdb.execute('start', to_string=True)
    inferior = gdb.selected_inferior()
    pid = inferior.pid
    fd = os.pidfd_open(pid)
    deadline = time.monotonic() + 45
    paths, reasons, objects = Counter(), Counter(), {}
    stops, exits = [], []
    gdb.events.stop.connect(stops.append)
    gdb.events.exited.connect(exits.append)
    samples = 0
    try:
        binary = digest(f'/proc/{pid}/exe')
        while not exits:
            stops.clear()
            fired = resume(pid, fd, deadline, samples < LIMIT)
            if exits:
                break
            if not fired or len(stops) != 1 or getattr(stops[0], 'stop_signal', '') != 'SIGINT':
                raise RuntimeError('unexpected stop')
            if len(inferior.threads()) != 1:
                raise RuntimeError('requires a single-threaded build')
            frames, reason = chain(mappings(pid), objects)
            paths[frames] += 1
            reasons[reason] += 1
            samples += 1
        if getattr(exits[0], 'exit_code', None) != 0 or not samples:
            raise RuntimeError('no samples or abnormal exit')
    finally:
        os.close(fd)
        if inferior.pid:
            gdb.execute('kill', to_string=True)
    return dict(gdb=gdb.VERSION, executable_sha256=binary, samples=samples,
                interval_cpu_ns=INTERVAL, sample_limit=LIMIT, depth_limit=DEPTH,
                unwind=dict(reasons), objects={name: digest(path) for name, path in objects.items()},
                paths=[dict(count=n, leaf_first=frames) for frames, n in paths.most_common()])


try:
    result = collect()
except BaseException as exc:
    result = dict(error=type(exc).__name__, line=traceback.extract_tb(exc.__traceback__)[-1].lineno)
with REPORT.open('x') as output:
    json.dump(result, output)
