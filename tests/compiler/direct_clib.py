"""Check direct CLI host imports, mixed providers and explicit configurations."""

import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / 'build'


def main():
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        source, image, config = work / 'main.c', work / 'main.zx', work / 'launch.json'
        env = dict(os.environ, CLIB_PROBE='found', LD_DEBUG='files')
        for key in ('ZIRAN_RUN_CONFIG', 'ZIRAN_RUN_CONFIG_FD', 'LD_DEBUG_OUTPUT'):
            env.pop(key, None)

        def compile_image(extra):
            source.write_text('''
#include <zx.h>
#include <stdio.h>
int main(void) {
    zx_value value = zxv_call1(zxv_native("host.getenv"), zxv_string("CLIB_PROBE"));
    puts(zxv_utf8(value));
    EXTRA
    return 0;
}
'''.replace('EXTRA', extra))
            subprocess.run([BUILD / 'ziran-compile', 'build', source, '-o', image],
                           cwd=ROOT, check=True, capture_output=True, timeout=60)

        def launch(*options, missing=None, pack=False):
            result = subprocess.run([BUILD / 'ziran-run', *options, image], cwd=ROOT,
                                    capture_output=True, text=True, env=env, timeout=30)
            if missing:
                assert result.returncode and missing in result.stderr, result
                assert not result.stdout, result
            else:
                assert result.returncode == 0 and result.stdout == 'found\n', result
            if 'calling init:' in result.stderr:
                assert ('zx-modules.so' in result.stderr) == pack, result.stderr

        compile_image('')
        launch()
        config.write_text(json.dumps({'libraries': []}))
        launch('--config', config, missing='host.getenv')
        config.write_text(json.dumps({'libraries': [dict(name='native',
            path=str(BUILD / 'zx-modules.so'), entry='zx_runner_register')]}))
        launch('--config', config, pack=True)
        compile_image('if (!zxv_truth(zxv_native("host.service"))) return 2;')
        launch(pack=True)
        compile_image('if (!zxv_truth(zxv_native("host.getenvExtra"))) return 2;')
        launch(pack=True, missing='host.getenvExtra')
    print('Direct and configured C host imports passed')


if __name__ == '__main__':
    main()
