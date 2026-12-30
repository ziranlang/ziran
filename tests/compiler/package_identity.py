"""A project that locks a package the SDK also supplies gets one copy of each module."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'
PACKAGES = ('lua', 'math')

SOURCES = {
    # The program's own Lua library comes from the SDK, json from the locked package.
    'main.lua': '''local json = require("ziran/lua/json")
print(json.decode("[1,2,3]")[2], pcall(error, "words"))
''',
    'packed.lua': '''local json = require("ziran/lua/json")
return { decode = json.decode, join = table.concat, number = tonumber, find = string.find }
''',
}


def main():
    with tempfile.TemporaryDirectory(prefix='package-identity-') as temporary:
        work = Path(temporary).resolve()
        project = work / 'app'
        project.mkdir()
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(work / 'cache'),
                   TMPDIR=temporary, ZIRAN_BUILD_JOBS='1')

        def run(*args):
            result = subprocess.run(args, cwd=project, env=env, text=True, timeout=90,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            assert result.returncode == 0, result.stdout
            return result.stdout.strip()

        # The same library as packages of its own, without the packages of its native part.
        pins, places = [], []
        for name in PACKAGES:
            package = work / name
            shutil.copytree(ROOT / 'modules' / name, package, ignore=shutil.ignore_patterns('.*'))
            manifest = json.loads((package / 'zx-package.json').read_text())
            manifest.pop('dependencies', None)
            (package / 'zx-package.json').write_text(json.dumps(manifest))
            git = ['git', '-C', str(package), '-c', 'user.name=Waozi',
                   '-c', 'user.email=waozi@proton.me']
            run(*git, 'init', '-q', '--initial-branch=master')
            run(*git, 'add', '-A')
            run(*git, 'commit', '-qm', name)
            pins.append(f'"ziran/{name}" = "{run(*git, 'rev-parse', 'HEAD')}"')
            places.append(f'"ziran/{name}" = "../{name}"')
        (project / 'ziran.toml').write_text(
            '\n'.join(['[dependencies]', *pins, '[sources]', *places]) + '\n')
        for name, text in SOURCES.items():
            (project / name).write_text(text)
        run(COMPILER, 'update')
        assert run(COMPILER, 'run', 'main.lua') == '2\tfalse\twords'
        run(COMPILER, 'build', 'packed.lua', '-o', 'packed.zx')
    print('PASS a locked package shares its modules with the SDK copy')


if __name__ == '__main__':
    main()
