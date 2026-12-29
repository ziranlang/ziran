"""Paired Linux launch-to-exit measurements using the comparison suite's workloads."""
import argparse
import importlib.util
import json
import os
import platform
import re
import shlex
import statistics
import tempfile
from datetime import datetime, timezone
from pathlib import Path

from run import BUILD, CASES, HERE, INPUT, ROOT, ROUNDS, completed, oracle, run, sha


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pairs', type=int, default=64)
    parser.add_argument('--cpu', type=int, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists() or args.pairs < 32 or args.pairs % 2:
        parser.error('Use a new output and an even number of pairs >= 32')
    os.sched_setaffinity(0, {args.cpu})
    os.environ.update(LC_ALL='C', ZIRAN_ROOT=str(ROOT), ZIRAN_COMPILER_JOBS='1')
    spec = importlib.util.spec_from_file_location('uxn', HERE.parent / 'uxn/run.py')
    uxn = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(uxn)
    core, compiler = BUILD / 'zx-core', BUILD / 'ziran-compile'
    binaries = {p.name: sha(p) for p in (core, compiler)}
    report = dict(cpu=args.cpu, pairs=args.pairs, system=platform.platform(),
                  model=next(s.split(':')[1].strip() for s in Path('/proc/cpuinfo').read_text().splitlines()
                             if s.startswith('model name')),
                  method='Linux fork through wait4, alternating first runtime per pair, workload only, nanoseconds. Every exit and stdout checked against Python and native C.',
                  sdk_sha256=binaries, luajit=run(['pkg-config', '--modversion', 'luajit']).decode().strip(),
                  host='comparison/luajit-host.c embedding the installed LuaJIT library', cases={})
    with tempfile.TemporaryDirectory(dir=BUILD, prefix='zx01-pair-') as directory:
        tmp = Path(directory)
        host, launcher = tmp / 'luajit-host', tmp / 'resource'
        flags = shlex.split(run(['pkg-config', '--cflags', '--libs', 'luajit']).decode())
        run(['cc', '-std=c99', '-O2', HERE / 'luajit-host.c', *flags, '-o', host])
        run(['cc', '-std=c99', '-O2', HERE.parent / 'uxn/resource.c', '-o', launcher])
        report.update(host_sha256=sha(host), launcher_sha256=sha(launcher), flags=flags)
        cases = []
        for k, name in enumerate(CASES):
            scalar = name == 'uxn16'
            n = 60000 if scalar else ROUNDS
            expected = uxn.reference(n) if scalar else oracle(k, n)
            data = INPUT if name == 'io' else b''
            c, z, l = (tmp / (name + suffix) for suffix in ('.c', '.zx', '.lua'))
            template = uxn.HERE / 'program.c' if scalar else HERE / ('hello.c' if k == 0 else 'workload.c')
            c.write_text(template.read_text().replace('BENCH_CASE 0', f'BENCH_CASE {k}').replace(
                'BENCH_ROUNDS 20000', f'BENCH_ROUNDS {n}'))
            lua = 'io.write("Hello, world!\\n")\n' if k == 0 else (HERE / ('xorshift.lua' if scalar else 'workload.lua')).read_text()
            l.write_text(lua.replace('tonumber(arg[1]), tonumber(arg[2])', f'{k}, {n}').replace('tonumber(arg[2])', str(n)))
            run([compiler, 'encode', c, '-o', z])
            run(['cc', '-std=c99', '-O2', c, '-o', tmp / name])
            commands = {'ZX01': [core, z], 'LuaJIT': [host, l, k, n]}
            for cmd in ([tmp / name], *commands.values()):
                if run(cmd, data) != expected:
                    raise ValueError((name, cmd))
            samples = {key: [] for key in commands}
            report['cases'][name] = dict(stdout=expected.decode(), zx_sha256=sha(z), lua_sha256=sha(l), samples_ns=samples)
            cases.append((name, commands, data, expected, samples))
        report.update(start=datetime.now(timezone.utc).isoformat(), load_start=os.getloadavg())
        for pair in range(args.pairs):
            for name, commands, data, expected, samples in cases:
                for key in (reversed(commands) if pair % 2 else commands):
                    proc = completed([launcher, *commands[key]], data)
                    match = re.fullmatch(rb'ZX01_RESOURCE (\d+) (\d+) (\d+)\n', proc.stderr)
                    if proc.returncode or proc.stdout != expected or not match:
                        raise ValueError((name, key, pair, proc))
                    samples[key].append(int(match[1]))
        report.update(end=datetime.now(timezone.utc).isoformat(), load_end=os.getloadavg())
        if binaries != {p.name: sha(p) for p in (core, compiler)}:
            raise ValueError('SDK binaries changed during measurement')
    for name, case in report['cases'].items():
        case['median_ms'] = {key: statistics.median(values) / 1e6 for key, values in case['samples_ns'].items()}
        print(name, case['median_ms'])
    with args.output.open('x') as out:
        json.dump(report, out, indent=2)
        out.write('\n')


if __name__ == '__main__':
    main()
