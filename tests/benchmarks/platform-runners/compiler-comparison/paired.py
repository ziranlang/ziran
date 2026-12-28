"""Time the current checkout against FTLC and an optional reference compiler."""
import argparse
import json
import os
from pathlib import Path
import statistics
import tempfile

from compare import HOST, READER, ROOT, call_chain, command, digest, inputs, timed


def additional_inputs(work):
    yield 'hello', ROOT / 'tests/benchmarks/zx01/comparison/hello.c', b'Hello, world!\n'
    yield 'metadata', ROOT / 'spec/zx-spec/tests/metadata.c', (
        b'ZX01 canonical metadata: integer boundaries, block prefixes and exact UTF-16 passed\n')
    # All functions are called. Keep the call depth constant as the file grows.
    for count in (512, 2048):
        yield f'calls-{count}', *call_chain(work / f'calls-{count}.c', count)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--all-hosts', action='store_true', help='include TCC, Clang and GCC')
    parser.add_argument('--host', type=Path, default=HOST)
    parser.add_argument('--additional', action='store_true', help='run the additional workloads only')
    parser.add_argument('--reference', type=Path)
    parser.add_argument('--guest', type=Path)
    parser.add_argument('--rounds', type=int, default=30)
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error('rounds must be positive')
    host = args.host.resolve()
    tools = {'Ziran': host, 'FTLC': 'ftlc'}
    if args.all_hosts:
        tools.update(TCC='tcc', Clang='clang', GCC='gcc')
    if args.reference:
        tools['reference'] = args.reference.resolve()
    if args.guest:
        tools['guest'] = host
    files = {key: path for key, path in [('host', host), ('reference', args.reference), ('guest', args.guest)] if path}
    hashes = {key: digest(path) for key, path in files.items()}
    data = dict(sha256=hashes, cpu=sorted(os.sched_getaffinity(0)), load=os.getloadavg(), cases={})
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=folder, ZIRAN_COMPILER_PROFILE='0')
        cases = additional_inputs if args.additional else inputs
        for label, source, expected in cases(work):
            rows = {key: [] for key in tools}
            reference = None
            for i in range(args.rounds):
                order = list(tools)
                start = i % len(order)
                for key in order[start:] + order[:start]:
                    zx = key in ('Ziran', 'reference', 'guest')
                    target = 'Ziran ZX' if key == 'guest' else ('Ziran' if zx else key)
                    dest = work / ('app.zx' if zx else 'app')
                    dest.unlink(missing_ok=True)
                    cmd = command(target, source, dest, args.guest.resolve() if args.guest else None)
                    cmd[0] = tools[key]
                    row, _ = timed(cmd, env)
                    if zx:
                        timed([READER, dest], env)
                        image = digest(dest)
                        if reference is None:
                            reference = image
                        if image != reference:
                            raise RuntimeError(f'{label} image changed with {key}')
                    if expected:
                        _, output = timed([host, 'run', dest] if zx else [dest], env)
                        if output != expected:
                            raise RuntimeError(f'{label} failed with {key}')
                    rows[key].append(row)
            data['cases'][label] = dict(source=digest(source), image=reference, results=rows)
            print(label, {k: statistics.median(r['ms'] for r in v) for k, v in rows.items()}, flush=True)
    if hashes != {key: digest(path) for key, path in files.items()}:
        raise RuntimeError('compiler changed during run')
    data['load_end'] = os.getloadavg()
    with args.output.open('x') as out:
        json.dump(data, out, indent=2)
        out.write('\n')


if __name__ == '__main__':
    main()
