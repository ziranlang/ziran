"""Controlled loader costs before guest initialization, no GUI claims."""
import contextlib
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
GUEST = ROOT.parents[1] / 'waozi/werkzeug/build/workbook.zx.bin'


def sample(proc, st):
    fields = proc.stdout.readline().split()
    assert len(fields) == 4, proc.poll()
    base = Path('/proc') / str(proc.pid)
    def counters(lines):
        return {s.split(':')[0]: int(s.split()[1]) for s in lines if s.startswith(('Pss:', 'Shared_Clean:', 'Private_Dirty:', 'SwapPss:'))}
    data = counters((base / 'smaps_rollup').read_text().splitlines())
    selected = False
    block = []
    for line in (base / 'smaps').read_text().splitlines():
        parts = line.split()
        if '-' in parts[0]:
            selected = (int(parts[4]) == st.st_ino and int(parts[2], 16) == 0 and
                        tuple(int(x, 16) for x in parts[3].split(':')) == (os.major(st.st_dev), os.minor(st.st_dev)))
            if selected:
                assert parts[1] == 'r--p'
        elif selected:
            block.append(line)
    image = counters(block)
    assert image['Pss'] > 0
    return dict(data, image=image, functions=int(fields[0]), decoded=int(fields[1]),
                instructions=int(fields[2]), cpu_ms=float(fields[3]), fds=len(list((base/'fd').iterdir())))


def run(stream, mode, count, rounds, reverse):
    st = os.fstat(stream.fileno())
    with contextlib.ExitStack() as stack:
        procs = []
        for _ in range(count):
            p = stack.enter_context(subprocess.Popen([ROOT/'build/memory-resident', str(stream.fileno()), mode, str(rounds)],
                                    pass_fds=(stream.fileno(),), stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True))
            procs.append(p)
        for n in range(rounds):
            # Block until every participant has faulted the image before sampling.
            import select
            for p in procs:
                assert select.select([p.stdout], [], [], 10)[0]
            rows = [sample(p, st) for p in procs]
            yield dict(mode=mode, round=n, processes=rows, pss=sum(x['Pss'] for x in rows))
            for p in procs[::-1] if reverse else procs:
                p.stdin.write('\n')
                p.stdin.flush()
                if n == rounds - 1:
                    assert p.wait(timeout=10) == 0


if __name__ == '__main__':
    with GUEST.open('rb') as stream:
        sha = hashlib.file_digest(stream, 'sha256').hexdigest()
        rows = []
        for count in (1, 2, 5):
            for i in range(12):
                for mode in [('eager', 'borrowed'), ('borrowed', 'eager')][i % 2]:
                    rows.extend(run(stream, mode, count, 1, i % 2))
            for mode in ('eager', 'borrowed'):
                subset = [x for x in rows if len(x['processes']) == count and x['mode'] == mode]
                print(count, mode, statistics.median(x['pss'] for x in subset), statistics.median(x['processes'][0]['cpu_ms'] for x in subset))
        cycles = list(run(stream, 'borrowed', 2, 100, True))
        print('cycles', [x['pss'] for x in cycles[::10]], cycles[-1]['processes'][0])
        assert len({p['fds'] for x in cycles for p in x['processes']}) == 1
        assert os.stat(GUEST) == os.fstat(stream.fileno())
        (HERE/'results/resident.json').write_text(json.dumps(dict(sha256=sha, rows=rows, cycles=cycles))+'\n')
