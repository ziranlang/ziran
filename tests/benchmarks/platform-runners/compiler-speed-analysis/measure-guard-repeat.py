"""Bounded direct-compiler control for repeatedly included guarded declarations."""
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[4]
COMPILER = ROOT / 'build/ziran-compile'
DESTINATION = Path(__file__).with_name('header-guard-repeat.json')
assert not DESTINATION.exists()
identity = hashlib.sha256(COMPILER.read_bytes()).hexdigest()
rows = []
with tempfile.TemporaryDirectory(prefix='guard-repeat-', dir=os.environ.get('TMPDIR')) as folder:
    scratch = Path(folder)
    header = '#ifndef REPEATED\n#define REPEATED\n' + ''.join(
        f'enum {{ name_{i} = {i} }};\n' for i in range(512)) + '#endif\n'
    source = '#include "repeat.h"\n' * 256 + 'int main(void) { return name_0; }\n'
    (scratch / 'repeat.h').write_text(header)
    entry = scratch / 'main.c'
    entry.write_text(source)
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(scratch / 'cache'),
               ZIRAN_COMPILER_PROFILE='0')
    expected = None
    for repetition in range(33):
        for enabled in ([0, 1] if repetition % 2 == 0 else [1, 0]):
            output = scratch / f'image-{enabled}.zx'
            start = time.perf_counter_ns()
            child = subprocess.Popen(['timeout', '45', str(COMPILER), 'build', str(entry),
                                      '-o', str(output)], cwd=ROOT,
                                     env=dict(env, ZIRAN_C99_HEADER_GUARDS=str(enabled)),
                                     stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
            diagnostic = child.stderr.read()
            _, status, usage = os.wait4(child.pid, 0)
            child.returncode = os.waitstatus_to_exitcode(status)
            elapsed = time.perf_counter_ns() - start
            assert not child.returncode and not diagnostic, diagnostic
            digest = hashlib.sha256(output.read_bytes()).hexdigest()
            expected = expected or digest
            assert digest == expected
            if repetition:
                rows.append(dict(repetition=repetition, enabled=enabled, wall_ms=elapsed / 1e6,
                                 cpu_ms=(usage.ru_utime + usage.ru_stime) * 1000,
                                 largest_child_rss_kib=usage.ru_maxrss, sha256=digest))
    subprocess.run([str(COMPILER), 'inspect', str(output)], env=env,
                   stdout=subprocess.DEVNULL, check=True, timeout=45)
    subprocess.run([str(COMPILER), 'run', str(output)], env=env, check=True, timeout=45)
assert hashlib.sha256(COMPILER.read_bytes()).hexdigest() == identity
result = dict(compiler_sha256=identity, rows=rows, source=source, header=header,
              valid=True, note='Synthetic guard stress; not an application speedup')
DESTINATION.write_text(json.dumps(result, indent=2) + '\n')
for enabled in (0, 1):
    selected = [r for r in rows if r['enabled'] == enabled]
    print(enabled, 'wall median ms', statistics.median(r['wall_ms'] for r in selected),
          'CPU median ms', statistics.median(r['cpu_ms'] for r in selected))
