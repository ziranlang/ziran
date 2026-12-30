"""Time the shared WebAssembly objects and check dependency replay on cache hits."""
import os
from pathlib import Path
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter

ROOT = Path(__file__).resolve().parents[3]
CORE = ('value', 'native', 'protect', 'frontend', 'number', 'load', 'resources', 'execute')


def relocated(tmp):
    """Each CI job builds the same sources under a different absolute path."""
    job = tmp / 'first'
    job.mkdir()
    (job / 'value.h').write_text('#define VALUE 7\n')
    (job / 'unit.c').write_text('#include "value.h"\nint value(void) { return VALUE; }\n')
    env = dict(os.environ, CCACHE_DIR=str(tmp / 'jobs-cache'), CCACHE_NODIRECT='1',
               CCACHE_COMPILERCHECK='content', EM_COMPILER_WRAPPER=str(ROOT / 'website/scripts/site_ccache.sh'))

    def compile_unit():
        env['CCACHE_BASEDIR'] = str(job)
        obj = tmp / 'unit.o'
        source = job / 'unit.c'
        args = [env.get('EMCC', 'emcc'), '-MMD', '-MF', '-', '-MT', 'zx', '-O2',
                '-I', job, '-c', source, '-o', obj]
        rule = subprocess.check_output(args, cwd=job, env=env, text=True).split()
        assert rule[0] == 'zx:' and [(job / name).resolve() for name in rule[1:]] == [source, job / 'value.h']
        return obj.read_bytes()

    first = compile_unit()
    job = job.rename(tmp / 'second')
    assert compile_unit() == first
    stats = dict(line.split() for line in subprocess.check_output(
        ['ccache', '--print-stats'], env=env, text=True).splitlines())
    assert int(stats['preprocessed_cache_hit']) == 1, 'Identical job missed the object cache'
    (job / 'value.h').write_text('#define VALUE 8\n')
    assert compile_unit() != first, 'New job reused an object after a header change'
    print('Reused the object across job paths, resolved both dependencies and rebuilt on header edit')


def measure(tmp):
    env = dict(os.environ, CCACHE_DIR=str(tmp / 'cache'), EMCC_CORES='1')
    env.pop('EM_COMPILER_WRAPPER', None)
    cached = dict(env, CCACHE_BASEDIR=str(ROOT), EM_COMPILER_WRAPPER=str(ROOT / 'website/scripts/site_ccache.sh'),
                  CCACHE_MAXSIZE='512M', CCACHE_NODIRECT='1', CCACHE_COMPILERCHECK='content')
    includes = tmp / 'include'
    includes.mkdir()
    header = includes / 'variant.h'
    source = tmp / 'variant.c'
    header.write_text('#define VARIANT 1\n')
    source.write_text('#include "variant.h"\nint variant(void) { return VARIANT; }\n')
    obj = tmp / 'host.o'
    command = [env.get('EMCC', 'emcc'), '-MMD', '-MF', '-', '-MT', 'zx', '-std=gnu11',
               '-O2', '-fwasm-exceptions', '-sSUPPORT_LONGJMP=wasm', '-DZX_NO_ASYNC',
               '-Isrc', '-I', includes, '-r', *(f'src/zx/{name}.c' for name in CORE), source, '-o', obj]

    def build(environment):
        obj.unlink(missing_ok=True)
        start = perf_counter()
        rules = subprocess.check_output(command, env=environment, cwd=ROOT)
        elapsed = perf_counter() - start
        assert rules.count(b'zx: ') == len(CORE) + 1 and bytes(header) in rules
        return elapsed, (rules, obj.read_bytes())

    cold, expected = build(cached)
    samples = [[], []]
    for pair in range(3):
        for warm in (pair % 2, 1 - pair % 2):
            elapsed, result = build(cached if warm else env)
            assert result == expected, 'Dependency rules or object bytes changed'
            samples[warm].append(elapsed)
    header.write_text('#define VARIANT 2\n')
    _, changed = build(cached)
    assert changed[1] != expected[1] and changed == build(env)[1], 'Stale header dependency'
    # A later checkout may add a higher-priority header without editing the old one.
    original = header
    header = tmp / 'variant.h'
    header.write_text('#define VARIANT 3\n')
    _, shadowed = build(cached)
    assert bytes(original) not in shadowed[0] and shadowed[1] != changed[1]
    assert shadowed == build(env)[1], 'Stale include search result'
    plain, warm = map(median, samples)
    print(f'Cold cache {cold:.3f}s, uncached {plain:.3f}s, warm {warm:.3f}s ({plain / warm:.2f}x)')
    subprocess.run(['ccache', '--show-stats'], env=cached, check=True)


if __name__ == '__main__':
    with TemporaryDirectory(prefix='ziran-gallery-') as directory:
        relocated(Path(directory))
        measure(Path(directory))
