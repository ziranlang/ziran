"""Compare two Linux ZX runners using one portable compiler and fixed host providers.

Run from the SDK root. Prepare WORK with compare.bootstrap and use the same
XDG_CACHE_HOME=WORK for a build through ziran-compile run WORK/compiler.zx
so the time, process and host libraries are compiled before the first pair.
Pin the process with taskset and supply both runner executables, for example
runner_pairs.py WORK BASE TRIAL --rounds 8 --output results.json.
"""
import argparse
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

from compare import HOST, READER, ROOT, call_chain, command, digest, timed


def libraries(work):
    exports = {p: subprocess.check_output(['nm', '-D', p], text=True).splitlines()
               for p in (work / 'ziran/native').glob('*.so')}
    result = []
    for name, entry in [('time', 'zx_time_register'), ('process', 'zx_process_prepare'),
                        ('host', 'zx_host_register')]:
        paths = [p for p, lines in exports.items() if any(
            line.endswith(' T ' + entry) for line in lines)]
        if len(paths) != 1:
            raise RuntimeError(f'Expected one {name} provider, got {paths}')
        result.append(dict(name=name, entry=entry, path=str(paths[0]), stringService=False))
    return result


def run(exe, image, args, env, libs, expected=b''):
    with image.open('rb') as guest, os.fdopen(os.memfd_create('launch'), 'w+') as fd, \
            tempfile.TemporaryFile(dir=image.parent) as output:
        json.dump(dict(root=str(ROOT), libraries=libs, imageFd=guest.fileno()), fd)
        fd.seek(0)
        launch = dict(env, ZIRAN_RUN_CONFIG_FD=str(fd.fileno()))
        start = time.monotonic_ns()
        proc = subprocess.Popen([image, *args], stdout=output, executable=exe,
                                env=launch, cwd=ROOT, pass_fds=(fd.fileno(), guest.fileno()))
        _, status, usage = os.wait4(proc.pid, 0)
        elapsed = time.monotonic_ns() - start
        proc.returncode = os.waitstatus_to_exitcode(status)
        output.seek(0)
        if proc.returncode or output.read(len(expected) + 1) != expected:
            raise RuntimeError(f'{exe} failed or produced unexpected output for {image}')
        return [round(elapsed / 1e6, 3), round((usage.ru_utime + usage.ru_stime) * 1000, 3)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('work', type=Path, help='Directory with compiler.zx and its warmed XDG cache')
    parser.add_argument('base', type=Path)
    parser.add_argument('trial', type=Path)
    parser.add_argument('--rounds', type=int, default=10)
    parser.add_argument('--sizes', type=int, nargs='+', default=[2048, 8192])
    parser.add_argument('--output', type=Path, required=True)
    opts = parser.parse_args()
    if opts.rounds < 1 or min(opts.sizes) < 1 or len(set(opts.sizes)) != len(opts.sizes):
        parser.error('provide positive rounds and distinct positive sizes')
    if opts.output.exists():
        parser.error('choose a new output file')
    work = opts.work.resolve()
    image = work / 'compiler.zx'
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(work), TMPDIR=str(work),
               ZIRAN_COMPILER_PROFILE='0', ZIRAN_HOT_CODE='0')
    libs = libraries(work)
    tools = dict(base=opts.base.resolve(), trial=opts.trial.resolve())
    files = dict(**tools, guest=image, host=HOST, reader=READER)
    files.update({('host_provider' if lib['name'] == 'host' else lib['name']): Path(lib['path'])
                  for lib in libs})
    hashes = {name: digest(path) for name, path in files.items()}
    report = dict(hashes=hashes, cpu=sorted(os.sched_getaffinity(0)),
                  method='Alternating pairs, elapsed and process CPU milliseconds. Hot code disabled. '
                         'Each fresh output matched native Ziran, passed the reader and ran correctly.')
    with tempfile.TemporaryDirectory(dir=work) as folder:
        dest = Path(folder) / 'out.zx'
        for count in opts.sizes:
            src, expect = call_chain(Path(folder) / f'calls{count}.c', count)
            dest.unlink(missing_ok=True)
            timed(command('Ziran', src, dest, None), env)
            ref = digest(dest)
            args = command('Ziran ZX', src, dest, image)[4:]
            rows = []
            for i in range(opts.rounds):
                row = {}
                for key in (reversed(tools) if i % 2 else tools):
                    dest.unlink()
                    row[key] = run(tools[key], image, args, env, libs)
                    if digest(dest) != ref:
                        raise RuntimeError(f'{key} output differs from native Ziran')
                    timed([READER, dest], env)
                    run(tools[key], dest, [], env, libs, expect)
                rows.append(row)
            med = {k: [round(median(r[k][j] for r in rows), 4) for j in range(2)] for k in tools}
            report[count] = dict(rows=rows, output=ref, source=digest(src), median_ms=med)
            print(count, med, flush=True)
    for name, path in files.items():
        if digest(path) != hashes[name]:
            raise RuntimeError(f'{name} changed during benchmark')
    with opts.output.open('x') as output:
        output.write(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
