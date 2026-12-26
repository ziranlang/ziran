"""Linux accounting. A process identity includes its start tick."""
from collections import Counter, defaultdict
from pathlib import Path
import re
import time

FIELDS = 'Pss Rss Private_Clean Private_Dirty Shared_Clean Shared_Dirty Anonymous SwapPss'.split()
HEADER = re.compile(r'^[\da-f]+-[\da-f]+ ')


def stat(pid):
    fields = Path(f'/proc/{pid}/stat').read_text().rsplit(')', 1)[1].split()
    return dict(zip(('ppid', 'minflt', 'majflt', 'user_ticks', 'system_ticks', 'start_ticks'),
                    (int(fields[i]) for i in (1, 7, 9, 11, 12, 19))))


def tree(pid):
    pending = [pid]
    seen = set()
    while pending:
        child = pending.pop()
        if child in seen:
            continue
        seen.add(child)
        yield child
        for file in Path(f'/proc/{child}/task').glob('*/children'):
            try:
                pending.extend(map(int, file.read_text().split()))
            except (ProcessLookupError, FileNotFoundError):
                pass


def rollup(pid):
    with open(f'/proc/{pid}/smaps_rollup') as stream:
        return {line.split(':')[0]: int(line.split()[1]) for line in stream if line.split(':')[0] in FIELDS}


def mappings(pid):
    groups = defaultdict(Counter)
    count = 0
    with open(f'/proc/{pid}/smaps') as stream:
        for line in stream:
            if HEADER.match(line):
                count += 1
                _, perms, offset, dev, inode, *path = line.split(maxsplit=5)
                name = Path(path[0].strip()).name if path else 'anonymous'
                if name.startswith('[') and name != '[heap]':
                    name = 'kernel-or-stack'
                key = (name, dev, int(inode), int(offset, 16), perms)
                group = groups[key]
            elif (field := line.split(':')[0]) in FIELDS:
                group[field] += int(line.split()[1])
    return groups, count


def sample(pid):
    start = time.monotonic_ns()
    info = stat(pid)
    first = rollup(pid)
    groups, count = mappings(pid)
    last = rollup(pid)
    if stat(pid)['start_ticks'] != info['start_ticks']:
        raise RuntimeError('pid reuse')
    residual = {k: last[k]-sum(g[k] for g in groups.values()) for k in FIELDS}
    jitter = {k: abs(last[k]-first[k]) for k in FIELDS}
    bad = [k for k in FIELDS if abs(residual[k]) > jitter[k]+(count if k in ('Pss','SwapPss') else 0)]
    total = dict(category='rollup', **last, residual=residual, jitter=jitter, vmas=count, outside=bad)
    rows = [total] + [dict(category=name, device=dev, inode=ino, offset=off, perms=perms, **values)
                      for (name, dev, ino, off, perms), values in groups.items()]
    return dict(pid=pid, sample_ns=start, duration_ns=time.monotonic_ns()-start, **info), rows
