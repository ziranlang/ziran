#!/usr/bin/env python3
"""Exercise production native object reuse with current headers and toolchains."""
import concurrent.futures
import importlib.util
import io
import os
from pathlib import Path
from unittest.mock import patch
import subprocess
import tempfile
from contextlib import nullcontext, redirect_stderr

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('compiler_cache', ROOT / 'tools/compiler-cache.py')
cache_helper = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cache_helper)


def main():
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        helper = work / 'ziran-cache'
        with patch.dict(os.environ, MAKEFLAGS='', MAKEFILES='', GNUMAKEFLAGS=''):
            assert not cache_helper.helper_current(ROOT, helper)
            helper.touch(mode=0o700)
            assert cache_helper.helper_current(ROOT, helper)
            os.environ['MAKEFLAGS'] = '-B'
            assert not cache_helper.helper_current(ROOT, helper)
            os.environ['MAKEFLAGS'] = ''
            os.utime(helper, (1, 1))
            assert not cache_helper.helper_current(ROOT, helper)
        cache = work / 'cache'
        deps = work / 'unit.d'
        deps.write_text('unit: main.c common.h \\\n  extra.h $$generated.h\n')
        assert cache_helper.read_dependencies(deps) == ['main.c', 'common.h', 'extra.h', '$generated.h']
        deps.write_text(r'unit: escaped\ name.h path\#1.h naïve.h')
        assert cache_helper.read_dependencies(deps) == ['escaped name.h', 'path#1.h', 'naïve.h']
        include = work / 'include'
        include.mkdir()
        source = work / 'main.c'
        source.write_text('#include <value.h>\nint main(void) { return VALUE + EXTRA; }\n')
        header = include / 'value.h'
        header.write_text('#define VALUE 3\n')
        env_before = dict(os.environ)
        os.environ.update(ZIRAN_BUILD_JOBS='2', ZIRAN_BUILD_TIMINGS='1')
        try:
            def build(expected, extra='0', cc='cc', broken=False, timed=True,
                      warnings=()):
                # A new operation path must not prevent reuse of an unchanged
                # generated service prelude or an unchanged translation unit.
                with tempfile.TemporaryDirectory(dir=work) as operation:
                    prelude = Path(operation) / 'services.h'
                    prelude.write_text('#define EXTRA ' + extra + '\n')
                    output = Path(operation) / 'program'
                    args = [cc, '-std=gnu11', '-O2', *warnings, '-I', str(include),
                            '-include', str(prelude), str(source), '-o', str(output)]
                    stream = io.StringIO()
                    with redirect_stderr(stream) if timed else nullcontext():
                        cache_helper.native(cache, [args, str(prelude)])
                    if not broken:
                        assert subprocess.run([output]).returncode == expected
                    return stream.getvalue()

            assert 'reused=0' in build(3)
            with patch.dict(os.environ, ZIRAN_BUILD_JOBS='1'):
                assert 'reused=1' in build(3)
            # Content changes invalidate even when timestamps are restored.
            stamp = header.stat()
            header.write_text('#define VALUE 5\n')
            os.utime(header, ns=(stamp.st_atime_ns, stamp.st_mtime_ns))
            assert 'reused=0' in build(5)
            assert 'reused=0' in build(7, extra='2')
            assert 'reused=1' in build(7, extra='2')
            # A newly created, higher-priority include must win over a header
            # recorded during an earlier build.
            earlier = work / 'earlier'
            earlier.mkdir()
            os.environ['CPATH'] = str(include)
            source.write_text('#include <override.h>\nint main(void) { return VALUE; }\n')
            (include / 'override.h').write_text('#define VALUE 9\n')
            # -I takes precedence over CPATH, so switch the explicit include.
            old_include = include
            include = earlier
            assert 'reused=0' in build(9)
            (earlier / 'override.h').write_text('#define VALUE 11\n')
            assert 'reused=0' in build(11)
            assert 'reused=1' in build(11)
            include = old_include
            del os.environ['CPATH']
            source.write_text('int main(void) { return 0; }\n')
            build(0)
            objects = list(cache.glob('*.o'))
            current = max(objects, key=lambda path: path.stat().st_mtime_ns)
            current.write_bytes(b'invalid object')
            assert 'reused=0' in build(0)
            assert 'reused=0' in build(0, cc='clang')
            # Preprocessing must retain comments that GCC treats as intentional
            # fall-through annotations. Clang must also accept the second pass
            # under -Werror without unused preprocessing-option diagnostics.
            source.write_text('''int main(int argc, char **argv) {
    (void)argv;
    int result = 0;
    switch (argc) {
    case 1:
        result = 1;
        /* fall through */
    case 2:
        result += 2;
        break;
    default:
        break;
    }
    return result;
}
''')
            strict = ('-Werror', '-Wimplicit-fallthrough=3')
            assert 'reused=0' in build(3, warnings=strict)
            assert 'reused=1' in build(3, warnings=strict)
            assert 'reused=0' in build(3, cc='clang', warnings=('-Werror', '-Wextra'))
            # Concurrent builders share locks and atomically published objects.
            source.write_text('int main(void) { return 17; }\n')
            with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
                list(pool.map(lambda _: build(17, timed=False), range(2)))
            # Entry-only service preludes must not invalidate immutable SDK
            # objects when an app changes its selected service registrations.
            helper = work / 'helper.c'
            helper.write_text('int answer(void) { return 5; }\n')
            source.write_text('int answer(void); int main(void) { return answer() + EXTRA; }\n')
            prelude = work / 'services.h'
            output = work / 'scoped-program'
            args = ['cc', '-O2', '-include', str(prelude), str(source), str(helper), '-o', str(output)]
            # With one worker, no earlier unit's scratch files should survive
            # until the next preprocessing pass or the final link.
            run = cache_helper.run

            def check_scratch(command, **kwargs):
                if '-E' in command or str(output) in command:
                    scratch = Path(kwargs['env']['TMPDIR'])
                    assert not list(scratch.glob('*.[id]'))
                return run(command, **kwargs)

            for extra, expected in [('2', 'reused=0'), ('2', 'reused=2'), ('4', 'reused=1')]:
                prelude.write_text('#define EXTRA ' + extra + '\n')
                stream = io.StringIO()
                with redirect_stderr(stream), patch.dict(os.environ, ZIRAN_BUILD_JOBS='1'), \
                        patch.object(cache_helper, 'run', check_scratch):
                    cache_helper.native(cache, [args, str(prelude), [str(source)]])
                assert expected in stream.getvalue(), stream.getvalue()
                assert subprocess.run([output]).returncode == 5 + int(extra)
            source.write_text('invalid C source\n')
            try:
                build(0, broken=True)
                raise AssertionError('bad C input succeeded')
            except subprocess.CalledProcessError:
                pass
            assert not [path for path in cache.iterdir() if path.is_dir()]
        finally:
            os.environ.clear()
            os.environ.update(env_before)
    print('PASS native cache: reuse, header content/search, generated prelude, '
          'strict warnings, corruption repair, concurrent publication and '
          'failed-build cleanup')


if __name__ == '__main__':
    main()
