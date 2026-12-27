"""One serial, unscored held-type diagnostic window. See held-app.md before use."""
import argparse
import fcntl
import json
import os
from pathlib import Path
import runpy
import selectors
import signal
import subprocess as sp
import tempfile
import time
import tomllib

HERE = Path(__file__).resolve().parent
fixture = runpy.run_path(str(HERE/'held-diagnostic-test.py'))
D, validate = fixture['D'], fixture['validate']
bench = runpy.run_path(str(HERE/'encode-measure.py'))
ROOT, BIN, APPS, digest, git = (bench[k] for k in ('ROOT', 'BIN', 'APPS', 'digest', 'git'))
HEADER, sha = D['HEADER'], D['sha']
REPO = ROOT/'src/compiler'
RECEIPT = HERE/'held-diagnostic-results.json'
REVIEW = json.loads(RECEIPT.read_text())
CACHE = Path(os.environ.get('XDG_CACHE_HOME') or Path.home()/'.cache')
PROJECT = Path('ziran/projects')/sha(os.fsencode(ROOT))
LIMIT = 192 * 1024
CASES = ('breeze', 'practice')


class Rejected(ValueError):
    pass


def check(ok, reason):
    if not ok:
        raise Rejected(reason)


def tools():
    names = ['held-app.py', 'held-app-test.py', 'encode-measure.py', RECEIPT.name]
    for name, expected in REVIEW['inputs'].items():
        if name.startswith('held-diagnostic'):
            check(digest(HERE/name) == expected, 'diagnostic tool changed')
            names.append(name)
    return {name: digest(HERE/name) for name in names}


def compiler(metered):
    cache = CACHE/PROJECT
    manifest = cache/'compiler/compiler.json'
    meta = json.loads(manifest.read_text())
    product = {p.name: digest(p) for p in (BIN, manifest, cache/'compiler/compiler.a')}
    check(product['compiler.a'] == meta['digest'], 'archive digest')
    expected = REVIEW['inputs']
    if metered:
        check(all(v != expected[k] for k, v in product.items()), 'missing diagnostic rebuild')
    else:
        check(all(v == expected[k] for k, v in product.items()), 'production identity changed')
    header = REVIEW['patched'] if metered else D['PREIMAGE']
    check(digest(HEADER) == header, 'unexpected header')
    files = {}

    def record(path):
        path = Path(os.path.abspath(ROOT/path))
        key = os.path.relpath(path, ROOT) if ROOT in path.parents else str(path)
        if key not in files:
            files[key] = digest(path)
        return files[key]

    stale = set()
    for unit in meta['units'].values():
        for path, value in unit.items():
            if record(path) != value:
                stale.add(os.path.normpath(path))
    key = str(HEADER.relative_to(ROOT))
    check(meta['units']['src/compiler/semantics/checking/check.c'][key] == header, 'checker identity')
    del files[key]
    record(Path(meta['config'][1]))
    for flag in meta['config'][0]:
        if flag.startswith('-DZIRAN_COMPILER_INPUTS='):
            for pattern in flag.split('=', 1)[1].strip('"').split():
                for path in ROOT.glob(pattern):
                    if path != HEADER:
                        record(path)
    frontend = cache/'frontends'/sha(os.fsencode(BIN.parent))[:16]
    for name in ('java', 'c99', 'lua', 'python', 'typescript'):
        archive = BIN.parent/f'libziran-{name}.a'
        check(record(archive) == expected[archive.name], 'frontend archive changed')
        dep = frontend/f'{name}-headers.d'
        record(dep)
        for line in dep.read_text().replace('\\\n', ' ').splitlines():
            if line.strip():
                for path in line.split(':', 1)[1].split():
                    record(path)
    check(not stale, 'stale archive dependencies ' + ', '.join(sorted(stale)))
    return dict(product=product, header=header, inputs=files, revision=git(REPO, 'rev-parse', 'HEAD'),
                config=sha(json.dumps(meta['config']).encode()), tools=tools(), patch=REVIEW['patch'])


def sources(app):
    lock = json.loads((app/'ziran.lock').read_text())
    local = app/'ziran.local.toml'
    links = tomllib.loads(local.read_text())['links'] if local.exists() else {}
    check(set(lock['dependencies']) <= set(lock['sources']), 'unresolved dependency')
    files = {app/'app.tsx', app/'ziran.toml', app/'ziran.lock'}
    if local.exists():
        files.add(local)
    repos = {app}
    for name, relative in list(lock['sources'].items()) + list(links.items()):
        repo = (app/relative).resolve()
        check((ROOT/'modules' in repo.parents or repo.parent == ROOT.parents[1]/'waozi') and
              (repo/'.git').exists(), 'unknown module root')
        repos.add(repo)
        package = lock['packages'].get(name, {})
        for group in ('files', 'assets_files'):
            for item in package.get(group, {}):
                path = repo/item
                check(repo in path.resolve().parents, 'external package path')
                files.add(path)
    extensions = {'.c', '.h', '.inc', '.def', '.ts', '.tsx', '.js', '.jsx', '.mjs', '.css',
                  '.toml', '.lock', '.list', '.mk', '.json', '.lua', '.py', '.java', '.dts'}
    for repo in repos:
        names = git(repo, 'ls-files', '-z', '--cached', '--others', '--exclude-standard', '--', '.')
        for name in names.split('\0'):
            path = repo/name
            if path.suffix in extensions and path.is_file():
                files.add(path)
    return {os.path.relpath(p, ROOT): digest(p) if p.is_file() else None for p in sorted(files)}


def references():
    return {str(p.relative_to(CACHE)): digest(p) for p in
            sorted((CACHE/PROJECT/'dependencies').glob('*/zx-reference-*.inc'))}


def publish(path, data):
    # Link a complete file into place. A duplicate reservation can never replace evidence.
    with tempfile.NamedTemporaryFile(dir=path.parent, mode='w') as stream:
        json.dump(data, stream, separators=(',', ':'), allow_nan=False)
        stream.write('\n')
        stream.flush()
        os.fsync(stream.fileno())
        os.link(stream.name, path)
        directory_fd = os.open(path.parent, os.O_DIRECTORY)
        try:
            os.fsync(directory_fd)
        finally:
            os.close(directory_fd)


def categories(log):
    # Only fixed labels may enter a receipt. Diagnostics can include source snippets.
    data = log.lower()
    labels = ('permission denied', 'no such file', 'not found', 'cannot resolve',
              'missing', 'no space left', 'out of memory', 'cannot allocate',
              'invalid image', 'invalid zx', 'checksum', 'mismatch', 'syntax error',
              'type error', 'not assignable', 'unsupported', 'undefined reference',
              'fatal error', 'assertion', 'internal error', 'segmentation fault',
              'held_round', 'held_done')
    found = [label for label in labels if label.encode() in data]
    return found or ['unclassified' if data else 'empty']


def command(args, cwd, env, metrics, timeout=180):
    start = time.monotonic()
    log = bytearray()
    pid = 0
    with sp.Popen(args, cwd=cwd, env=env, stdin=sp.DEVNULL, stdout=sp.DEVNULL,
                  stderr=sp.PIPE, start_new_session=True) as proc, selectors.DefaultSelector() as poll:
        poll.register(proc.stderr, selectors.EVENT_READ)
        try:
            while True:
                left = timeout - (time.monotonic() - start)
                check(left > 0 and poll.select(left), 'command timeout')
                chunk = os.read(proc.stderr.fileno(), 8192)
                if not chunk:
                    break
                log.extend(chunk)
                check(len(log) <= LIMIT, 'stderr limit')
            while True:
                pid, status, usage = os.wait4(proc.pid, os.WNOHANG)
                if pid:
                    break
                check(time.monotonic()-start < timeout, 'command timeout')
                time.sleep(.005)
        finally:
            if not pid:
                try:
                    os.killpg(proc.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                _, status, usage = os.wait4(proc.pid, 0)
            proc.returncode = os.waitstatus_to_exitcode(status)
            if proc.returncode or len(log) > LIMIT or not pid:
                metrics['stderr_categories'] = categories(log)
                metrics['overflow'] = len(log) > LIMIT
            metrics.update(exit=proc.returncode, diagnostic_cpu_s=usage.ru_utime + usage.ru_stime,
                           diagnostic_rss_kib=usage.ru_maxrss, stderr_bytes=len(log), stderr_sha256=sha(log))
        check(proc.returncode == 0, 'command failed')
    return log


def parse(log, metered):
    if not metered:
        check(not log, 'unexpected control stderr')
        return {}
    try:
        rounds, totals = validate(log.decode('ascii'))
    except (ValueError, KeyError, TypeError, IndexError) as exc:
        raise Rejected('invalid held diagnostic') from exc
    check(rounds, 'no held rounds')
    for r in rounds:
        check(set(r) == {'round', 'changed', 'cpu_ns', 'kinds', 'meter_bytes', 'block_bytes',
                         'result_bytes', 'rows'} and r['kinds'] == 48 and r['meter_bytes'] == 5032,
              'unexpected meter schema')
        check(all(type(v) is int and v >= 0 for k, v in r.items() if k != 'rows') and
              all(type(row[0]) is int for row in r['rows']), 'noninteger meter data')
    replay = [row for r in rounds[1:] for row in r['rows']]
    return dict(rounds=rounds, totals=totals, replay_actions=sum(row[2] for row in replay),
                replay_dormant=sum(row[2]-row[3] for row in replay),
                diagnostic_replay_cpu_ns=sum(r['cpu_ns'] for r in rounds[1:]))


def capture(app, work, row, metered, refs):
    env = dict(PATH=os.environ['PATH'], HOME=os.environ['HOME'], LC_ALL='C', TMPDIR=str(work),
               ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(BIN.parent), XDG_CACHE_HOME=str(work/'cache'),
               ZIRAN_C99_CACHE='0', ZIRAN_COMPILER_PROFILE='0', MAKEFLAGS='-j1',
               ZIRAN_BUILD_JOBS='1', OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1')
    command([BIN, 'install'], app, env, row.setdefault('install', {}))
    check(sources(app) == row['sources'], 'install changed app inputs')
    for relative, expected in refs.items():
        source = CACHE/relative
        check(digest(source) == expected, 'reference changed')
        dest = work/'cache'/relative
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.symlink_to(source)
    image = work/'out.zx'
    log = command([BIN, 'build', app/'app.tsx', '--target', 'zx', '-o', image],
                  app, env, row.setdefault('build', {}))
    row['image'] = dict(bytes=image.stat().st_size, sha256=digest(image))
    command([BIN, 'inspect', image], ROOT, env, row.setdefault('inspect', {}), 60)
    check(image.stat().st_size > 0 and digest(image) == row['image']['sha256'], 'image changed')
    row.update(parse(log, metered))


def read(folder, name):
    obj = json.loads((folder/f'{name}.json').read_text())
    check(obj['valid'] and obj['phase'] == name, 'invalid prior phase')
    return obj


def reviewed_patch():
    text, patch = D['instrument']()
    check(sha(text.encode()) == REVIEW['patched'] and sha(patch.encode()) == REVIEW['patch'],
          'unreviewed patch')
    return patch


def match_build(before, after):
    for key in ('inputs', 'revision', 'config', 'tools', 'patch'):
        check(before[key] == after[key], 'compiler drift in ' + key)


def compare(row, original):
    for key in ('sources', 'references', 'image'):
        check(row[key] == original[key], 'app drift in ' + key)


def arm(folder, report, metered):
    phase = report['phase']
    original = None
    if metered:
        check(not (folder/'restore.start.json').exists(), 'restore already started')
        read(folder, 'apply')
        original = read(folder, 'control')
    else:
        report['diff'] = reviewed_patch()
    baseline = report['compiler'] = compiler(metered)
    if original:
        match_build(original['compiler'], baseline)
    for case in CASES:
        app = APPS[case]
        row = report[case] = {'sources': sources(app), 'references': references()}
        if original:
            for key in ('sources', 'references'):
                check(row[key] == original[case][key], 'changed ' + key)
        check(compiler(metered) == baseline, 'compiler changed before app')
        publish(folder/f'{phase}-{case}.start.json', dict(case=case, phase=phase, time_ns=time.time_ns()))
        try:
            with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
                capture(app, Path(tmp), row, metered, row['references'])
        finally:
            after = sources(app)
            if after != row['sources']:
                row['changed'] = {k: after.get(k) for k in after.keys() | row['sources'].keys()
                                  if after.get(k) != row['sources'].get(k)}
            row['stable'] = (after == row['sources'] and references() == row['references'] and
                             compiler(metered) == baseline)
        check(row['stable'], 'input changed during capture')
        if original:
            compare(row, original[case])
        publish(folder/f'{phase}-{case}.ok.json', {k: v for k, v in row.items() if k != 'sources'})


def header_step(folder, report, reverse):
    control = read(folder, 'control')
    patch = control['diff']
    check(sha(patch.encode()) == REVIEW['patch'], 'patch identity')
    if reverse:
        # Recovery must still be possible after failed builds or an invalid metered arm.
        applied = read(folder, 'apply')
        check(applied['header'] == digest(HEADER) == REVIEW['patched'], 'refuse changed header')
    else:
        check(patch == reviewed_patch() and compiler(False) == control['compiler'], 'preimage changed')
        for case in CASES:
            check(sources(APPS[case]) == control[case]['sources'] and
                  references() == control[case]['references'], 'app changed before patch')
    args = ['git', 'apply', *(['--reverse'] if reverse else []), '-']
    sp.run([*args[:2], '--check', *args[2:]], cwd=REPO, input=patch.encode(), check=True)
    check(digest(HEADER) == (REVIEW['patched'] if reverse else D['PREIMAGE']), 'header drift')
    sp.run(args, cwd=REPO, input=patch.encode(), check=True)
    report['header'] = digest(HEADER)
    check(report['header'] == (D['PREIMAGE'] if reverse else REVIEW['patched']), 'unexpected result')


def execute(folder, phase):
    folder.mkdir(exist_ok=True)
    fd = os.open(folder, os.O_DIRECTORY)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        destination = folder/f'{phase}.json'
        check(not destination.exists(), 'phase already recorded')
        if phase == 'control':
            check(not any(folder.iterdir()), 'require empty journal')
        report = dict(phase=phase, valid=False, unscored=True, time_ns=time.time_ns())
        publish(folder/f'{phase}.start.json', report)
        try:
            if phase in ('control', 'metered'):
                arm(folder, report, phase == 'metered')
            elif phase in ('apply', 'restore'):
                header_step(folder, report, phase == 'restore')
            elif phase == 'verify':
                read(folder, 'restore')
                report['compiler'] = compiler(False)
                check(report['compiler'] == read(folder, 'control')['compiler'], 'restoration mismatch')
            else:
                raise ValueError('unknown phase')
            report['valid'] = True
        except BaseException as exc:
            report['error'] = type(exc).__name__
            if isinstance(exc, Rejected):
                report['reason'] = str(exc)[:256]
            raise
        finally:
            publish(destination, report)
    finally:
        os.close(fd)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('phase', choices=['preflight', 'control', 'apply', 'metered', 'restore', 'verify'])
    parser.add_argument('journal', nargs='?', type=Path)
    args = parser.parse_args()
    if args.phase == 'preflight':
        reviewed_patch()
        print('Source counts', {k: len(sources(APPS[k])) for k in CASES}, flush=True)
        print('Production', compiler(False)['product'])
        return
    if not args.journal or args.journal.resolve().parent != HERE or args.journal.is_symlink():
        parser.error('use a dedicated journal directory directly under this benchmark')
    execute(args.journal.resolve(), args.phase)


if __name__ == '__main__':
    main()
