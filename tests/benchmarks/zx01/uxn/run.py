"""Build and validate equivalent programs before measuring real Uxn and ZX hosts."""
import argparse
import gzip
import hashlib
import io
import json
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess as sp
import tarfile
import tempfile
import urllib.request
import zlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
# Installed for the current account, outside the SDK build directory.
ASSEMBLER = Path.home() / 'bin/uxnasm'
HOST = Path.home() / 'bin/uxncli'
MANIFEST = Path.home() / '.local/share/doc/uxn/tools.json'
REVISION = 'e2ba3392804262c14bab8172f994be23ce2f96aa'
DEPENDENCIES = {
    'uxnasm': ('uxn', REVISION, 'af7980079ff945006290faed244b7e3ce8b20ec81b6959b3482e8b2a912e0d5a', 'archive/uxnasm.c'),
    'uxncli': ('uxncli', '8cfc77a7f9d1bfbb2ed74354a5412c9b7f0e21eb',
               '39ddae69f9dac15878a81f816b930afa058197715449112b2ba1bec5ad513ab2', 'src/uxncli.c'),
}


def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(65536), b''):
            h.update(chunk)
    return h.hexdigest()


def checked(args, **kwargs):
    return sp.check_output(list(map(str, args)), timeout=180, **kwargs)


def reference(rounds):
    x, total = 1, 0
    for i in range(rounds):
        x = (x ^ (x << 7)) & 65535
        x = (x ^ (x >> 9)) & 65535
        x = (x ^ (x << 8)) & 65535
        total = (total + x + i) & 65535
    return f'{x:04x}{total:04x}\n'.encode()


def footprint(path):
    data = path.read_bytes()
    return dict(bytes=len(data), gzip_9=len(gzip.compress(data, 9, mtime=0)), sha256=sha(path))


def tools(prepare):
    binaries = dict(uxnasm=ASSEMBLER, uxncli=HOST)
    if prepare:
        for binary in binaries.values():
            if binary.exists() and not MANIFEST.exists():
                raise ValueError(f'{binary}: not installed by this harness; move it first')
            binary.parent.mkdir(parents=True, exist_ok=True)
        MANIFEST.parent.mkdir(parents=True, exist_ok=True)
        records, licenses = {}, []
        for name, (repo, revision, digest, member) in DEPENDENCIES.items():
            url = f'https://git.sr.ht/~rabbits/{repo}/archive/{revision}.tar.gz'
            data = urllib.request.urlopen(url, timeout=30).read()
            if hashlib.sha256(data).hexdigest() != digest:
                raise ValueError(f'{name}: official archive hash changed')
            with tarfile.open(fileobj=io.BytesIO(data)) as archive:
                prefix = f'{repo}-{revision}/'
                code = archive.extractfile(prefix + member).read()
                license_text = archive.extractfile(prefix + 'LICENSE').read().decode()
            with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as folder:
                source = Path(folder) / (name + '.c')
                source.write_bytes(code)
                flags = ['cc', '-std=c99', '-D_POSIX_C_SOURCE=200809L', '-DNDEBUG', '-Os', '-g0', '-s']
                sp.run([*flags, source, '-o', binaries[name]], check=True, timeout=180)
            records[name] = dict(url=url, revision=revision, archive_sha256=digest,
                                 source_sha256=hashlib.sha256(code).hexdigest(),
                                 source_member=member, flags=flags, binary_sha256=sha(binaries[name]))
            licenses.append(name + '\n' + license_text)
        MANIFEST.with_name('LICENSE.txt').write_text('\n'.join(licenses))
        MANIFEST.write_text(json.dumps(records, indent=2) + '\n')
    records = json.loads(MANIFEST.read_text())
    for name, (_, revision, digest, _) in DEPENDENCIES.items():
        row = records[name]
        if (row['revision'] != revision or row['archive_sha256'] != digest or
                row['binary_sha256'] != sha(binaries[name])):
            raise ValueError(f'{name}: installed primary tool provenance changed')
    return records


def sample(command, expected):
    result = sp.run([str(ROOT / 'build/zx01-uxn-resource'), *map(str, command)],
                    capture_output=True, timeout=180)
    match = re.fullmatch(rb'ZX01_RESOURCE (\d+) (\d+) (\d+)\n', result.stderr)
    if result.returncode or result.stdout != expected or not match:
        raise RuntimeError(f'{command}: exit={result.returncode}, stdout={result.stdout!r}, '
                           f'stderr={result.stderr[-800:]!r}')
    elapsed, rss, cpu = map(int, match.groups())
    return dict(launch_exit_ns=elapsed, peak_kib=rss, cpu_ns=cpu)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--prepare-tools', action='store_true', help='Build hash-pinned official tools; remove source temporaries')
    p.add_argument('--pairs', type=int, default=0, help='Zero validates only; final run requires at least 32')
    p.add_argument('--cpu', type=int, help='Coordinator-reserved CPU, required for timing')
    p.add_argument('--output', type=Path, help='Suite JSON destination; never overwrites an existing result')
    args = p.parse_args()
    if args.pairs and (args.pairs < 32 or args.cpu is None or args.output is None):
        p.error('Timing requires --pairs >=32, --cpu and --output')
    if args.pairs < 0:
        p.error('Pairs must be nonnegative')
    if args.cpu is not None:
        if args.cpu not in os.sched_getaffinity(0):
            p.error('CPU is outside the managed affinity budget')
        os.sched_setaffinity(0, {args.cpu})
    if args.output and args.output.exists():
        p.error('Output already exists; preserve the prior measurement')
    os.chdir(ROOT)
    for key in list(os.environ):
        if key.startswith('ZIRAN_') or key in ('BUILD_DIR', 'MAKEFLAGS'):
            del os.environ[key]
    os.environ.update(ZIRAN_ROOT=str(ROOT), ZIRAN_COMPILER_JOBS='1', LC_ALL='C')
    checked(['cc', '-std=c99', '-O2', HERE / 'resource.c', '-o', 'build/zx01-uxn-resource'])
    report = dict(uxn=tools(args.prepare_tools),
                  sdk=checked(['git', 'rev-parse', 'HEAD'], text=True).strip(),
                  gitlinks=checked(['git', 'submodule', 'status', 'src/compiler', 'zx-runtime',
                                    'spec/zx-spec'], text=True),
                  platform=platform.platform(), cpu=args.cpu, pairs=args.pairs,
                  zlib=zlib.ZLIB_RUNTIME_VERSION,
                  cc=checked(['cc', '--version'], text=True).splitlines()[0],
                  sources={item.name: sha(item) for item in HERE.iterdir()
                           if item.suffix in ('.c', '.tal', '.py')}, cases={})
    commands = {}
    outputs = {}
    for name, rounds in (('startup', 0), ('workload', 60000)):
        cfile = HERE / ('startup.c' if name == 'startup' else 'program.c')
        image = ROOT / 'build' / f'zx01-uxn-{name}.zx'
        rom = image.with_suffix('.rom')
        expected = reference(rounds)
        outputs[name] = expected
        checked(['cc', '-std=c99', '-O2', cfile, '-o', 'build/zx01-uxn-reference'])
        if checked(['build/zx01-uxn-reference']) != expected:
            raise ValueError('Native C disagrees with independent reference')
        checked(['build/ziran-compile', 'encode', cfile, '-o', image])
        checked([ASSEMBLER, name + '.tal', rom], cwd=HERE)
        commands[name] = dict(zx=[ROOT / 'build/zx-core', image],
                              uxn=[HOST, rom])
        for command in commands[name].values():
            if checked(command) != expected:
                raise ValueError(f'{name}: host output differs from {expected!r}')
        report['cases'][name] = dict(stdout=expected.decode(), zx=footprint(image), uxn=footprint(rom))
        print(f'{name}: both outputs validated: {expected.decode().strip()}', flush=True)
    report['runtime_files'] = {name: footprint(binary)
                               for name, binary in [('zx', ROOT / 'build/zx-core'), ('uxn', HOST)]}
    report['samples'] = []
    for pair in range(args.pairs):
        row = {}
        for name, rounds in (('startup', 0), ('workload', 60000)):
            row[name] = {}
            for host in (('zx', 'uxn') if pair % 2 else ('uxn', 'zx')):
                row[name][host] = sample(commands[name][host], outputs[name])
        report['samples'].append(row)
        print(f'{pair + 1}/{args.pairs}', flush=True)
    for name, hosts in commands.items():
        for host, command in hosts.items():
            if sha(command[1]) != report['cases'][name][host]['sha256']:
                raise ValueError(f'{name}/{host}: program changed during measurement')
            if sha(command[0]) != report['runtime_files'][host]['sha256']:
                raise ValueError(f'{host}: runtime changed during measurement')
    if args.pairs:
        report['medians'] = {name: {host: {metric: statistics.median(
            row[name][host][metric] for row in report['samples'])
            for metric in ('launch_exit_ns', 'peak_kib', 'cpu_ns')}
            for host in ('zx', 'uxn')} for name in commands}
        report['paired_execution_increment_ns'] = {host: statistics.median(
            row['workload'][host]['launch_exit_ns'] - row['startup'][host]['launch_exit_ns']
            for row in report['samples']) for host in ('zx', 'uxn')}
    if args.output:
        with args.output.open('x') as stream:
            json.dump(report, stream, indent=2)
            stream.write('\n')


if __name__ == '__main__':
    main()
