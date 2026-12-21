#!/usr/bin/env python3
"""Bounded diagnostic for the boxed native initializer's LLVM block shape.

This isolates the repeated frame-store/copy/host-call shape. It is preparation
evidence, not a substitute for production-emitter before/after validation.
Every compile is serial, low priority, limited to six CPU seconds and 1 GiB.
"""
import argparse
import json
import os
from pathlib import Path
import re
import resource
import subprocess
import tempfile
import time

NDK = Path.home() / 'Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/clang'
PARAMS = 'ptr %ctx, ptr %regs, ptr %args, ptr %locals, i32 %argc'
PREFIX = '''%Value = type {i32, double}
declare void @consume(ptr, ptr, i32)
define internal void @zx_value_copy(ptr %d, ptr %a) alwaysinline {
  %t = load i32, ptr %a
  store i32 %t, ptr %d
  %ap = getelementptr %Value, ptr %a, i32 0, i32 1
  %dp = getelementptr %Value, ptr %d, i32 0, i32 1
  %p = load i64, ptr %ap
  store i64 %p, ptr %dp
  ret void
}
'''
HARNESS = '''#include <stdint.h>
#include <stdio.h>
struct Value { uint32_t tag; double value; };
extern int run(void *, void *, void *, void *, int);
void consume(uint64_t *sum, struct Value *regs, uint32_t slot) {
  *sum += (uint64_t)regs[slot].value + regs[slot].tag;
}
int main(void) {
  struct Value regs[13] = {0};
  uint64_t sum = 0;
  for (unsigned i = 0; i < 64; i++) run(&sum, regs, 0, 0, 0);
  printf("%llu\\n", (unsigned long long)sum);
  return 0;
}
'''


def limits():
    os.nice(15)
    resource.setrlimit(resource.RLIMIT_CPU, (6, 6))
    resource.setrlimit(resource.RLIMIT_AS, (1024 ** 3, 1024 ** 3))


def emitted(units, split, optnone):
    attribute = 'noinline optnone' if optnone else 'noinline'
    pieces = []
    for begin in range(0, units, 128 if split else units):
        lines = []
        for i in range(begin, min(units, begin + (128 if split else units))):
            lines += [f'  %a{i} = getelementptr %Value, ptr %regs, i32 0',
                      f'  %v{i} = uitofp i32 {i} to double',
                      f'  %b{i} = insertvalue %Value {{i32 1, double 0.0}}, double %v{i}, 1',
                      f'  store %Value %b{i}, ptr %a{i}',
                      f'  %d{i} = getelementptr %Value, ptr %regs, i32 1',
                      f'  call void @zx_value_copy(ptr %d{i}, ptr %a{i})',
                      '  call void @consume(ptr %ctx, ptr %regs, i32 1)']
        if split:
            pieces.append(f'define internal void @part{begin}({PARAMS}) {attribute} {{\n' +
                          '\n'.join(lines) + '\n  ret void\n}\n')
        else:
            pieces.append(f'define i32 @run({PARAMS}) {attribute} {{\n' +
                          '\n'.join(lines) + '\n  ret i32 0\n}\n')
    if split:
        calls = ''.join(f'  call void @part{i}({PARAMS})\n' for i in range(0, units, 128))
        pieces.append(f'define i32 @run({PARAMS}) noinline {{\n' + calls + '  ret i32 0\n}\n')
    return PREFIX + ''.join(pieces)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--units', type=int, default=2048)
    args = parser.parse_args()
    assert 1 <= args.units <= 8192
    rows = []
    with tempfile.TemporaryDirectory(prefix='native-block-shape-', dir=os.environ['TMPDIR']) as directory:
        work = Path(directory)
        harness = work / 'harness.c'
        harness.write_text(HARNESS)
        for split, optnone in ((False, True), (False, False), (True, False)):
            ir = work / 'shape.ll'
            ir.write_text(emitted(args.units, split, optnone))
            command = [str(NDK), '--target=armv7a-linux-androideabi21', '-O2', '-fPIC',
                       '-Wno-override-module', '-ftime-report', '-mllvm', '-debug-pass=Executions',
                       '-c', str(ir), '-o', str(work / 'shape.o')]
            start = time.monotonic()
            done = subprocess.run(command, capture_output=True, text=True, timeout=9, preexec_fn=limits)
            row = dict(split=split, optnone=optnone, units=args.units,
                       elapsed=time.monotonic() - start, returncode=done.returncode,
                       input_bytes=ir.stat().st_size)
            row['phases'] = [line for line in done.stderr.splitlines()
                             if re.search('ARM Instruction Selection|DAG|Constant Island|Total Execution Time', line)
                             and not line.startswith('[')]
            if done.returncode:
                row['failure_tail'] = done.stderr[-1600:]
            else:
                exe = work / 'shape'
                subprocess.run(['clang-19', '-O2', '-Wno-override-module', str(ir), str(harness),
                                '-o', str(exe)], check=True, capture_output=True, timeout=9, preexec_fn=limits)
                start = time.monotonic()
                result = subprocess.run([exe], check=True, capture_output=True, text=True, timeout=3)
                row['execution_seconds'] = time.monotonic() - start
                row['execution'] = result.stdout.strip()
                assert result.stdout.strip() == str(64 * args.units * (args.units + 1) // 2)
            rows.append(row)
    print(json.dumps(rows, indent=2))


if __name__ == '__main__':
    main()
