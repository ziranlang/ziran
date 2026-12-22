"""Check that a Windows build compiles a C source again exactly when it has to, and that
its program is the one that a single call of GCC makes."""
import re
import shutil
import threading
import time

SOURCES = ('src/compiler/core/arena.c', 'src/platform/files.c',
           'src/platform/windows/environment.c', 'src/platform/windows/files.c',
           'src/platform/windows/process.c', 'src/platform/windows/host.c')


def run_object_tests(root, work, path, capture, cc):
    tool = work / 'objects.exe'
    _, code, _, errors = capture(
        cc, '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Werror', '-municode', '-static',
        '-DWIN32_LEAN_AND_MEAN', '-I' + path(root / 'src'), '-iquote', path(root / 'src/zx'),
        '-o', path(tool), path(root / 'tests/windows/objects.c'),
        *(path(root / name) for name in SOURCES), '-lshell32', '-lbcrypt', '-ladvapi32',
        '-lwinpthread', cwd=work)
    assert code == 0, errors.decode('utf-8', 'replace')

    # Blanks and an accent, as in the folder of a user. GCC gets these names too.
    project = work / 'C objects é'
    first, second = project / 'first', project / 'second'
    for folder in (first / 'sub', second / 'sub'):
        folder.mkdir(parents=True)

    def write(name, text):
        target = project / name
        target.parent.mkdir(exist_ok=True)
        target.write_text(text, 'utf-8')

    write('main.c', '#include <stdio.h>\n#include "own.h"\nint one(void);\nint two(void);\n'
          'int main(void) { printf("%d %d %d %d\\n", OWN, SERVICE, one(), two()); return 0; }\n')
    write('own.h', '#define OWN 1\n')
    write('one.c', '#include <sub/part.h>\n#define NAMED "sub/named.h"\n#include NAMED\n'
          'int one(void) { return PART + NAMED_PART; }\n')
    write('two.c', '#if __has_include("extra.h")\n#include "extra.h"\n#else\n'
          '#define EXTRA 0\n#endif\nint two(void) { return EXTRA + FLAG; }\n')
    write('second/sub/part.h', '#define PART 10\n')
    write('second/sub/named.h', '#define NAMED_PART 100\n')
    write('services.h', '#define SERVICE 5\n')
    scratches = iter(range(1000))

    def arguments(*more, flag=7, sources=('main.c', 'one.c', 'two.c')):
        return ['-std=gnu11', '-O2', '-Wall', '-I', path(first), '-I', path(second),
                f'-DFLAG={flag}', *(path(project / name) for name in sources),
                *more, '-static', '-lm']

    def build(call, cache='cache', fails=False, compare=True, header=True, jobs=3):
        """Build with the cache. Returns the program's text and how much was reused."""
        # Each build of the compiler has its own folder and its own copy of the header.
        scratch = project / f'build-{next(scratches)}'
        scratch.mkdir()
        service = scratch / 'services.h'
        shutil.copy(project / 'services.h', service)
        program = scratch / 'app.exe'
        _, code, output, errors = capture(
            tool, 'build', path(project / cache), path(scratch), path(service) if header else '',
            path(project / 'main.c') if header else '', cc,
            *(['-include', path(service)] if header else []), *call, '-o', path(program),
            cwd=project, extra={'ZIRAN_BUILD_TIMINGS': '1', 'ZIRAN_BUILD_JOBS': str(jobs)})
        text = errors.decode('utf-8', 'replace').replace('\r\n', '\n')
        assert (code != 0) == fails, text
        assert not output, output
        if fails:
            return text
        if compare:
            whole = scratch / 'whole.exe'
            _, code, _, errors = capture(cc, '-include', path(service), *call, '-o', path(whole),
                                         cwd=project)
            assert code == 0, errors
            assert whole.read_bytes() == program.read_bytes(), 'another program than from one call'
        units, reused = map(int, re.search(r'units=(\d+) reused=(\d+) jobs=\d+ compile=[\d.]+s '
                                           r'link=[\d.]+s\n$', text).groups())
        _, code, output, _ = capture(program, cwd=project)
        assert code == 0
        return output.decode().strip(), units - reused

    call = arguments()

    def expect(text, compiled, **options):
        got = build(options.pop('call', call), **options)
        assert got == (text, compiled), (got, text, compiled)

    expect('1 5 110 7', 3)
    expect('1 5 110 7', 0)
    # A header, and back to its old text.
    write('second/sub/part.h', '#define PART 20\n')
    expect('1 5 120 7', 1)
    write('second/sub/part.h', '#define PART 10\n')
    expect('1 5 110 7', 0)
    # A new header that GCC finds before the one it read: by name, by a macro, by a question.
    write('first/sub/part.h', '#define PART 30\n')
    expect('1 5 130 7', 1)
    expect('1 5 130 7', 0)
    write('first/sub/named.h', '#define NAMED_PART 200\n')
    expect('1 5 230 7', 1)
    (first / 'sub/part.h').unlink()
    (first / 'sub/named.h').unlink()
    expect('1 5 110 7', 1)
    expect('1 5 110 7', 0)
    write('extra.h', '#define EXTRA 40\n')
    expect('1 5 110 47', 1)
    (project / 'extra.h').unlink()
    expect('1 5 110 7', 1)
    # Other flags, and the header of a build, which only one source reads.
    expect('1 5 110 8', 3, call=arguments(flag=8))
    expect('1 5 110 7', 0)
    write('services.h', '#define SERVICE 6\n')
    expect('1 6 110 7', 1)
    # A damaged object, a lost receipt and a lost list.
    cache = project / 'cache'
    before = {file.name for file in cache.glob('*.o')}
    for file in cache.glob('*.o'):
        file.write_bytes(file.read_bytes()[:-1])
    expect('1 6 110 7', 3)
    expect('1 6 110 7', 0)
    for file in cache.glob('*.sha256'):
        file.unlink()
    expect('1 6 110 7', 3)
    for file in cache.glob('*.inputs'):
        file.unlink()
    expect('1 6 110 7', 3)
    expect('1 6 110 7', 0)
    assert before == {file.name for file in cache.glob('*.o')}
    assert not list(cache.glob('*.new'))

    # The time of the build is in this one, so no object of it is kept.
    write('clock.c', 'const char *built(void) { return __TIME__; }\n')
    timed = arguments(sources=('main.c', 'one.c', 'two.c', 'clock.c'))
    expect('1 6 110 7', 1, call=timed, compare=False)
    expect('1 6 110 7', 1, call=timed, compare=False)

    # What GCC says stays in the order of the call, also when the last one ends first.
    write('slow.c', '#include <windows.h>\nint slow(void) { return missing_first; }\n')
    write('fast.c', 'int fast(void) { return missing_second; }\n')
    write('odd.c', 'int odd(int n) { int unused; return n; }\n')
    wrong = arguments(sources=('odd.c', 'slow.c', 'main.c', 'fast.c'))
    texts = {build(wrong, f'new cache {run}', fails=True, jobs=jobs)
             for run, jobs in enumerate((1, 3, 3))}
    assert len(texts) == 1, texts
    text, = texts
    places = [text.index(name) for name in ('unused', 'missing_first', 'missing_second',
                                            'exited with status 1')]
    assert places == sorted(places), text

    # Two builds at once share the work.
    results = []
    threads = [threading.Thread(target=lambda: results.append(build(call, 'cache Ω 世界')))
               for _ in range(2)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()
    assert [text for text, _ in results] == ['1 6 110 7'] * 2, results
    assert sum(compiled for _, compiled in results) == 3, results

    # The limit removes what was used least lately, and nothing from the last while.
    def trim(high, low, seconds):
        _, code, _, errors = capture(tool, 'trim', path(cache), str(high), str(low),
                                     str(seconds), cwd=project)
        assert code == 0, errors

    objects = len(list(cache.glob('*.o')))
    trim(1, 0, 3600)
    assert len(list(cache.glob('*.o'))) == objects
    time.sleep(4)
    start = time.time()
    write('two.c', (project / 'two.c').read_text('utf-8').replace('EXTRA +', '3 +'))
    expect('1 6 110 10', 1)
    trim(10**9, 0, 1)
    assert len(list(cache.glob('*.o'))) == objects + 1
    trim(1, 0, int(time.time() - start) + 2)
    assert len(list(cache.glob('*.o'))) == 1, list(cache.iterdir())
    expect('1 6 110 10', 2)
    print('Object cache of Windows builds passed')
