"""One-use libGDX evidence. No stage is replayed into a published measurement."""
from contextlib import contextmanager
from contextvars import ContextVar
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import NamedTemporaryFile


active = ContextVar('libgdx_verification', default=None)
# These clients are headless. The optional DOM provider is not loaded.
SDK_TOOLS = ('ziran-compile', 'ziran-run', 'zx-modules.so', 'zx-process.so', 'zx-http.so', 'zx-audio.so')


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def key(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(',', ':')).encode()).hexdigest()


def publish(path, value):
    with NamedTemporaryFile('w', dir=path.parent, delete=False) as stream:
        pending = Path(stream.name)
        try:
            json.dump(value, stream, indent=2)
            stream.write('\n')
            stream.close()
            pending.replace(path)
        finally:
            pending.unlink(missing_ok=True)


def compare(label, before, after):
    changed = sorted(p for p in before.keys() | after.keys() if before.get(p) != after.get(p))
    if changed:
        raise RuntimeError(f'{label} changed: {changed}')


def hashes(capture):
    return {item['path']: item['sha256'] for item in capture['inputs']}


def observe(root, authoritative):
    # Independently re-evaluate make's compiler dependencies at staging. The
    # runtime uses staged executables plus the files opened by their providers.
    from site_coverage import compiler_sources
    paths = compiler_sources('java') | set(authoritative)
    return {p: digest(root / p) for p in sorted(paths)}


def revisions(root, paths):
    repos = {root}
    for path in paths:
        directory = (root / path).parent
        while directory != root and directory not in repos:
            if (directory / '.git').exists():
                repos.add(directory)
                break
            directory = directory.parent
    return {str(repo.relative_to(root)): subprocess.check_output(
        ['git', 'rev-parse', 'HEAD'], cwd=repo, text=True).strip() for repo in sorted(repos)}


def stage_tools(build, directory, names=SDK_TOOLS):
    tools = {directory / name: digest(build / name) for name in names}
    for name in names:
        source = build / name
        target = directory / name
        shutil.copy2(source, target)
    verify_tools(tools)
    return tools


def verify_tools(tools):
    for path, expected in tools.items():
        if not path.is_file() or digest(path) != expected:
            raise RuntimeError(f'libGDX tool changed: {path}')


def resolved_inputs(root, paths):
    # Compiler and runtime headers can be symlinks into sibling SDK modules.
    return {str(path.relative_to(root)) for name in paths
            if (path := (root / name).resolve()).is_relative_to(root)}


def trace_reads(trace, root, main, observed, tools=()):
    # -yy reports the resolved fd even for relative paths and child chdir calls.
    reads = set()
    with trace.open(errors='replace') as stream:
        for line in stream:
            match = re.search(r'= \d+<([^>]+)>$', line.rstrip())
            if match and 'O_WRONLY' not in line:
                path = Path(match[1])
                if path.is_relative_to(root) and path.is_file():
                    reads.add(str(path.relative_to(root)))
    return dict(reads=sorted(reads), outside_site=sorted(reads - resolved_inputs(root, main)),
                outside_observation=sorted(reads - resolved_inputs(root, observed) - resolved_inputs(root, tools)))


class Verification:
    def __init__(self, root, directory, evidence, capture, runtime_sources, trace=False):
        self.root, self.directory, self.evidence = root, directory, evidence
        self.capture, self.runtime_sources, self.trace = capture, runtime_sources, trace
        self.env = dict(os.environ, ZIRAN_ROOT=str(root), BUILD_DIR=str(directory))
        self.tools = {}
        self.cache = {}
        self.browser_tools = set()
        self.work = directory / "clients"
        self.work.mkdir()
        self.commands = {}
        self.outputs = {}
        self.index = 0
        self.generated = {}
        self.phase = 'staging'

    def prepare(self, references, targets, jars):
        self.initial = self.capture('libgdx')
        self.main = hashes(self.initial)
        self.live = self.runtime()
        self.additional = {p: h for p, h in self.live.items() if p not in self.main}
        self.main.update(self.additional)
        publish(self.evidence / 'initial.json', dict(capture=self.initial, additional=self.additional))
        self.observed = observe(self.root, self.main)
        self.repos = revisions(self.root, self.main | self.observed)
        self.tools.update({p: digest(p) for p in jars})
        browser = os.getenv('CHROMIUM', '/usr/bin/chromium')
        names = ['java', 'javac', *references]
        if targets:
            names.extend(['node', browser, '/bin/sh', os.getenv('CC', 'cc')])
        for name in names:
            executable = shutil.which(str(name))
            if not executable:
                raise RuntimeError(f'Missing libGDX tool: {name}')
            path = Path(executable).absolute()
            self.commands[str(name)] = path
            self.tools[path] = digest(path)
        if targets:
            # Node loads these modules directly in the browser build and harness.
            # Track the installed tools separately from tracked SDK inputs.
            modules = self.root / 'node_modules'
            for package in ['esbuild', 'playwright-core', '@esbuild']:
                for path in (modules / package).rglob('*'):
                    if path.is_file() and (path.suffix in {'.js', '.mjs', '.json'} or path.name == 'esbuild'):
                        self.browser_tools.add(path)
                        self.tools[path] = digest(path)
            self.browser_tools.add(self.commands[browser])
            self.env['CHROMIUM'] = str(self.commands[browser])
            self.env['CC'] = str(self.commands[os.getenv('CC', 'cc')])
            if self.commands[browser] == Path('/usr/bin/chromium') and Path('/usr/lib/chromium/chromium').exists():
                binary = Path('/usr/lib/chromium/chromium')
                self.tools[binary] = digest(binary)
                self.browser_tools.add(binary)
        build = (self.root / os.getenv('BUILD_DIR', 'build')).resolve()
        command = ['make', '-s', '-j1', 'CLI_RUNNER_PROVIDERS=', f'BUILD_DIR={build}', *(str(build / p) for p in SDK_TOOLS)]
        trace = self.directory / 'staging.log'
        prefix = ['strace', '-f', '-yy', '-e', 'trace=open,openat', '-o', str(trace)] if self.trace else []
        subprocess.run(prefix + command, cwd=self.root, check=True, stderr=subprocess.PIPE, text=True)
        if self.trace:
            publish(self.evidence / 'staging-reads.json', trace_reads(trace, self.root, self.main, self.observed))
        self.tools.update(stage_tools(build, self.directory))
        self.check('staging')
        flags = {k: v for k, v in self.env.items() if k in {
            'CC', 'CFLAGS', 'CPPFLAGS', 'LDFLAGS', 'EMCC', 'EMCC_CFLAGS', 'EM_CONFIG',
            'ZIRAN_WEB_AOT', 'ZIRAN_WEB_STOCK', 'ZIRAN_WEB_WAITS', 'ZIRAN_ZX01_JIT', 'CHROMIUM'}}
        manifest = dict(capture=self.initial, additional=self.additional, observation=self.observed,
                        revisions=self.repos, build=command, flags=flags,
                        tools={str(p): h for p, h in self.tools.items()})
        self.identity = key(manifest)
        publish(self.evidence / 'manifest.json', manifest)

    def check(self, phase):
        verify_tools(self.tools)
        current = self.capture('libgdx')
        compare(phase, hashes(self.initial), hashes(current))
        from coverage_validation import same_standalone_inputs
        if not same_standalone_inputs({'name': 'libgdx'}, self.initial, current):
            raise RuntimeError(f'{phase} changed libGDX input metadata or history')
        compare(phase, self.live, self.runtime())
        # The dependency projection is diagnostic. Never regenerate it with a
        # later compiler and substitute it for the original site capture.
        if phase == 'staging':
            compare(phase, self.observed, {p: digest(self.root / p) for p in self.observed
                                          if (self.root / p).is_file()})
        if phase == 'final':
            compare('generated inputs', self.generated, self.files())

    @contextmanager
    def session(self):
        token = active.set(self)
        try:
            yield self
        except BaseException as error:
            if getattr(error, 'stderr', None):
                print(str(error.stderr)[-4096:], file=sys.stderr)
            publish(self.evidence / 'failure.json', dict(stage=self.phase, error=str(error),
                    stderr=str(getattr(error, 'stderr', '') or '')[-8192:]))
            raise
        finally:
            active.reset(token)

    def record(self, phase, arguments, output, **details):
        self.phase = phase
        inputs = dict(stage=phase, manifest=self.identity, arguments=arguments,
                      generated=self.generated, upstream=self.outputs)
        self.index += 1
        name = f'{self.index:03}-{phase}'
        publish(self.evidence / f'{name}.json', dict(inputs=inputs, key=key(inputs), output=output, **details))
        self.outputs[name] = output

    def check_command(self, phase, tools):
        # Target builds can reopen makefiles and compiler sources after staging.
        if phase in ('build-web', 'build-native'):
            self.check(phase)
        else:
            verify_tools(tools)
            compare(phase, self.live, self.runtime())

    def run(self, command, **options):
        argv = list(map(str, command))
        if argv[0] == str(self.root / 'ziran'):
            if argv[1] == 'run':
                if not argv[2].endswith('.zx'):
                    source = Path(argv[2])
                    image = self.work / (source.name + '.zx')
                    self.run([argv[0], 'build', source, '-o', image], check=True, timeout=1800)
                    argv[2] = str(image)
                argv = [str(self.directory / 'ziran-run'), *argv[2:]]
            else:
                argv[0] = str(self.directory / 'ziran-compile')
                if 'native' in argv:
                    argv = ['/bin/sh', str(self.root / 'tools/native-env'), *argv]
        elif argv[0] in self.commands:
            argv[0] = str(self.commands[argv[0]])
        phase = Path(argv[0]).name
        if '--target' in argv:
            phase = 'build-' + argv[argv.index('--target') + 1]
        elif phase == 'node':
            phase = Path(argv[1]).stem
        self.phase = phase
        tools = {p: h for p, h in self.tools.items() if phase in ('build-web', 'browser', 'portable') or p not in self.browser_tools}
        self.check_command(phase, tools)
        files = self.files()
        compare('generated inputs', self.generated, {p: files.get(p) for p in self.generated})
        self.generated = files
        trace = self.directory / 'reads.log'
        prefix = ['strace', '-f', '-yy', '-e', 'trace=open,openat', '-o', str(trace)] if self.trace else []
        options.setdefault('stderr', subprocess.PIPE)
        result = subprocess.run(prefix + argv, cwd=self.root, env=self.env, text=True,
                                stdout=subprocess.PIPE, **options)
        self.check_command(phase, tools)
        observed = self.observed if phase in ('build-web', 'build-native') else self.live
        details = trace_reads(trace, self.root, self.main, observed, tools) if self.trace else {}
        files = self.files()
        compare('generated inputs', self.generated, {p: files.get(p) for p in self.generated})
        output = key([result.returncode, result.stdout, result.stderr, files])
        self.record(phase, argv, output, **details)
        self.generated = files
        return result

    def fingerprint(self, path):
        # ctime and inode also change on a same-size rewrite or atomic replacement.
        stat = path.stat()
        stamp = (stat.st_dev, stat.st_ino, stat.st_ctime_ns, stat.st_mtime_ns, stat.st_size)
        if path not in self.cache or self.cache[path][0] != stamp:
            self.cache[path] = (stamp, digest(path))
        return self.cache[path][1]

    def runtime(self):
        return {p: self.fingerprint(self.root / p) for p in self.runtime_sources()
                if (self.root / p).is_file()}

    def files(self):
        return {str(p.relative_to(self.work)): self.fingerprint(p) for p in self.work.rglob('*') if p.is_file()}
