"""Compare Assemblium scalar routines with their saved ZX translations."""
import argparse
import math
import sys
sys.dont_write_bytecode = True
import os
from pathlib import Path
import re
import statistics
import subprocess
import tempfile
import time
from sources import fetch

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
CASES = {
    'tab-width': ('src/render/layout.asm', 'chrome_tab_width'),
    'round-inset': ('src/render/fb.asm', '_fb_round_inset'),
    'floor': ('src/render/ttf.asm', '_ttf_floor'),
    'ceil': ('src/render/ttf.asm', '_ttf_ceil'),
    'css': ('src/dom/css.asm', 'hex_nibble'),
    'base64': ('src/dom/html.asm', '_b64_val'),
    'framebuffer': ('src/render/fb.asm', '_fb_byte_to_cp'),
    'png': ('src/render/png.asm', '_png_bitrev'),
    'paeth': ('src/render/layout.asm', 'lay_paeth'),
    'opacity': ('src/render/layout.asm', 'lay_blend_opacity'),
    'median': ('src/render/h264.asm', 'h264_median3'),
    'min-ref': ('src/render/h264.asm', 'h264_min_pos_ref'),
    'vp8': ('src/render/vp8.asm', 'vp8_clamp_qidx'),
    'regex': ('src/js/regex.asm', 're_decode_esc_char'),
    'ulaw': ('src/render/audio_dec.asm', 'g711_ulaw_to_s16'),
    'alaw': ('src/render/audio_dec.asm', 'g711_alaw_to_s16'),
    'ident-start': ('src/js/vm.asm', 'is_ident_start'),
    'ident-char': ('src/js/vm.asm', 'is_ident_char'),
    'ttf-byte': ('src/render/ttf.asm', '_ttf_map_byte'),
    'ttf-size': ('src/render/ttf.asm', '_ttf_clamp_px'),
    'rtl': ('src/render/ttf.asm', '_ttf_is_rtl'),
    'neutral': ('src/render/ttf.asm', '_ttf_is_bidi_neutral'),
    'vp8-encode': ('src/net/vp8_enc.asm', 'vp8e_clamp_u8'),
}
LIMITS = {'tab-width': 65536, 'round-inset': 8192, 'floor': 4096, 'ceil': 4096,
          'png': 2048, 'paeth': 4096, 'opacity': 65536, 'median': 32768,
          'min-ref': 32768, 'vp8': 512, 'vp8-encode': 1024,
          'ttf-size': 512, 'rtl': 65536, 'neutral': 65536}
SHORT = 2**22
LONG = 8 * SHORT


def counts(case):
    # Complete G.711 sweeps cancel to zero at both power-of-two counts.
    # End at distinct partial sweeps so a silent decoder cannot pass timing.
    return (SHORT + 17, LONG + 31) if case in ('ulaw', 'alaw') else (SHORT, LONG)


def reference(case, i):
    if case == 'tab-width':
        tabs, width = divmod(i, 4096)
        return min(210, max(64, (width - 60) // max(1, tabs - 1)))
    if case == 'round-inset':
        radius, row = divmod(i, 128)
        edge = min(row, 127 - row)
        if edge >= radius:
            return 0
        span = math.isqrt((2 * radius)**2 - (2 * (radius - edge) - 1)**2)
        return (2 * radius - span) // 2
    if case in ('floor', 'ceil'):
        value = (i - 2048) / 16
        return math.floor(value) if case == 'floor' else math.ceil(value)
    if case == 'css':
        return '0123456789abcdef'.find(chr(i + 32 if 65 <= i <= 70 else i))
    if case == 'base64':
        alphabet = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
        return {'=': -2, '-': 62, '_': 63}.get(chr(i), alphabet.find(chr(i)))
    if case in ('framebuffer', 'ttf-byte'):
        if 32 <= i <= 126 or i >= 160:
            return i
        return {128: 0x20ac, 149: 0x2022, 150: 0x2013, 151: 0x2014}.get(i, 32)
    if case in ('ident-start', 'ident-char'):
        start = chr(i).isascii() and (chr(i).isalpha() or chr(i) in '_$')
        return int(start or (case == 'ident-char' and 48 <= i <= 57))
    if case == 'ulaw':
        segment, mantissa = divmod(127 - (i & 127), 16)
        sample = (132 + 8 * mantissa) * 2**segment - 132
        return sample if i >= 128 else -sample
    if case == 'alaw':
        segment, mantissa = divmod((i & 127) ^ 0x55, 16)
        sample = (2 * mantissa + 1) * 8
        if segment:
            sample = (sample + 256) * 2**(segment - 1)
        return sample if i >= 128 else -sample
    if case == 'rtl':
        return int(0x590 <= i <= 0x65f or 0x66a <= i <= 0x6ff or
                   0xfb50 <= i <= 0xfdff or 0xfe70 <= i <= 0xfeff)
    if case == 'neutral':
        return int(i == 160 or (32 <= i <= 126 and not chr(i).isalnum()))
    if case == 'ttf-size':
        return min(72, max(10, i - 256))
    if case == 'vp8-encode':
        return min(255, max(0, i - 512))
    if case == 'regex':
        return dict(zip(b'nrtfv', b'\n\r\t\f\v')).get(i, i)
    if case == 'vp8':
        return min(127, max(0, i - 256))
    if case == 'opacity':
        opacity, alpha = divmod(i, 256)
        if 0 < opacity < 255:
            alpha = (alpha * opacity + 128) // 256
        return (alpha << 24) | 0x123456
    if case == 'paeth':
        a, b, c = (17 * ((i >> shift) & 15) for shift in (0, 4, 8))
        return min((a, b, c), key=lambda x: abs(a + b - c - x))
    if case in ('median', 'min-ref'):
        values = [9 * ((i >> shift) & 31) - 9 for shift in (0, 5, 10)]
        if case == 'median':
            return sorted(values)[1]
        return min((x for x in values if 0 <= x < 127), default=-1)
    width = (5, 7, 8, 9)[i >> 9]
    return int(f'{i & 511:09b}'[::-1][:width], 2)


def program(case, body, nasm, count):
    label = CASES[case][1]
    if nasm:
        header = 'section .text\nglobal main\nextern putchar\n'
    else:
        header = '.text\n.globl main\n'
        body = re.sub(r"'(.)'(?: - (\d+))?",
                      lambda m: str(ord(m[1]) - int(m[2] or 0)), body)
        body = re.sub(r';.*', '', body)
        # NASM scopes dot labels under each non-local label. The portable
        # parser has one namespace, including both JS identifier helpers.
        routines = re.split(r'(?=^\w+:)', body, flags=re.M)
        body = ''.join(re.sub(r'\.(\w+)', section.partition(':')[0] + r'_\1', section)
                       for section in routines if section)
    check = count is None
    # lay_paeth uses r8-r10 as scratch. None of the selected bodies writes r11.
    counter = 'r11d' if case == 'paeth' else 'r8d'
    index = 'r12d' if check else counter
    edi_cases = ('framebuffer', 'ttf-byte', 'ttf-size', 'rtl', 'neutral', 'ulaw', 'alaw')
    dest = 'edi' if case in edi_cases else 'eax'
    setup = f'mov {dest}, {index}'
    if case == 'tab-width':
        setup = f'''mov edi, {index}
    and edi, 4095
    mov esi, {index}
    shr esi, 12
    and esi, 15
    dec esi'''
    elif case == 'round-inset':
        setup = f'''mov edi, {index}
    and edi, 127
    mov esi, 128
    mov edx, {index}
    shr edx, 7
    and edx, 63'''
    elif case in ('floor', 'ceil'):
        setup += '''
    and eax, 4095
    sub eax, 2048
    cvtsi2sd xmm0, eax
    mov ecx, 16
    cvtsi2sd xmm2, ecx
    divsd xmm0, xmm2'''
    elif case == 'png':
        setup += f'\n    mov ecx, {index}\n    shr ecx, 9\n    and ecx, 3\n    add ecx, 5'
        setup += "\n    cmp ecx, 5\n    je .width\n    inc ecx\n.width:"
    elif case in ('paeth', 'median', 'min-ref'):
        bits, scale = (4, 17) if case == 'paeth' else (5, 9)
        args = []
        for k, reg in enumerate(('edi', 'esi', 'edx')):
            args.append(f'mov {reg}, {index}')
            if k:
                args.append(f'shr {reg}, {k * bits}')
            args.extend([f'and {reg}, {2**bits - 1}', f'imul {reg}, {reg}, {scale}'])
            if case != 'paeth':
                args.append(f'sub {reg}, 9')
        setup = '\n    '.join(args)
    elif case == 'opacity':
        setup += f'\n    shl eax, 24\n    or eax, 0x123456\n    mov ecx, {index}\n    shl ecx, 16'
    elif case in ('vp8', 'vp8-encode', 'ttf-size'):
        size = LIMITS[case]
        setup += f'\n    and {dest}, {size - 1}\n    sub {dest}, {size // 2}'
    elif case in ('rtl', 'neutral'):
        setup += '\n    and edi, 65535'
    elif case == 'regex':
        setup += '\n    and eax, 255'
    if check:
        # Preserve the complete signed or Unicode result across libc calls.
        limit = LIMITS.get(case, 256)
        save = '    push r13\n    push r14\n'
        loop = f"""    mov r13d, eax
    mov r14d, 4
.byte:
    mov edi, r13d
    call putchar
    shr r13d, 8
    dec r14d
    jnz .byte
    inc r12d
    cmp r12d, {limit}
    jb .again
    pop r14
    pop r13"""
    else:
        save = f'    xor {counter}, {counter}\n'
        # A sentinel above the 32-bit sum bounds one shared output call site.
        loop = f"""    imul r12d, r12d, 33
    add r12d, eax
    inc {counter}
    cmp {counter}, {count}
    jb .again
    mov eax, 1
    shl rax, 32
    or r12, rax
.byte:
    mov edi, r12d
    call putchar
    shr r12, 8
    cmp r12, 1
    jne .byte"""
    return header + f"""main:
    push r12
{save}    xor r12d, r12d
.again:
    {setup}
    call {label}
{loop}
    pop r12
    xor eax, eax
    ret
""" + body


def run(*args, env=None):
    subprocess.run(args, cwd=ROOT, check=True, env=env)


def text(name, sizes):
    # LLVM can give each function its own .text.* section.
    size = sum(int(n) for n in re.findall(r'^\.text(?:\.\S+)?\s+(\d+)', sizes, re.M))
    if not size:
        raise ValueError(f'{name} has no code')
    print(f'{name} .text {size} bytes', flush=True)


def checksum(table, count):
    # Compose the affine update of one complete sweep, then repeat it.
    mask = 0xffffffff
    offset = 0
    for value in table:
        offset = (offset * 33 + value) & mask
    scale = pow(33, len(table), mask + 1)
    result = 0
    for _ in range(count // len(table)):
        result = (result * scale + offset) & mask
    for value in table[:count % len(table)]:
        result = (result * 33 + value) & mask
    return result.to_bytes(4, 'little')


def measure(short, long, table, lengths):
    first, last = lengths
    expected = {n: checksum(table, n) for n in lengths}
    samples = {p.name: [] for p in short}
    pairs = list(zip(short, long, strict=True))
    for n in range(12):
        for pair in pairs[n % len(pairs):] + pairs[:n % len(pairs)]:
            times = {}
            jobs = list(zip(pair, lengths))
            for path, count in jobs[::-1] if n % 2 else jobs:
                start = time.perf_counter_ns()
                actual = subprocess.check_output([path], timeout=60)
                times[count] = time.perf_counter_ns() - start
                if actual != expected[count]:
                    raise ValueError(f'{path}: {actual!r} != {expected[count]!r}')
            if n:
                samples[path.name].append((times[first], times[last]))
    for count, value in expected.items():
        print(f"{count} calls, checksum {int.from_bytes(value, 'little'):08x}")
    for name, values in samples.items():
        short_ms, long_ms = (statistics.median(col) / 1e6 for col in zip(*values))
        delta = statistics.median(b - a for a, b in values) / (last - first)
        print(f'{name} medians {short_ms:.3f} ms / {long_ms:.3f} ms, '
              f'paired {delta:.3f} ns/call, n={len(values)}', flush=True)


def build(work, case, body, count, export):
    work.mkdir()
    original, portable = work / 'original.asm', work / 'portable.asm'
    obj, image = work / 'original.o', work / 'portable.zx'
    reference, native = work / 'nasm', work / 'native'
    original.write_text(program(case, body, True, count))
    portable.write_text(program(case, body, False, count))
    run('nasm', '-felf64', original, '-o', obj)
    run('clang', '-no-pie', '-Wl,-z,noexecstack', obj, '-o', reference)
    run('./ziran', 'build', portable, '--target', 'zx', '-o', image)
    portable.unlink()
    sections = work / 'sections'
    sections.unlink(missing_ok=True)
    env = dict(os.environ, CC=str(HERE / 'measure-cc'),
               ASSEMBLIUM_CC=os.environ.get('CC', 'cc'), ASSEMBLIUM_SECTIONS=str(sections))
    paths = [reference, native]
    if export:
        assembly, rebuilt = work / 'output.s', work / 'output.o'
        executable = work / 'reassembled'
        executable.unlink(missing_ok=True)
        run('./ziran', 'build', image, '--target', 'asm', '-o', assembly)
        run('clang', '-c', assembly, '-o', rebuilt)
        env.update(ASSEMBLIUM_OBJECT=str(rebuilt), ASSEMBLIUM_PROGRAM=str(executable))
        paths.append(executable)
    run('./ziran', 'build', image, '--target', 'native', '-o', native, env=env)
    if count == counts(case)[0]:
        text('app.o', sections.read_text())
        print(f'ZX image {image.stat().st_size} bytes')
        for path in [obj, *paths] + ([rebuilt] if export else []):
            text(path.name, subprocess.check_output(['size', '-A', path], text=True))
    return paths


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--baseline', action='store_true', help='only compare NASM and native')
    parser.add_argument('--check-only', action='store_true', help='verify outputs without timing')
    parser.add_argument('--case', choices=CASES, action='append')
    args = parser.parse_args()
    for case in args.case or CASES:
        path, label = CASES[case]
        print(f'\n{case} ({label})', flush=True)
        body = fetch(path, label).decode('ascii')
        if case == 'ident-char':
            # The digit test tail-jumps to the identifier-start predicate.
            body += fetch(path, 'is_ident_start').decode('ascii')
        with tempfile.TemporaryDirectory(dir=HERE) as tmp:
            def compile_case(count):
                return build(Path(tmp) / str(count), case, body, count, not args.baseline)

            table = [reference(case, i) for i in range(LIMITS.get(case, 256))]
            expected = b''.join((v & 0xffffffff).to_bytes(4, 'little') for v in table)
            for binary in compile_case(None):
                actual = subprocess.check_output([binary], timeout=60)
                if actual != expected:
                    raise ValueError(f'{binary} failed exhaustive check')
            print(f'All {len(table)} results matched for every executable')
            if not args.check_only:
                lengths = counts(case)
                measure(compile_case(lengths[0]), compile_case(lengths[1]), table, lengths)


if __name__ == '__main__':
    main()
