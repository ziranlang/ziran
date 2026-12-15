"""Exercise POSIX function attribution and Linux AOT caching with real images."""
import csv
import hashlib
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[3]


def check(directory):
    env = dict(os.environ, XDG_CACHE_HOME=str(directory / 'cache'))

    def run(*cmd, **options):
        return subprocess.check_output(cmd, cwd=ROOT, env=dict(env, **options))

    def profile(name, *cmd):
        path = directory / f'{name}.tsv'
        output = run(*cmd, ZIRAN_MODULE_PROFILE=str(path))
        with path.open() as stream:
            rows = list(csv.DictReader(stream, delimiter='\t', quoting=csv.QUOTE_NONE))
        assert rows.pop()['trace'] == '# dropped=0 incomplete=0'
        assert rows and all(int(r['self_ns']) <= int(r['wall_ns']) for r in rows)
        assert all(int(r['self_cpu_ns']) <= int(r['cpu_ns']) for r in rows)
        assert run('python3', 'tools/module-profile.py', path, '--by', 'operation')
        return output, rows

    app = directory / 'app.zx'
    package = directory / 'player'
    run('./ziran', 'build', 'examples/greetings/main.ts', '-o', app)
    run('./ziran', 'package', app, '-o', package)
    assert app.read_bytes() == (package / app.name).read_bytes()
    direct, interpreted = profile('direct', 'build/ziran-run', app)
    compiled, aot = profile('aot', package / 'ziran-run', '--config', package / 'launch.json')
    assert direct == compiled and b'Hello, Ziran!' in direct
    assert {r['module'] for r in interpreted} == {'functions.ts', 'main.ts'}
    assert [r['operation'] for r in interpreted] == [r['operation'] for r in aot]
    assert all(r['tier'] == 'aot' for r in aot)
    assert any(int(r['self_ns']) < int(r['wall_ns']) for r in interpreted)
    cache = list((directory / 'cache/ziran/native').glob('aot-*.so'))
    if cache:
        library, = cache
        digest = hashlib.sha256(library.read_bytes()).digest()
        stamp = library.stat().st_mtime_ns
        run('./ziran', 'build', app, '--target', 'aot', '-o', directory / 'warm.so')
        assert stamp == library.stat().st_mtime_ns
        assert hashlib.sha256((directory / 'warm.so').read_bytes()).digest() == digest
        library.write_bytes(b'incomplete')
        run('./ziran', 'build', app, '--target', 'aot', '-o', directory / 'repaired.so')
        assert hashlib.sha256(library.read_bytes()).digest() == digest
    script = directory / 'fiber.lua'
    script.write_text('''local function nested(n)
  if n == 0 then error('caught') end
  return 1 + nested(n-1)
end
local co = coroutine.create(function()
  assert(not pcall(nested,4))
  coroutine.yield()
  assert(not pcall(nested,2))
end)
assert(coroutine.resume(co))
assert(coroutine.resume(co))
print('done')
''')
    run('./ziran', 'build', script, '-o', directory / 'fiber.zx')
    output, events = profile('fiber', 'build/ziran-run', directory / 'fiber.zx')
    assert output.strip() == b'done'
    assert sum(r['operation'].startswith('nested#') for r in events) == 8


if __name__ == '__main__':
    with TemporaryDirectory() as scratch:
        check(Path(scratch))
    print('ZX module profiles, AOT parity and protected coroutine calls passed')
