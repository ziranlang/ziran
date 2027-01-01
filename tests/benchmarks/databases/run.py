"""Time the C interfaces of the databases in a native program and in a .zx app.

    python3 -B tests/benchmarks/databases/run.py [--pairs 5] [--output results.json] [database...]
    python3 -B tests/benchmarks/databases/run.py --pack folder      build the programs and stop
    python3 -B tests/benchmarks/databases/run.py --packed folder    measure them, also on another computer

Both programs have the same source, use the same database library and take turns. Each test adds up
everything it reads, and a different sum stops the run. For MySQL and MariaDB the native program uses
MySQL's own client library and the app uses Ziran's client. The servers are private ones on this computer.
"""
import argparse
from contextlib import contextmanager, nullcontext
import importlib.util
import json
import os
from pathlib import Path
import platform
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
MODULES = ROOT / 'modules'
CLIENTS = {'SQLite': MODULES / 'sqlite/build/linux', 'PostgreSQL': MODULES / 'libpq/build/linux',
           'DuckDB': MODULES / 'duckdb/build/linux', 'MySQL': MODULES / 'mysql/build/mysql'}
LINKS = {'sqlite': 'sqlite3', 'postgresql': 'pq', 'duckdb': 'duckdb', 'mysql': 'mysqlclient'}


@contextmanager
def started(path, prefix=''):
    """Run the private server of a module's tests."""
    sys.path.insert(0, str(path.parent))
    spec = importlib.util.spec_from_file_location(prefix + path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    sys.path.pop(0)
    with module.server() as settings:
        yield settings


DATABASES = {
    'SQLite': ('sqlite', CLIENTS['SQLite'], nullcontext),
    'PostgreSQL': ('postgresql', CLIENTS['PostgreSQL'], lambda: started(MODULES / 'libpq/tests/server.py', 'pg_')),
    'MySQL': ('mysql', CLIENTS['MySQL'], lambda: started(MODULES / 'mysql/tests/server.py', 'my_')),
    'MariaDB': ('mysql', CLIENTS['MySQL'], lambda: started(MODULES / 'mysql/tests/mariadb.py', 'ma_')),
    'DuckDB': ('duckdb', CLIENTS['DuckDB'], nullcontext),
}


def paths(env, name, folders):
    return dict(env, **{name: os.pathsep.join([*map(str, folders), *filter(None, [env.get(name)])])})


def environment(home):
    """Let both programs find the library of the database. Nothing here can reach a display."""
    env = {name: value for name, value in os.environ.items() if name not in ('DISPLAY', 'WAYLAND_DISPLAY')}
    env = paths(env, 'PKG_CONFIG_PATH', [home / 'lib/pkgconfig'])
    return dict(paths(env, 'LD_LIBRARY_PATH', [home / 'lib']), ZIRAN_ROOT=str(ROOT), SQLITE_HOME=str(CLIENTS['SQLite']))


def build(name, home, work):
    source, image, env = HERE / (name + '.c'), work / 'app.zx', environment(home)
    subprocess.run(['cc', '-O2', '-std=gnu99', source, f'-I{home}/include', f'-L{home}/lib', '-l' + LINKS[name],
                    '-o', work / 'native'], check=True, timeout=120)
    for command in (['build', source, '--target', 'zx', '-o', image], ['package', image, '-o', work / 'app', '--no-gpu']):
        subprocess.run([ROOT / 'build/ziran-compile', *command], cwd=ROOT, env=env, check=True,
                       stdout=subprocess.DEVNULL, timeout=180)


def commits():
    """The commits of the SDK and of the modules that the programs use."""
    def head(folder):
        return subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=folder, text=True).strip()
    return {'sdk': head(ROOT), 'zx-runtime': head(ROOT / 'zx-runtime'),
            **{name: head(MODULES / name) for name in ('sql', 'sqlite', 'libpq', 'mysql', 'duckdb')}}


def sample(command, env):
    done = subprocess.run(command, cwd=ROOT, env=env, capture_output=True, text=True, timeout=300)
    if done.returncode:
        raise SystemExit(f'{command[-1]} failed: {done.stderr[-2000:]}')
    rows = [line.split('\t') for line in done.stdout.splitlines()]
    return {name: (int(steps), total, int(time)) for name, steps, total, time in rows}


def measure(database, pairs, work):
    name, home, server = DATABASES[database]
    commands = {'native': [work / name / 'native'],
                'ziran': [work / name / 'app/ziran-run', '--config', work / name / 'app/launch.json']}
    runs = {side: [] for side in commands}
    with server() as settings:
        env = dict(environment(home), **(settings or {}))
        for turn in range(pairs + 1):
            for side in sorted(commands, reverse=turn % 2):
                rows = sample(commands[side], env)
                if turn:
                    runs[side].append(rows)
                expected = (runs['native'] or [rows])[0]
                if {key: row[:2] for key, row in rows.items()} != {key: row[:2] for key, row in expected.items()}:
                    raise SystemExit(f'{database}: the app and the native program read different data')
    return {test: dict(steps=steps, native_us=[run[test][2] for run in runs['native']],
                       ziran_us=[run[test][2] for run in runs['ziran']])
            for test, (steps, _, _) in runs['native'][0].items()}


def show(database, tests):
    print(f'\n{database:28}{"native ms":>11}{"Ziran ms":>11}{"ratio":>8}')
    for name, row in tests.items():
        native, ziran = median(row['native_us']), median(row['ziran_us'])
        print(f'{name:28}{native / 1000:11.1f}{ziran / 1000:11.1f}{ziran / native:8.2f}')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('databases', nargs='*', metavar='database', help=', '.join(DATABASES))
    parser.add_argument('--pairs', type=int, default=5)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--pack', type=Path, metavar='folder')
    parser.add_argument('--packed', type=Path, metavar='folder')
    options = parser.parse_args()
    if unknown := set(options.databases) - set(DATABASES):
        parser.error(f'unknown database {", ".join(sorted(unknown))}')
    names, results = options.databases or list(DATABASES), {}
    with TemporaryDirectory(prefix='zx-databases-') as temporary:
        work = (options.packed or options.pack or Path(temporary)).resolve()
        if not options.packed:
            for name, home in {DATABASES[database][:2] for database in names}:
                (work / name).mkdir(parents=True)
                build(name, home, work / name)
            (work / 'commits.json').write_text(json.dumps(commits(), indent=1) + '\n')
        if options.pack:
            return
        for database in names:
            results[database] = measure(database, options.pairs, work)
            show(database, results[database])
        if options.output:
            cpu = next(line.partition(':')[2].strip() for line in Path('/proc/cpuinfo').read_text().splitlines()
                       if line.startswith('model name'))
            options.output.write_text(json.dumps(dict(
                measured=time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime()), commits=json.loads((work / 'commits.json').read_text()),
                machine=dict(cpu=cpu, system=platform.platform(), load=os.getloadavg()),
                pairs=options.pairs, databases=results), indent=1) + '\n')


if __name__ == '__main__':
    main()
