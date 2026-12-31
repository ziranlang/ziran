"""Compare complete Assemblium workloads with selected scalar blocks in ZX."""
import argparse
import hashlib
import json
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
    # The pinned PNG loop carries only its stride and offset in volatile
    # registers. It reloads a, b and c before each predictor, and its original
    # arithmetic clobbers eax, esi and edi. The separate HTML/CSS functions
    # have private callers, so retain their full volatile register set.
    regs = ['rcx', 'rdx']
    if kind != 2:
        regs += ['rsi', 'rdi', 'r8', 'r9', 'r10', 'r11']
    code = ['push rbp', 'mov rbp, rsp', *['push ' + r for r in regs],
            'and rsp, -16', *args, f'mov edi, {kind}', 'call browser_scalar']
    if kind == 2:
        code.append('mov r11d, eax')
    code += [f'lea rsp, [rbp - {8 * len(regs)}]', *['pop ' + r for r in reversed(regs)], 'pop rbp']
    return '\n'.join(code) + '\n'


def rgba_lanes():
    # Keep the four reconstructed left bytes and four upper-left bytes
    # widened across iterations. Bit 15 in each lane biases differences
    # in [-765,765], preventing borrows between adjacent channels.
    def widen(reg):
        return f"""    mov rdx, {reg}
    shl rdx, 16
    or {reg}, rdx
    and {reg}, r10
    mov rdx, {reg}
    shl rdx, 8
    or {reg}, rdx
    and {reg}, r8"""

    def mask(reg):
        return f"""    and {reg}, r9
    shr {reg}, 15
    imul {reg}, {reg}, 255"""

    # Select max(a,b) for a+b+min(a,b) >= 3*c and min(a,b) for
    # a+b+max(a,b) <= 3*c. Otherwise choose c. Both masks can be set
    # only when a == b == c, where both XOR differences are zero.
    return f"""lanes:
    xor r12d, r12d
    xor r13d, r13d
    mov r14d, 128
    call getchar
.lane_loop:
    mov r15d, eax
    call getchar
    mov ebx, eax
    mov r8, 0x00ff00ff00ff00ff
    mov r9, 0x8000800080008000
    mov r10, 0x0000ffff0000ffff
{widen('rbx')}
{widen('r15')}
    mov rax, r12
    or rax, r9
    sub rax, rbx
{mask('rax')}
    mov r11, r12
    xor r11, rbx
    and r11, rax
    mov rsi, r12
    xor rsi, r11
    xor r11, rbx
    mov rdx, r12
    add rdx, rbx
    mov rcx, r13
    add rcx, rcx
    add rcx, r13
    mov rax, rdx
    add rax, rsi
    or rax, r9
    sub rax, rcx
{mask('rax')}
    or rcx, r9
    sub rcx, rdx
    sub rcx, r11
{mask('rcx')}
    xor r11, r13
    and r11, rax
    xor rsi, r13
    and rsi, rcx
    xor r11, rsi
    xor r11, r13
    mov r13, rbx
    add r11, r15
    and r11, r8
    mov r12, r11
    mov rdi, r11
    shr rdi, 8
    or rdi, r11
    and rdi, r10
    mov rax, rdi
    shr rax, 16
    or edi, eax
    call putchar
    dec r14d
    jnz .lane_loop
    jmp finished"""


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
    # Keep the byte-level comparison in the same binary. In row mode the
    # decoder supplies the same live scanline pointers used by .uf_paeth_loop.
    dispatch = '''.uf_paeth:
    cmp dword [rel browser_rows], 0
    je .byte_mode
    mov rdi, rbx
    mov rsi, r14
    mov rdx, r15
    mov ecx, [rbp - 180]
    push rbp
    mov rbp, rsp
    and rsp, -16
    call browser_row
    mov rsp, rbp
    pop rbp
    jmp .unfilt_next_y
.byte_mode:
'''
    files['png'] = ('extern browser_rows, browser_row\n' +
                    files['png'].replace('.uf_paeth:\n', dispatch))
    # Use a second copy of the extracted predictor with local labels scoped
    # to the packed loop. r12 and r13 carry the left and upper-left pixels.
    packed = re.sub(r'\.(\w+)', r'.rgba_\1', paeth)
    # Unroll the four dependent channels, giving each predictor local labels.
    channel = '''    movzx r8d, r12b
    movzx r9d, bl
    movzx r10d, r13b
{predictor}
    add r11d, r15d
    shl r11d, 24
    shr r12d, 8
    or r12d, r11d
    shr r13d, 8
    shr ebx, 8
    shr r15d, 8
'''
    original = channel.format(predictor=packed + '.rgba_pa_add:')
    channels = ''.join(original.replace('.rgba_', f'.rgba{i}_') for i in range(4))
    # Paeth chooses the closest of a,b,c to a+b-c. The midpoints between
    # c and the two endpoints give thresholds for t = 3*c - a - b.
    # At either boundary the endpoint wins the tie over c.
    select = '''    mov eax, r8d
    mov esi, r9d
    cmp r8d, r9d
    cmovg eax, r9d
    cmovg esi, r8d
    mov edi, r10d
    add edi, r10d
    add edi, r10d
    sub edi, r8d
    sub edi, r9d
    mov r11d, r10d
    cmp edi, eax
    cmovle r11d, esi
    cmp edi, esi
    cmovge r11d, eax'''
    threshold = channel.format(predictor=select) * 4
    program = f''' .text
.globl main
main:
    xor r12d, r12d
    call getchar
    cmp eax, 10
    je lanes
    cmp eax, 6
    jae scalar_word
    cmp eax, 1
    je color
    cmp eax, 2
    je predictor
    cmp eax, 3
    je scanline
    cmp eax, 4
    je packed
    cmp eax, 5
    je fused
    call getchar
    mov edx, eax
tag_test:
{tags}
    xor eax, eax
    ret
.yes:
    mov eax, 1
    ret
scalar_word:
    mov r12d, 1
    movzx ecx, al
    shr eax, 8
    cmp ecx, 7
    je hex_nibble
    movzx edx, al
    jb tag_test
    xor r14d, r14d
    mov r8d, edx
    shr eax, 8
    movzx r9d, al
    shr eax, 8
    mov r10d, eax
    cmp ecx, 8
    je choose
{select}
    mov eax, r11d
    jmp scalar_result
color:
    call getchar
{hex_body}
{rgba_lanes()}
fused:
    xor r12d, r12d
    xor r13d, r13d
    mov r14d, 128
    call getchar
.exchange:
    mov r15d, eax
    call getchar
    mov ebx, eax
    mov edx, eax
{threshold}    mov r13d, edx
    mov edi, r12d
    call putchar
    dec r14d
    jnz .exchange
    jmp finished
packed:
    xor r12d, r12d
    xor r13d, r13d
    mov r14d, 128
.pixel:
    call getchar
    mov r15d, eax
    call getchar
    mov ebx, eax
    mov edx, eax
{channels}    mov r13d, edx
    mov edi, r12d
    call putchar
    dec r14d
    jnz .pixel
    jmp finished
scanline:
    xor r12d, r12d
    xor r13d, r13d
    mov r14d, 512
.next_byte:
    call getchar
    mov r15d, eax
    call getchar
    mov r9d, eax
    mov r8d, r12d
    shr r8d, 24
    mov r10d, r13d
    shr r10d, 24
    shl r13d, 8
    or r13d, r9d
    jmp choose
predictor:
    xor r14d, r14d
    call getchar
    mov r8d, eax
    call getchar
    mov r9d, eax
    call getchar
    mov r10d, eax
choose:
{paeth}
.pa_add:
    mov eax, r11d
    test r14d, r14d
    jz emit
    add eax, r15d
    and eax, 255
    shl r12d, 8
    or r12d, eax
    mov edi, eax
    call putchar
    dec r14d
    jnz .next_byte
    jmp finished
'''
    return program.replace('    ret\n', '    jmp emit\n') + '''emit:
    test r12d, r12d
    jnz scalar_result
    mov edi, eax
    call putchar
finished:
    xor eax, eax
scalar_result:
    ret
'''


def build(work, nasm_only):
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
    if nasm_only:
        text(reference.name, subprocess.check_output(['size', '-A', reference], text=True))
        return [reference]
    objects['typed'] = assemble('typed', (HERE / 'typed.asm').read_text())
    source = split(files, abi)
    for name in ('html', 'css', 'png'):
        objects[name] = assemble(name + '-zx', 'extern browser_scalar\n' + files[name])
    portable, image = work / 'blocks.asm', work / 'blocks.zx'
    portable.write_text(re.sub(r"'(.)'(?: - (\d+))?", lambda m: str(ord(m[1]) - int(m[2] or 0)), source))
    run('./ziran', 'build', portable, '--target', 'zx', '-o', image)
    portable.unlink()
    run('./ziran', 'build', image, '--target', 'asm', '-o', work / 'blocks.s')
    run('clang', '-c', work / 'blocks.s', '-o', work / 'blocks.o')
    # Resolve the checked, zero-argument typed body of this exact saved image.
    # The reassembled object and compiler object must export the same symbol.
    info = json.loads(subprocess.check_output(['./ziran', 'inspect', image, '--details'], cwd=ROOT))
    entries = [i for i, fn in enumerate(info['functionTable'])
               if fn['name'] == '__c_main' and not fn['parameters']]
    if len(info['modules']) != 1 or len(entries) != 1:
        raise ValueError('expected a single module with one scalar __c_main')
    symbols = subprocess.check_output(['nm', '--defined-only', work / 'blocks.o'], text=True)
    names = re.findall(rf' T (zx_tu_[0-9a-f]{{64}}_{entries[0]})$', symbols, re.M)
    if len(names) != 1:
        raise ValueError(f'expected one exported typed main, got {names}')
    host = work / 'host.o'
    run('clang', '-O2', '-DEMBED_ZX', '-DZIRAN_NATIVE', f'-DBROWSER_ENTRY="{names[0]}"',
        f'-DBROWSER_INDEX={entries[0]}', '-Isrc', '-c', HERE / 'browser.c', '-o', host)
    env = dict(os.environ, CC=str(HERE / 'measure-cc'), ASSEMBLIUM_CC=os.environ.get('CC', 'cc'),
               ASSEMBLIUM_OBJECT=str(work / 'blocks.o'), ASSEMBLIUM_PROGRAM=str(rebuilt),
               ASSEMBLIUM_SECTIONS=str(work / 'sections'),
               ASSEMBLIUM_BROWSER=os.pathsep.join(map(str, [host, *objects.values()])))
    run('./ziran', 'build', image, '--target', 'native', '-o', native, env=env)
    text('app.o', (work / 'sections').read_text())
    for path in (work / 'blocks.o', reference, native, rebuilt):
        text(path.name, subprocess.check_output(['size', '-A', path], text=True))
    return [reference, native, rebuilt]


# Counts for the pinned fixtures, including 62 RGBA rows of 512 bytes each.
CALLS = {'html': 69, 'css': 12, 'png': 62 * 512, 'png-row': 62}


def measure(paths, case):
    expected = None
    reference = (paths[0], case, 'direct')
    modes = [case, 'png-row'] if case == 'png' else [case]
    jobs = [reference] + [(path, mode, io) for mode in modes
                          for io in ('entry', 'bytes', 'memory', 'console') for path in paths[1:]]
    jobs[1:1] = [(path, case, 'word') for path in paths[1:]]
    if case == 'png':
        jobs[1:1] = [(path, case, 'word-select') for path in paths[1:]]
        for path in paths[1:]:
            for check in ('check-paeth', 'check-row-entry', 'check-lanes'):
                subprocess.run([path], cwd=ROOT, check=True, timeout=60, stdin=subprocess.DEVNULL,
                               env=dict(os.environ, BROWSER_CASE='png-row', BROWSER_IO=check))
                print(path.name, check, 'verified all 16,777,216 Paeth triples',
                      'in each of four lanes' if check == 'check-lanes' else '', flush=True)
        # Keep the fastest paths together as the order rotates.
        jobs[1:1] = [(path, 'png-row', io) for io in ('typed', 'fused', 'fused-entry', 'lanes', 'pixels') for path in paths[1:]]
    samples = {job: [] for job in jobs}
    for i in range(12):
        offset = i % len(jobs)
        for path, mode, io in jobs[offset:] + jobs[:offset]:
            proc = subprocess.run([path], cwd=ROOT, env=dict(os.environ, BROWSER_CASE=mode, BROWSER_IO=io),
                                  stdin=subprocess.DEVNULL, capture_output=True, timeout=60)
            if proc.returncode or not proc.stdout:
                raise ValueError((mode, path.name, proc.returncode, proc.stderr[:500]))
            elapsed, count, calls = map(int, proc.stderr.split())
            if expected is None:
                expected = proc.stdout
                if hashlib.sha256(expected).hexdigest() != OUTPUTS[case]:
                    raise ValueError(f'{case} reference output changed')
                print(case, len(expected), 'verified bytes', flush=True)
            required = 0 if path == paths[0] else CALLS[mode] * (count + 1)
            if calls != required:
                raise ValueError(f'{mode}: expected {required} ZX calls, got {calls}')
            if proc.stdout != expected:
                raise ValueError(f'{mode}: {path.name} output differs from NASM')
            if i:
                samples[path, mode, io].append(elapsed / count / 1000)
    for (path, mode, io), times in samples.items():
        cost = ''
        if path != paths[0]:
            # Pair each run with its reference in the same round. This includes
            # the replacement block itself as well as crossing the runtime.
            delta = statistics.median(t - ref for t, ref in zip(times, samples[reference]))
            cost = f', {CALLS[mode]} calls, {1000 * delta / CALLS[mode]:+.1f} ns/block vs NASM'
            if io in ('pixels', 'typed', 'fused', 'fused-entry', 'lanes'):
                relative = statistics.median(t / ref for t, ref in zip(times, samples[reference]))
                cost += f', {relative:.3f}x NASM time'
                ratios = [a / b for a, b in zip(samples[path, mode, 'memory'], times)]
                cost += f', {statistics.median(ratios):.2f}x vs byte-stream rows'
                if io in ('fused', 'fused-entry', 'lanes'):
                    baseline = {'fused': 'typed', 'fused-entry': 'fused', 'lanes': 'fused-entry'}[io]
                    speedup = statistics.median(a / b for a, b in zip(samples[path, mode, baseline], times))
                    cost += f', {speedup:.3f}x speedup vs {baseline}'
            elif mode == 'png-row':
                ratios = [byte / row for byte, row in zip(samples[path, 'png', io], times)]
                cost += f', {statistics.median(ratios):.2f}x speedup vs byte calls'
            if io in ('memory', 'bytes', 'entry', 'word', 'word-select'):
                baseline = {'word-select': 'word', 'word': 'entry', 'entry': 'bytes',
                            'bytes': 'memory', 'memory': 'console'}[io]
                ratios = [a / b for a, b in zip(samples[path, mode, baseline], times)]
                cost += f', {statistics.median(ratios):.2f}x vs {baseline}'
                if io in ('word-select', 'word', 'entry', 'bytes'):
                    relative = statistics.median(t / ref for t, ref in zip(times, samples[reference]))
                    cost += f', {relative:.3f}x NASM time'
        print(mode, path.name, io, f'{statistics.median(times):.3f} us/operation{cost}', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--nasm-only', action='store_true',
                        help='run the original Assemblium code directly without building ZX')
    parser.add_argument('--png-only', action='store_true',
                        help='time only PNG decoding, including all scanline transports')
    args = parser.parse_args()
    for name, digest in INPUTS.items():
        if hashlib.sha256((ROOT / name).read_bytes()).hexdigest() != digest:
            raise ValueError(name)
    with tempfile.TemporaryDirectory(dir=HERE) as tmp:
        paths = build(Path(tmp), args.nasm_only)
        # All timed children inherit the same CPU from the allowed set.
        cpu = min(os.sched_getaffinity(0))
        os.sched_setaffinity(0, {cpu})
        print('benchmark CPU', cpu, flush=True)
        for path in paths[1:]:
            subprocess.run([path], cwd=ROOT, check=True, timeout=60, stdin=subprocess.DEVNULL,
                           env=dict(os.environ, BROWSER_CASE='html', BROWSER_IO='check-word'))
            print(path.name, 'verified scalar words for all tag bytes, hex bytes and Paeth triples',
                  flush=True)
        for case in (('png',) if args.png_only else ('html', 'css', 'png')):
            measure(paths, case)
