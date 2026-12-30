"""Check whether portable ZX accepts additional original NASM routines."""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
from run import HERE, ROOT, fetch, run

PROBES = [
    ('layout', 'chrome_tab_width'),
    ('fb', '_fb_round_inset'),
    ('ttf', '_ttf_floor'),
    ('ttf', '_ttf_ceil'),
]


def probe(work, module, label):
    body = fetch(f'src/render/{module}.asm', label).decode('ascii')
    entry = f'main:\n    call {label}\n    ret\n'
    source = work / f'{label}.asm'
    source.write_text('section .text\nglobal main\n' + entry + body)
    run('nasm', '-felf64', source, '-o', source.with_suffix('.o'))
    source.write_text('.text\n.globl main\n' + entry + re.sub(r';.*', '', body))
    image = source.with_suffix('.zx')
    result = subprocess.run(['./ziran', 'build', source, '--target', 'zx', '-o', image],
                            cwd=ROOT, capture_output=True, text=True, timeout=180)
    if result.returncode:
        print(label, 'ZX build failed', result.stderr.strip() or result.stdout.strip())
        return False
    print(label, 'accepted by NASM and ZX')
    return True


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(dir=HERE) as tmp:
        passed = sum(probe(Path(tmp), module, label) for module, label in PROBES)
    print(f'{passed}/{len(PROBES)} additional routines compiled to ZX')
    sys.exit(passed != len(PROBES))
