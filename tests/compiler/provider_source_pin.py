"""A source-only change must invalidate a cached native provider, including on rollback."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'


def main():
    with tempfile.TemporaryDirectory(prefix='provider-source-') as temporary:
        work = Path(temporary)
        project, provider = work / 'app', work / 'probe'
        project.mkdir()
        provider.mkdir()
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(work / 'cache'),
                   TMPDIR=temporary, ZIRAN_BUILD_JOBS='1')

        def run(*args):
            return subprocess.check_output(args, cwd=project, env=env, text=True, timeout=90).strip()

        def git(*args):
            return run('git', '-C', provider, '-c', 'user.name=Waozi',
                       '-c', 'user.email=waozi@proton.me', *args)

        git('init', '-q', '--initial-branch=master')
        (provider / 'zx-package.json').write_text(json.dumps({
            'format': 1, 'name': 'test/probe', 'license': 'BSD-3-Clause',
            'entries': {'probe': {'source': 'probe.ts', 'kind': 'library'}},
            'hosts': {'native': 'native.json'}}))
        (provider / 'native.json').write_text(json.dumps({
            'register': 'zx_probe_register', 'native': {'sources': ['probe.c']}}))
        (provider / 'probe.ts').write_text('export const read = native("probe.read") as () => number;\n')
        (project / 'main.ts').write_text('import {read} from "test/probe/probe";\nconsole.log(read());\n')
        revisions = []
        for answer in (17, 29):
            (provider / 'probe.c').write_text('''#include "zx/runtime.h"
static ZxValue read_value(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)r; (void)fn; (void)args; (void)count;
  return zx_number(%d);
}
void zx_probe_register(ZxRuntime *r, void *host) {
  (void)host;
  zx_register_native(r, "probe.read", read_value);
}
''' % answer)
            git('add', '--', 'probe.c', 'native.json', 'probe.ts', 'zx-package.json')
            git('commit', '-qm', f'Return {answer}')
            revisions.append((git('rev-parse', 'HEAD'), answer))
        for revision, answer in [*revisions, revisions[0]]:
            (project / 'ziran.toml').write_text(
                f'[dependencies]\n"test/probe" = "{revision}"\n[sources]\n"test/probe" = "../probe"\n')
            run(COMPILER, 'update')
            actual = run(COMPILER, 'run', 'main.ts')
            assert actual == str(answer), (revision, actual, answer)
        assert len(list((work / 'cache/ziran/native').glob('*.so'))) == 2
    print('PASS source-only provider update and rollback reused the correct native libraries')


if __name__ == '__main__':
    main()
