"""Compare complete Assemblium workloads with selected scalar blocks in ZX."""
import hashlib
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from run import HERE, ROOT, run, text
from sources import fetch

INPUTS = {
    'tests/ui/page_look.html': '7afa14b0e8a2e0727affa0f6cac0f45a8b85ee4dbac30c13638f9abd66009a03',
    'tests/native-inline-flow/view.css': 'f688d5387c4b5b77113b2607de4680ed46ac8f389d716820b2867870eaaf70d5',
    'examples/account-forms/flower.png': 'f524a9d311a9148c9efd51a9178084000e53c02703eee3a5aa0fcd1169afe1e3',
}


# Pin the reference streams too, so a shared change in the harness cannot
# silently pass just because all three executables agree.
OUTPUTS = {
    'html': '6ff192546c182e8649755c9e4dffeb2d5e0dc2b3e4d06afe8eb2f519169a56dd',
    'css': 'e176abd8c204fa6d708fcbc1ece1d5704cc87611ee39eb7d460b7dc79d1e207b',
    'png': 'ab6844975428ded643f2f55d2c57c32f695bf083a3d37c6d2fa4cd888b50c24c',
}


def bridge(kind, args):
    # Preserve all volatile registers except the block's result. Some browser
    # callers have private stack conventions, so realign for the C ABI here.
    regs = ['rcx', 'rdx', 'rsi', 'rdi', 'r8', 'r9', 'r10', 'r11']
    if kind == 2:
        regs[-1] = 'rax'
    code = ['push rbp', 'mov rbp, rsp', *['push ' + r for r in regs],
            'and rsp, -16', *args, f'mov edi, {kind}', 'call browser_scalar']
    if kind == 2:
        code.append('mov r11d, eax')
    code += ['lea rsp, [rbp - 64]', *['pop ' + r for r in reversed(regs)], 'pop rbp']
    return '\n'.join(code) + '\n'


def split(files, abi):
    html, css, png = (files[k] for k in ('html', 'css', 'png'))
    start = html.index('is_void_tag:\n') + len('is_void_tag:\n')
    end = html.index('    push rbx', start)
    tags = html[start:end]
    for name, value in re.findall(r'^%define (TAG_\w+)\s+(\d+)', abi, re.M):
        tags = re.sub(rf'\b{name}\b', value, tags)
    files['html'] = html[:start] + bridge(0, ['mov esi, edx']) + 'test eax, eax\njnz .yes\n' + html[end:]
    start = css.index('hex_nibble:\n')
    end = css.index('\n\n', start)
    hex_body = css[start:end]
    files['css'] = css[:start] + 'hex_nibble:\n' + bridge(1, ['movzx esi, al']) + 'ret\n' + css[end:]
    start = png.index('    mov eax, r9d', png.index('.pa_no_bc:\n'))
    end = png.index('.pa_add:\n', start)
    paeth = png[start:end]
    files['png'] = png[:start] + bridge(2, ['mov esi, r8d', 'mov edx, r9d', 'mov ecx, r10d']) + png[end:]
    program = f''' .text
.globl main
main:
    call getchar
    cmp eax, 1
    je color
    cmp eax, 2
    je predictor
    call getchar
    mov edx, eax
{tags}
    xor eax, eax
    ret
.yes:
    mov eax, 1
    ret
color:
    call getchar
{hex_body}
predictor:
    call getchar
    mov r8d, eax
    call getchar
    mov r9d, eax
    call getchar
    mov r10d, eax
{paeth}
.pa_add:
    mov eax, r11d
    ret
'''
    return program.replace('    ret\n', '    jmp emit\n') + '''emit:
    mov edi, eax
    call putchar
    xor eax, eax
    ret
'''


def build(work):
    abi = fetch('include/abi.inc').decode()
    syscall = fetch('include/syscall.inc').decode()
    files = {Path(f).name: fetch('src/' + f + '.asm').decode()
             for f in ('sys', 'mem', 'util', 'net/inflate', 'dom/html', 'dom/css', 'render/png')}

    def assemble(name, source):
        source = source.replace('%include "abi.inc"', abi).replace('%include "syscall.inc"', syscall)
        obj = work / (name + '.o')
        with os.fdopen(os.memfd_create(name), 'wb') as unit:
            unit.write(source.encode())
            unit.flush()
            fd = unit.fileno()
            subprocess.run(['nasm', '-felf64', f'/proc/self/fd/{fd}', '-o', obj],
                           pass_fds=(fd,), check=True, cwd=ROOT)
        return obj

    objects = {k: assemble(k, v) for k, v in files.items()}
    reference, native, rebuilt = (work / n for n in ('nasm', 'native', 'reassembled'))
    run('clang', '-O2', '-no-pie', '-Wl,-z,noexecstack', HERE / 'browser.c', *objects.values(), '-o', reference)
    source = split(files, abi)
    for name in ('html', 'css', 'png'):
        objects[name] = assemble(name + '-zx', 'extern browser_scalar\n' + files[name])
    portable, image = work / 'blocks.asm', work / 'blocks.zx'
    portable.write_text(re.sub(r"'(.)'(?: - (\d+))?", lambda m: str(ord(m[1]) - int(m[2] or 0)), source))
    run('./ziran', 'build', portable, '--target', 'zx', '-o', image)
    portable.unlink()
    run('./ziran', 'build', image, '--target', 'asm', '-o', work / 'blocks.s')
    run('clang', '-c', work / 'blocks.s', '-o', work / 'blocks.o')
    host = work / 'host.o'
    run('clang', '-O2', '-DEMBED_ZX', '-DZIRAN_NATIVE', '-Isrc', '-c', HERE / 'browser.c', '-o', host)
    env = dict(os.environ, CC=str(HERE / 'measure-cc'), ASSEMBLIUM_CC=os.environ.get('CC', 'cc'),
               ASSEMBLIUM_OBJECT=str(work / 'blocks.o'), ASSEMBLIUM_PROGRAM=str(rebuilt),
               ASSEMBLIUM_SECTIONS=str(work / 'sections'),
               ASSEMBLIUM_BROWSER=os.pathsep.join(map(str, [host, *objects.values()])))
    run('./ziran', 'build', image, '--target', 'native', '-o', native, env=env)
    text('app.o', (work / 'sections').read_text())
    for path in (work / 'blocks.o', reference, native, rebuilt):
        text(path.name, subprocess.check_output(['size', '-A', path], text=True))
    return [reference, native, rebuilt]


def measure(paths, case):
    expected = None
    calls_per_op = None
    samples = {p: [] for p in paths}
    for i in range(12):
        for path in paths[i % 3:] + paths[:i % 3]:
            proc = subprocess.run([path], cwd=ROOT, env=dict(os.environ, BROWSER_CASE=case),
                                  stdin=subprocess.DEVNULL, capture_output=True, timeout=60)
            if proc.returncode or not proc.stdout:
                raise ValueError((case, path.name, proc.returncode, proc.stderr[:500]))
            elapsed, count, calls = map(int, proc.stderr.split())
            if expected is None:
                expected = proc.stdout
                if hashlib.sha256(expected).hexdigest() != OUTPUTS[case]:
                    raise ValueError(f'{case} reference output changed')
                print(case, len(expected), 'verified bytes', flush=True)
            if path != paths[0]:
                if calls_per_op is None:
                    calls_per_op = calls // (count + 1)
                    print(f'{calls_per_op} ZX block calls per operation')
                if calls != calls_per_op * (count + 1):
                    raise ValueError(f'{case} inconsistent block count: {calls}')
            if proc.stdout != expected or (path != paths[0] and not calls):
                raise ValueError((case, path.name, 'wrong output or no ZX calls', calls))
            if i:
                samples[path].append(elapsed / count / 1000)
    for path, times in samples.items():
        cost = ''
        if path != paths[0]:
            # Pair each run with its reference in the same round. This includes
            # the replacement block itself as well as crossing the runtime.
            delta = statistics.median(t - ref for t, ref in zip(times, samples[paths[0]]))
            cost = f', {1000 * delta / calls_per_op:+.1f} ns/block vs NASM'
        print(case, path.name, f'{statistics.median(times):.3f} us/operation{cost}', flush=True)


if __name__ == '__main__':
    for name, digest in INPUTS.items():
        if hashlib.sha256((ROOT / name).read_bytes()).hexdigest() != digest:
            raise ValueError(name)
    with tempfile.TemporaryDirectory(dir=HERE) as tmp:
        paths = build(Path(tmp))
        for case in ('html', 'css', 'png'):
            measure(paths, case)
