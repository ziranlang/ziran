"""Build independent NASM units directly and run the saved images without sources."""
import os
from pathlib import Path
import subprocess
import tempfile

SDK = Path(__file__).resolve().parents[2]
COMPILER = SDK / 'build/ziran-compile'
RUNNER = SDK / 'build/ziran-run'
CHECK = SDK / 'spec/zx-spec/build/zx01-check'


def run(*args, error=None, status=0):
    result = subprocess.run(args, cwd=SDK, env=dict(os.environ, ZIRAN_ROOT=str(SDK)),
                            capture_output=True, text=True, timeout=30)
    if error is None:
        assert result.returncode == status, (args, result.returncode, result.stderr[:500])
    else:
        assert result.returncode != 0 and error in result.stderr, (args, result.stderr[:500])


def test(root):
    main, add = root / 'src/left/main.asm', root / 'src/right/add.asm'
    shared = root / 'include/defs.inc'
    shared.parent.mkdir()
    shared.write_text('%define BONUS 3\n')
    for path, value in [(main, 15), (add, 24)]:
        path.parent.mkdir(parents=True)
        path.with_name('value.inc').write_text(f'%define VALUE {value}\n')
    header = '%include "value.inc"\n%include "defs.inc"\nsection .text\n'
    main.write_text(header + '''global main
extern add_value
main: call private_label
      call add_value
      ret
private_label: mov eax, VALUE
               ret
''')
    add.write_text(header + '''global add_value
add_value: jmp private_label
private_label: add eax, VALUE + BONUS
               ret
''')
    run(COMPILER, 'check', main, add)
    images = []
    for cmd in ['build', 'encode']:
        for order in [(main, add), (add, main)]:
            image = root / f'{cmd}-{order[0].stem}.zx'
            flags = ['--target', 'zx'] if cmd == 'build' else []
            run(COMPILER, cmd, *order, *flags, '-o', image)
            run(CHECK, image)
            images.append((image, 42))
    add.with_name('value.inc').write_text('%define VALUE 40\n')
    image = root / 'changed.zx'
    run(COMPILER, 'build', main, add, '--target', 'zx', '-o', image)
    run(CHECK, image)
    images.append((image, 58))

    alias, other = root / 'alias.asm', root / 'other.s'
    other.write_text('.text\n')
    alias.symlink_to(main)
    run(COMPILER, 'check', main, alias, error='repeated NASM source')
    run(COMPILER, 'check', main, add, add, error='repeated NASM source')
    run(COMPILER, 'check', main, other, error='unknown compiler option')
    alias.unlink()
    alias.symlink_to(other)
    run(COMPILER, 'check', main, alias, error='cannot resolve NASM source')
    run(COMPILER, 'check', main, root / 'absent.asm', error='absent.asm')
    data = add.read_bytes()
    run(COMPILER, 'build', main, add, '-o', add, error='overwrite source')
    assert add.read_bytes() == data
    bad = root / 'bad.zx'
    for unit, error in [('section .text\nprivate_fn: ret\n', 'unresolved extern'),
                        ('global main\nsection .text\nmain: ret\n', 'duplicate'),
                        ('section .text\ninvalid_instruction\n', 'add.asm')]:
        add.write_text(unit)
        run(COMPILER, 'build', main, add, '-o', bad, error=error)
        assert not bad.exists()
    for path in [main, add, main.with_name('value.inc'), add.with_name('value.inc'), shared]:
        path.unlink()
    for image, value in images:
        run(RUNNER, image, status=value)
    print('PASS two NASM input orders, independent includes, five saved images, nine rejections')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='ziran-nasm-units-') as directory:
        test(Path(directory))
