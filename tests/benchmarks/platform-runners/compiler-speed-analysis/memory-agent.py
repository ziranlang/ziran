"""Bounded Linux x86-64 GDB arena census; never serialize heap contents or addresses."""
from collections import defaultdict
import gdb
import json
import os
from pathlib import Path
import struct

REPORT = Path(os.environ.pop('MEMORY_REPORT'))
LAYOUT = json.loads(os.environ.pop('MEMORY_LAYOUT'))
PHASES = json.loads(os.environ.pop('MEMORY_PHASES'))
LIMIT = 8192
MAX_BYTES = 1 << 30
groups = defaultdict(lambda: dict(calls=0, chunks=0, used=0, capacity=0,
                                 maximum_used=0, maximum_capacity=0))
snapshots = []
calls = 0
walks = 0
failure = None
exit_code = None
phase_counts = defaultdict(lambda: dict(entry=0, returned=0))


def memory(label, arena=None):
    if len(snapshots) >= 256:
        raise ValueError('snapshot limit')
    pid = gdb.selected_inferior().pid
    row = {'boundary': label}
    for file, wanted in [('status', {'VmRSS', 'VmHWM', 'VmSwap'}),
                         ('smaps_rollup', {'Rss', 'Pss', 'Private_Clean', 'Private_Dirty'})]:
        for line in Path(f'/proc/{pid}/{file}').read_text().splitlines():
            key, _, value = line.partition(':')
            if key in wanted:
                number, unit = value.split()
                if unit != 'kB':
                    raise ValueError('unexpected memory unit')
                row[file + '.' + key + '_kib'] = int(number)
    if len(row) != 8:
        raise ValueError('incomplete process memory')
    if arena is not None:
        row['arena'] = arena
    snapshots.append(row)


def census():
    global walks
    inferior = gdb.selected_inferior()
    arena = int(gdb.parse_and_eval('$rdi'))
    pointer, = struct.unpack('<Q', inferior.read_memory(arena + LAYOUT['arena_head'], 8))
    seen = set()
    chunks = used = capacity = 0
    while pointer:
        if pointer in seen or chunks >= 32768 or walks >= 1000000:
            raise ValueError('allocation walk limit or cycle')
        seen.add(pointer)
        pointer, size, reserved = struct.unpack('<QQQ', inferior.read_memory(pointer, 24))
        if reserved < 65536 or size > reserved or size % LAYOUT['align']:
            raise ValueError('invalid allocation metadata')
        chunks += 1
        walks += 1
        used += size
        capacity += reserved
        if capacity > MAX_BYTES:
            raise ValueError('arena capacity limit')
    return dict(chunks=chunks, used=used, capacity=capacity,
                slack=capacity-used, headers=chunks*LAYOUT['header'])


def failed(exc):
    global failure
    # An exception message could contain an address or source text.
    failure = type(exc).__name__
    return True


class End(gdb.FinishBreakpoint):
    def __init__(self, label):
        super().__init__(gdb.newest_frame(), internal=True)
        self.label = label

    def stop(self):
        try:
            memory(self.label + '.return')
            if self.label in PHASES:
                phase_counts[self.label]['returned'] += 1
            return False
        except Exception as exc:
            return failed(exc)

    def out_of_scope(self):
        global failure
        failure = 'UnwoundBoundary'


class Start(gdb.Breakpoint):
    def __init__(self, label):
        super().__init__(label, internal=True)
        self.label = label
        if self.pending or len(self.locations) != 1:
            raise ValueError('unresolved or ambiguous boundary')

    def stop(self):
        global calls
        try:
            if self.label != 'source_free':
                memory(self.label + '.entry')
                phase_counts[self.label]['entry'] += 1
                End(self.label)
                return False
            calls += 1
            if calls > LIMIT:
                raise ValueError('free event limit')
            data = census()
            frame = gdb.newest_frame().older()
            caller = frame.name() if frame else 'outermost'
            caller = caller or 'unnamed'
            if len(groups) >= 128 and caller not in groups:
                raise ValueError('caller limit')
            group = groups[caller]
            group['calls'] += 1
            for key in ('chunks', 'used', 'capacity'):
                group[key] += data[key]
            for key in ('used', 'capacity'):
                group['maximum_' + key] = max(group['maximum_' + key], data[key])
            if data['capacity'] >= (1 << 20):
                memory('source_free.' + caller + '.entry', data)
                End('source_free.' + caller)
            return False
        except Exception as exc:
            return failed(exc)


def exited(event):
    global exit_code
    exit_code = getattr(event, 'exit_code', None)


try:
    if LAYOUT['arena_head'] != 0 or LAYOUT['header'] != 64 or LAYOUT['align'] != 16:
        raise ValueError('unsupported verified allocator layout')
    gdb.execute('set pagination off')
    gdb.execute('set confirm off')
    gdb.execute('set startup-with-shell off')
    gdb.execute('set print thread-events off')
    gdb.events.exited.connect(exited)
    for name in ['source_free', *PHASES]:
        Start(name)
    gdb.execute('run', to_string=True)
    if failure or exit_code != 0 or not calls:
        raise RuntimeError('inferior or boundary failed')
    if any(not phase_counts[name]['entry'] or
           phase_counts[name]['entry'] != phase_counts[name]['returned'] for name in PHASES):
        raise ValueError('missing or unbalanced phase boundary')
    result = dict(valid=True, unscored=True, free_calls=calls, chunks_walked=walks,
                  arena_release_totals=dict(groups), boundaries=snapshots, layout=LAYOUT,
                  phase_counts=dict(phase_counts))
except Exception as exc:
    result = dict(valid=False, error=failure or type(exc).__name__)
finally:
    if gdb.selected_inferior().pid:
        gdb.execute('kill', to_string=True)
    with REPORT.open('x') as stream:
        json.dump(result, stream, separators=(',', ':'), allow_nan=False)
        stream.write('\n')
    gdb.execute('quit ' + ('0' if result['valid'] else '1'))
