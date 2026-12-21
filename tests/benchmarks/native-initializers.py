#!/usr/bin/env python3
"""Measure the production native path on a large C data initializer.

Run before rebuilding the compiler, then again after rebuilding. All scratch
is retired; JSON on stdout records image identity, optimized compile time,
LLVM pass timings, code size and checked native execution.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import resource
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--entries', type=int, default=256)
    parser.add_argument('--rounds', type=int, default=3)
    parser.add_argument('--label', default='current')
    parser.add_argument('--target', default='armv7a-linux-androideabi21')
    parser.add_argument('--image', type=Path, help='Reuse an image, or save the initial image here')
    args = parser.parse_args()
    assert 1 <= args.entries <= 8192 and 1 <= args.rounds <= 5
    with tempfile.TemporaryDirectory(prefix='ziran-native-init-') as directory:
        work = Path(directory)
        env = dict(os.environ, TMPDIR=directory, ZIRAN_ROOT=str(ROOT))
        def run(command, timeout=300):
            done = subprocess.run(list(map(str, command)), cwd=work, env=env,
                                  capture_output=True, text=True, timeout=timeout)
            if done.returncode:
                raise RuntimeError(done.stdout[-2000:] + done.stderr[-4000:])
            return done
        source = work / 'initializer.c'
        source.write_text('#include <ziran_value.h>\n'
                          'struct Entry { const char *text; unsigned value; };\n'
                          'static struct Entry entries[] = {\n' +
                          ''.join('{"entry-%04d", %du},\n' % (i, i * 17 + 3)
                                  for i in range(args.entries)) +
                          '};\nint main(void) {\nunsigned total = 0;\n'
                          'for (unsigned i = 0; i < ' + str(args.entries) + '; i++)\n'
                          'total += entries[i].value + (unsigned)entries[i].text[0];\n'
                          'zxv_print(zxv_number(total));\nreturn 0;\n}\n')
        image, ir, obj, native = (work / n for n in ('app.zx', 'app.ll', 'app.o', 'app'))
        saved_image = args.image.resolve() if args.image else None
        if saved_image and saved_image.exists():
            image.write_bytes(saved_image.read_bytes())
        else:
            run([COMPILER, 'encode', source.name, '-o', image.name])
            if saved_image:
                saved_image.write_bytes(image.read_bytes())
        start = time.monotonic()
        run([COMPILER, 'emit-native', image, '--functions-only', '-o', ir])
        emit_seconds = time.monotonic() - start
        text = ir.read_text()
        blocks = re.split(r'\n[^\s;][^\n]*:\n|\n}\n', text)
        times, reports, rss = [], [], []
        for _ in range(args.rounds):
            start = time.monotonic()
            done = run([os.environ.get('ZIRAN_CLANG', 'clang-19'),
                        '--target=' + args.target, '-O2',
                        '-Wno-override-module', '-ftime-report', '-c', ir, '-o', obj])
            times.append(time.monotonic() - start)
            rss.append(resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)
            reports.append('\n'.join(line for line in done.stderr.splitlines()
                                     if re.search('DAG|Scheduling|Instruction Selection|Total Execution|Constant Island|Branch', line)))
        run([COMPILER, 'build', image, '--target', 'native', '-o', native])
        expected = str(sum(i * 17 + 3 + ord('e') for i in range(args.entries)))
        runtime = []
        for _ in range(5):
            start = time.monotonic()
            assert run([native]).stdout.strip() == expected
            runtime.append(time.monotonic() - start)
        print(json.dumps(dict(label=args.label, entries=args.entries, target=args.target,
                              image_sha256=hashlib.sha256(image.read_bytes()).hexdigest(),
                              compiler_sha256=hashlib.sha256(COMPILER.read_bytes()).hexdigest(),
                              clang=run([os.environ.get('ZIRAN_CLANG', 'clang-19'), '--version']).stdout.splitlines()[0],
                              image_bytes=image.stat().st_size, ir_bytes=ir.stat().st_size,
                              helpers=len(re.findall('define internal void @zx_init_', text)),
                              max_block_lines=max(b.count('\n') for b in blocks),
                              optnone='optnone' in text, optsize='optsize' in text,
                              compile_seconds=times, compile_median=statistics.median(times),
                              emit_seconds=emit_seconds,
                              object_bytes=obj.stat().st_size,
                              compile_children_peak_rss_kib=max(rss),
                              execution=expected, runtime_median=statistics.median(runtime),
                              phase_reports=reports), indent=2))


if __name__ == '__main__':
    main()
