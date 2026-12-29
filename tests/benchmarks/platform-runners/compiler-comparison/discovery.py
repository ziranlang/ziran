"""Compare full and repeated provider discovery in the same Linux driver."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import statistics
import tempfile

from compare import HOST, READER, ROOT, command, digest, inputs, timed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('guest', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--rounds', type=int, default=10)
    parser.add_argument('--startup-only', action='store_true', help='only minimal and stdio builds')
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error('rounds must be positive')
    guest = args.guest.resolve()
    binaries = {'host': HOST, 'runner': ROOT / 'build/ziran-run', 'guest': guest}
    hashes = {key: digest(path) for key, path in binaries.items()}
    data = dict(sha256=hashes, cpu=sorted(os.sched_getaffinity(0)), load=os.getloadavg(), cases={})
    key = hashlib.sha256(('ziran-provider-scan-1:' + hashes['guest']).encode()).hexdigest()
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        apps = work / 'apps'
        apps.mkdir()
        marker = apps / 'verified' / key
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=folder,
                   ZIRAN_APPS_ROOT=str(apps), ZIRAN_COMPILER_PROFILE='0')
        cases = []
        for label, header in [('minimal', ''), ('stdio', '#include <stdio.h>\n')]:
            source = work / f'{label}.c'
            source.write_text(header + 'int main(void) { return 0; }\n')
            cases.append((label, source, b''))
        if not args.startup_only:
            cases.extend(inputs(work))
        dest = work / 'out.zx'
        for label, source, expected in cases:
            timed(command('Ziran', source, dest, None), env)
            image = digest(dest)
            cmd = command('Ziran ZX', source, dest, guest)
            rows = {'full': [], 'repeat': []}
            # Warm the provider libraries and the runner's independent verification.
            # Only the driver's own marker in this private directory is removed.
            for i in range(-1, args.rounds):
                order = ('full', 'repeat') if i % 2 == 0 else ('repeat', 'full')
                for mode in (('warm',) if i == -1 else order):
                    if mode == 'full':
                        marker.unlink()
                    dest.unlink()
                    row, _ = timed(cmd, env)
                    if not marker.is_file() or digest(dest) != image:
                        raise RuntimeError(f'{label} verification or image mismatch')
                    timed([READER, dest], env)
                    if expected is not None and timed([HOST, 'run', dest], env)[1] != expected:
                        raise RuntimeError(f'{label} execution mismatch')
                    if mode != 'warm':
                        rows[mode].append(row)
            data['cases'][label] = dict(source=digest(source), image=image, results=rows)
            print(label, {k: statistics.median(r['ms'] for r in v) for k, v in rows.items()}, flush=True)
    if hashes != {key: digest(path) for key, path in binaries.items()}:
        raise RuntimeError('binaries changed during the run')
    data['load_end'] = os.getloadavg()
    with args.output.open('x') as out:
        json.dump(data, out, indent=2)
        out.write('\n')


if __name__ == '__main__':
    main()
