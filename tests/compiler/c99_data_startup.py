"""Check cross-unit calls before and after data initialization."""
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / 'build/ziran-compile'


def main():
    with tempfile.TemporaryDirectory() as tmp:
        entry, peer = Path(tmp) / 'main.c', Path(tmp) / 'peer.c'
        peer.write_text('int counter = 40; int bump(void) { return ++counter; }\n')
        for kind, before, local, expected, guarded in [
            ('open', '', '', 41, True),
            ('closed', '', '', 41, False),
            ('read', 'int seed = 40; int a = seed;', 'if (a != 40) return 1;', 41, False),
            ('local_read', 'int seed = 40;', 'static int a = seed; if (a != 40) return 1;', 41, False),
            ('nested', 'int a[] = {1, 2 + invoke()};', 'if (a[1] != 43) return 1;', 42, True),
            ('indirect', 'int (*fp)(void) = invoke; int a = fp();', '', 42, True),
            ('global', 'int a = invoke();', '', 42, True),
            ('local', '', 'static int a = invoke();', 42, True),
            ('callback', '#include <zx.h>\nstatic void run(void) { invoke(); }\n'
                         'static void zx_module_init(void) { zxv_export("run", zxv_callback(run)); }',
                         '', 41, False),
            ('factory', '#include <zx.h>\nstatic void zx_module_init(void) { '
                        'zxv_export("count", zxv_number(invoke())); }', '', 42, True),
            ('constructor', 'static void zx_module_init(void) { invoke(); }', '', 42, True),
        ]:
            entry.write_text('int bump(void); int invoke(void) { return bump(); }\n'
                             + before + '\nint main(void) { ' + local +
                             f' return invoke() != {expected}; }}\n')
            image = Path(tmp) / f'{kind}.zx'
            flags = [] if kind == 'open' else ['-DZIRAN_C_WHOLE_PROGRAM']
            subprocess.run([HOST, 'build', entry, peer, *flags, '--target', 'zx', '-o', image],
                           cwd=ROOT, check=True)
            subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], cwd=ROOT, check=True)
            subprocess.run([ROOT / 'build/zx-core', image], cwd=ROOT, check=True)
            graph = json.loads(subprocess.check_output([HOST, 'inspect', image, '--graph'], cwd=ROOT))
            counts = [sum(op['op'] == 'call' for block in fn['blocks'] for op in block['instructions'])
                      for fn in graph['graph']['functions'] if fn['name'] == 'invoke']
            assert max(counts) == 1 + guarded, (kind, counts)
    print('PASS cross-unit calls, shared state and initialization guards')


if __name__ == '__main__':
    main()
