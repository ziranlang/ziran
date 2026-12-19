#!/usr/bin/env python3
"""Compile/link for real; confirm compiler spills are scoped and cleaned."""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('compiler_cache', ROOT / 'tools/compiler-cache.py')
cache_tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cache_tool)


def main():
    home = Path(os.environ.get('XDG_CACHE_HOME', ''))
    if not home.is_absolute():
        home = Path.home() / '.cache'
    scratch = home / 'ziran/projects' / hashlib.sha256(os.fsencode(ROOT)).hexdigest() / 'tests'
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch, prefix='cache-scratch-') as tmp:
        work = Path(tmp)
        wrapper = work / 'cc.py'
        record = work / 'calls.jsonl'
        wrapper.write_text('''import fcntl, json, os, pathlib, subprocess, sys, time
record = pathlib.Path(sys.argv[1])
tmp = pathlib.Path(os.environ['TMPDIR'])
if '-c' in sys.argv:
 guard = record.with_suffix('.lock').open('w')
 fcntl.flock(guard, fcntl.LOCK_EX | fcntl.LOCK_NB)
 time.sleep(0.05)
with record.open('a') as stream:
 stream.write(json.dumps(str(tmp)) + '\\n')
# A compiler may leave its internal intermediate behind on an error.
(tmp / ('spill-' + str(os.getpid()))).write_bytes(b'x' * 65536)
sys.exit(subprocess.run(['cc', *sys.argv[2:]]).returncode)
''')
        source = work / 'main.c'
        helper = work / 'helper.c'
        helper.write_text('int answer(void) { return 42; }\n')
        cache = work / 'cache'
        command = [sys.executable, str(wrapper), str(record), '-std=c99']
        source.write_text('extern int answer(void); int main(void) { return answer(); }\n')
        with patch.dict(os.environ, MAKEFLAGS='-j1'):
            cache_tool.build(cache, work / 'program', command,
                             [str(source), str(helper)], None)
        assert subprocess.run([work / 'program']).returncode == 42
        for text in ('this is not C;\n',
                     'extern int absent(void); int main(void) { return absent(); }\n'):
            source.write_text(text)
            try:
                cache_tool.build(cache, work / 'failed', command, [str(source)], None)
            except subprocess.CalledProcessError:
                pass
            else:
                raise AssertionError('invalid program unexpectedly built')
            assert not (work / 'failed').exists()
        paths = [Path(json.loads(line)) for line in record.read_text().splitlines()]
        assert len(paths) >= 5
        assert all(path.parent == cache and not path.exists() for path in paths)
        assert {path.name for path in cache.iterdir()} == {'lock', 'compiler.a', 'compiler.json'}
        print('PASS compiler scratch: execution, -j1 serialization, compile/link failures; all spills cleaned outside /tmp')


if __name__ == '__main__':
    main()
