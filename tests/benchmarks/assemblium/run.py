"""Compare Assemblium's CSS hex decoder with its saved ZX translation."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import statistics
import subprocess
import tempfile
import time
from urllib.request import urlopen

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
PIN = '67c98aa08a0b9a313a447895b96bc55201c1e301'
URL = f'https://raw.githubusercontent.com/abedelez/assemblium/{PIN}/src/dom/css.asm'
SHA256 = '7266d1e8870f4bd6c5a5ae497ea41f2ee2d3c09f263c5f67117203ca865bfc05'
ITERATIONS = 2**22


def extract():
    digest = hashlib.sha256()
    lines = []
    with urlopen(URL, timeout=30) as stream:
        for line in stream:
            digest.update(line)
            if line.strip() == b'hex_nibble:' or (lines and lines[-1].strip()):
                lines.append(line)
    if digest.hexdigest() != SHA256:
        raise ValueError('Assemblium css.asm SHA-256 mismatch')
    return b''.join(lines).decode('ascii')


CHECK = """main:
    push r12
    xor r12d, r12d
.next:
    mov eax, r12d
    call hex_nibble
    mov edi, eax
    call putchar
    inc r12d
    cmp r12d, 256
    jb .next
    pop r12
    xor eax, eax
    ret
"""


def program(body, nasm, check):
    if nasm:
        header = 'section .text\nglobal main\nextern putchar\n'
    else:
        header = '.text\n.globl main\n'
        # Resolve NASM character constants for the portable Intel parser.
        body = re.sub(r"'(.)'( - 10)?", lambda m: str(ord(m[1]) - (10 if m[2] else 0)), body)
    if check:
        return header + CHECK + body
    return header + f'''main:
    push r12
    xor r12d, r12d
    xor r8d, r8d
.again:
    mov eax, r8d
    call hex_nibble
    imul r12d, r12d, 33
    add r12d, eax
    inc r8d
    cmp r8d, {ITERATIONS}
    jb .again
    mov edi, r12d
    call putchar
    shr r12d, 8
    mov edi, r12d
    call putchar
    shr r12d, 8
    mov edi, r12d
    call putchar
    shr r12d, 8
    mov edi, r12d
    call putchar
    pop r12
    xor eax, eax
    ret
''' + body


def run(*args, env=None):
    subprocess.run(args, cwd=ROOT, check=True, env=env)


def text(name, sizes):
    # LLVM can give each function its own .text.* section.
    size = sum(int(n) for n in re.findall(r'^\.text(?:\.\S+)?\s+(\d+)', sizes, re.M))
    if not size:
        raise ValueError(f'{name} has no code')
    print(f'{name} .text {size} bytes', flush=True)


def measure(paths, table):
    expected = 0
    for i in range(ITERATIONS):
        expected = (expected * 33 + table[i & 255]) & 0xffffffff
    samples = {p: [] for p in paths}
    for n in range(12):
        for path in paths[::(-1 if n % 2 else 1)]:
            start = time.perf_counter_ns()
            actual = subprocess.check_output([path], timeout=60)
            elapsed = time.perf_counter_ns() - start
            if actual != expected.to_bytes(4, 'little'):
                raise ValueError(f'{path.name}: {actual!r} != {expected:08x} (little endian)')
            if n:
                samples[path].append(elapsed / 1e6)
    print(f'{ITERATIONS} calls, checksum {expected:08x}')
    for path, values in samples.items():
        print(f'{path.name} median {statistics.median(values):.3f} ms, n={len(values)}', flush=True)


def build(work, body, check, export):
    original, portable = work / 'original.asm', work / 'portable.asm'
    obj, image = work / 'original.o', work / 'portable.zx'
    reference, native = work / 'nasm', work / 'native'
    original.write_text(program(body, True, check))
    portable.write_text(program(body, False, check))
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
        run('./ziran', 'zx2asm', image, '-o', assembly)
        run('clang', '-c', assembly, '-o', rebuilt)
        env.update(ASSEMBLIUM_OBJECT=str(rebuilt), ASSEMBLIUM_PROGRAM=str(executable))
        paths.append(executable)
    run('./ziran', 'build', image, '--target', 'native', '-o', native, env=env)
    if not check:
        text('app.o', sections.read_text())
        print(f'ZX image {image.stat().st_size} bytes')
        for path in [obj, *paths] + ([rebuilt] if export else []):
            text(path.name, subprocess.check_output(['size', '-A', path], text=True))
    return paths


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--baseline', action='store_true', help='only compare NASM and native')
    args = parser.parse_args()
    body = extract()
    with tempfile.TemporaryDirectory(dir=HERE) as tmp:
        work = Path(tmp)
        digits = b'0123456789abcdef'
        table = [digits.find(bytes([i]).lower()) for i in range(256)]
        for path in build(work, body, check=True, export=not args.baseline):
            actual = subprocess.check_output([path], timeout=60)
            if actual != bytes(value & 255 for value in table):
                raise ValueError(f'{path.name} failed exhaustive byte check')
        print('All 256 inputs matched for every executable')
        measure(build(work, body, check=False, export=not args.baseline), table)


if __name__ == '__main__':
    main()
