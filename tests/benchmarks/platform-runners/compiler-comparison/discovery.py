"""Compare full and repeated provider discovery in the same Linux driver."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import statistics
import tempfile

from compare import HOST, READER, ROOT, command, digest, inputs, timed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('guest', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--rounds', type=int, default=10)
    parser.add_argument('--runner-bindings', action='store_true',
                        help='compare full and indexed builtin scans in the runner')
    parser.add_argument('--startup-only', action='store_true', help='only minimal and stdio builds')
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error('rounds must be positive')
    # Keep the same driver open across atomic SDK rebuilds, as in paired.py.
    with HOST.open('rb') as executable:
        measure(args, Path(f'/proc/{os.getpid()}/fd/{executable.fileno()}'))


def forget(marker, name):
    """Make one part of the file invalid. The next launch writes it again."""
    parts = bytearray(marker.read_bytes())
    at = parts.index(name.encode().ljust(16, b'\0')) + 176
    parts[at] ^= 1
    marker.write_bytes(parts)


def measure(args, host):
    guest = args.guest.resolve()
    binaries = {'host': host, 'runner': ROOT / 'build/ziran-run', 'guest': guest}
    hashes = {key: digest(path) for key, path in binaries.items()}
    data = dict(pinned_host=True, hot_code=os.environ.get('ZIRAN_HOT_CODE'),
                sha256=hashes, cpu=sorted(os.sched_getaffinity(0)), load=os.getloadavg(), cases={})
    data['index'] = 'checked' if args.runner_bindings else 'scan'
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        # Launches of a program in a build folder keep what they find out beside it.
        (work / 'build').mkdir()
        guest = Path(shutil.copy(guest, work / 'build/guest.zx'))
        marker = guest.with_name('guest.zx.code')
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=folder,
                   ZIRAN_COMPILER_PROFILE='0')
        cases = []
        for label, header in [('minimal', ''), ('stdio', '#include <stdio.h>\n')]:
            source = work / f'{label}.c'
            source.write_text(header + 'int main(void) { return 0; }\n')
            cases.append((label, source, b''))
        if not args.startup_only:
            cases.extend(inputs(work))
        dest = work / 'out.zx'
        for label, source, expected in cases:
            native = command('Ziran', source, dest, None)
            native[0] = host
            timed(native, env)
            image = digest(dest)
            cmd = command('Ziran ZX', source, dest, guest)
            cmd[0] = host
            rows = {'full': [], 'repeat': []}
            # Warm the provider libraries and the runner's independent verification.
            # Remove only the selected index in this private directory.
            for i in range(-1, args.rounds):
                order = ('full', 'repeat') if i % 2 == 0 else ('repeat', 'full')
                for mode in (('warm',) if i == -1 else order):
                    if mode == 'full':
                        forget(marker, data['index'])
                    dest.unlink()
                    row, _ = timed(cmd, env)
                    if not marker.is_file() or digest(dest) != image:
                        raise RuntimeError(f'{label} verification or image mismatch')
                    timed([READER, dest], env)
                    if expected is not None and timed([host, 'run', dest], env)[1] != expected:
                        raise RuntimeError(f'{label} execution mismatch')
                    if mode != 'warm':
                        rows[mode].append(row)
            data['cases'][label] = dict(source=digest(source), image=image, results=rows)
            print(label, {k: statistics.median(r['ms'] for r in v) for k, v in rows.items()}, flush=True)
    if hashes != {key: digest(path) for key, path in binaries.items()}:
        raise RuntimeError('binaries changed during the run')
    data['host_at_end'] = digest(HOST)
    data['load_end'] = os.getloadavg()
    with args.output.open('x') as out:
        json.dump(data, out, indent=2)
        out.write('\n')


if __name__ == '__main__':
    main()
