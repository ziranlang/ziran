"""Count guest compiler function entries with only the included headers changed."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from compare import HOST, ROOT, READER, command, digest


def main(guest, output):
    tools = dict(host=HOST, runner=ROOT / 'build/ziran-run', guest=guest)
    hashes = {k: digest(v) for k, v in tools.items()}
    cases = {}
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=directory,
                   ZIRAN_HOT_CODE='0', ZIRAN_COMPILER_PROFILE='0')
        source, image = work / 'probe.c', work / 'out.zx'
        profile = work / 'entries.tsv'
        functions = json.loads(subprocess.check_output(
            [HOST, 'inspect', guest, '--details'], cwd=ROOT, env=env))['functionTable']
        for headers in ('', 'stddef.h', 'stdlib.h', 'string.h',
                        'stddef.h stdarg.h stdlib.h string.h errno.h', 'stdio.h'):
            source.write_text(''.join(f'#include <{h}>\n' for h in headers.split()) +
                              'int main(void) { return 0; }\n')
            counters = {}
            for target in ('Ziran', 'Ziran ZX'):
                image.unlink(missing_ok=True)
                settings = dict(env, ZIRAN_COMPILER_PROFILE='1') if target == 'Ziran' else dict(
                    env, ZIRAN_EXECUTION_PROFILE=str(profile))
                result = subprocess.run(command(target, source, image, guest), cwd=ROOT,
                                        capture_output=True, env=settings, check=True)
                if target == 'Ziran':
                    expected = digest(image)
                    counters = {r['phase']: r['count'] for r in json.loads(result.stderr)['records']
                                if r['phase'].startswith('c99.') and r.get('count')}
                elif digest(image) != expected:
                    raise RuntimeError(f'{headers}: host and guest differ')
            subprocess.run([READER, image], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
            subprocess.run([HOST, 'run', image], cwd=ROOT, env=env, check=True)
            entries = []
            for line in profile.read_text().splitlines():
                if line[0].isdigit():
                    index, interpreted, compiled = map(int, line.split())
                    assert not compiled
                    entries.append((interpreted, index, functions[index]['name']))
            profile.unlink()
            total = sum(n for n, _, _ in entries)
            cases[headers or 'none'] = dict(entries=total, hot=sorted(entries, reverse=True)[:15],
                                            host_counts=counters, image=expected, bytes=image.stat().st_size)
            print(headers or 'none', total, counters.get('c99.header.lex.bytes_read', 0), flush=True)
    if hashes != {k: digest(v) for k, v in tools.items()}:
        raise RuntimeError('compiler or runner changed during measurement')
    with output.open('x') as stream:
        json.dump(dict(sha256=hashes, cases=cases), stream, indent=2)
        stream.write('\n')


if __name__ == '__main__':
    main(*(Path(arg).resolve() for arg in sys.argv[1:]))
