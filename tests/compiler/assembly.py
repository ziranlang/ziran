"""Check the public assembler driver and execute the resulting native objects."""
from pathlib import Path
import subprocess
import tempfile

ZIRAN = Path(__file__).resolve().parents[2] / 'ziran'


def assemble(*args, data=None, success=True):
    result = subprocess.run([ZIRAN, 'asm', *args], input=data, capture_output=True)
    if success:
        assert result.returncode == 0, result.stderr.decode()
    else:
        assert result.returncode > 0 and result.stderr and not result.stdout, result
    return result.stdout


with tempfile.TemporaryDirectory(prefix='ziran-asm-') as tmp:
    root = Path(tmp)
    headers = root / 'include'
    headers.mkdir()
    (headers / 'constant.h').write_text('#define NUMBER 42\n')
    src = root / 'answer.S'
    src.write_text('''#include <constant.h>
#if ENABLE && defined(__linux__) && defined(__x86_64__)
.text
.globl answer
answer:
    mov $NUMBER, %edi
    jmp adjust
#else
#error missing preprocessor definition
#endif
''')
    obj = root / 'answer.o'
    assemble('-I', headers, '-DENABLE=1', src, '-o', obj)
    original = obj.read_bytes()
    assert original[:6] == b'\x7fELF\x02\x01'
    raw = root / 'add.s'
    raw.write_text('.text\n.globl adjust\nadjust:\n mov eax, edi\n add eax, 1\n ret\n')
    second = root / 'add.o'
    assemble('--intel', raw, '-o', second)
    assert assemble('--intel', '-', '-o', '-', data=raw.read_bytes()) == second.read_bytes()
    caller = root / 'main.c'
    caller.write_text('int answer(void); int main(void) { return answer() != 43; }\n')
    exe = root / 'linked'
    subprocess.run(['cc', '-std=c99', caller, obj, second, '-o', exe], check=True)
    subprocess.run([exe], check=True)
    alias = root / 'alias.o'
    alias.symlink_to(raw)
    for destination in (raw, alias):
        assemble('--intel', raw, '-o', destination, success=False)
    assemble('-DINVALID', raw, '-o', obj, success=False)
    assemble(src, '-o', obj, success=False)
    for bad in (b'bad_opcode\n', b'ret\0bogus'):
        assemble('-', '-o', obj, data=bad, success=False)
    assert obj.read_bytes() == original
    assert not list(root.glob('answer.o.*'))

    win = root / 'windows.S'
    win.write_text('''#if defined(_WIN32) && defined(_WIN64) && defined(__MINGW64__) && defined(__x86_64__)
#if defined(__ELF__) || defined(__linux__) || defined(__LP64__)
#error Linux definitions leaked into Windows target
#endif
.seh_proc entry
entry: push %rbp
.seh_pushreg %rbp
.seh_endprologue
pop %rbp
ret
.seh_endproc
#else
#error missing Windows definitions
#endif
''')
    coff = assemble('--coff', win, '-o', '-')
    assert coff[:4] == b'\x64\x86\x03\x00' and b'.xdata\0' in coff and b'.pdata\0' in coff
    assert assemble('--intel', '--coff', '-', '-o', '-', data=raw.read_bytes())[:4] == b'\x64\x86\x01\x00'
    assemble('--coff', '--coff', win, '-o', obj, success=False)
    assemble('--coff', '-', '-o', obj, data=b'.cfi_startproc\nret\n.cfi_endproc', success=False)
    assert obj.read_bytes() == original
