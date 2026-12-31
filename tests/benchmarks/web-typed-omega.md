# Direct Wasm call graph on shared Omega

The writer previously scanned the growing list of typed bodies on every direct
call. A reverse index now maps function IDs to body positions once a group
reaches 32 bodies. The table uses four bytes per function in the image. Smaller
groups allocate no index.

Twenty pairs ran on the same ZX file with alternating order. The median child
CPU time was 42.7055 ms for the linear scan and 16.9235 ms for the index. Each
sample includes process startup, image loading, name lookup, Wasm emission,
writing the result to a pipe and cleanup. It excludes C compilation, browser
startup and execution. These are local observations under varying load.
All 40 outputs had 495,661 bytes and SHA-256
`63348ded9d241fc3b759fe80a8bbf805e8207407f38173e6d86512b89a78f2e3`.

Build the writer as in `tests/zx-image/typed_wasm.mjs` with `cc -std=gnu11 -O2`
using the SDK before and after the index change. The baseline writer sources
match SDK `ef8f2791b`. Use the following generator in a temporary directory
and build `fan.c` once with `build/ziran-compile build fan.c -o fan.zx`.

```python
from pathlib import Path

ids = range(4096)
Path('fan.c').write_text(''.join(
    f'static int callee{i}(int x){{return x ? 1+callee{i}(x-1) : {i};}}\n'
    for i in ids) + 'static int total(int n){int s=0;\n' + ''.join(
    f's+=callee{i}(n);\n' for i in ids) + 'return s;}\nint main(void){return total(2);}\n')
```

Invoke each writer with `fan.zx total`. Measure the change in summed user and
system time from `resource.getrusage(resource.RUSAGE_CHILDREN)` around each
`subprocess.check_output` call. Hash the bytes after sampling. The linear
scan ran first in odd-numbered pairs, counting from one.

| Pair | Linear scan CPU ms | Index CPU ms |
|---:|---:|---:|
| 1 | 35.616 | 23.421 |
| 2 | 33.204 | 25.073 |
| 3 | 45.622 | 14.694 |
| 4 | 47.728 | 18.567 |
| 5 | 47.100 | 23.287 |
| 6 | 46.965 | 21.478 |
| 7 | 40.623 | 14.184 |
| 8 | 50.642 | 14.191 |
| 9 | 53.391 | 21.304 |
| 10 | 56.813 | 17.990 |
| 11 | 57.852 | 16.310 |
| 12 | 47.503 | 19.461 |
| 13 | 44.788 | 15.924 |
| 14 | 32.056 | 11.799 |
| 15 | 36.676 | 17.537 |
| 16 | 29.071 | 11.586 |
| 17 | 28.402 | 11.595 |
| 18 | 32.635 | 18.548 |
| 19 | 31.718 | 13.879 |
| 20 | 31.078 | 11.276 |

## Writing relocated bodies directly

A separate run compared SDK `f0a7ebe1d` with the writer that sizes call
operands during validation and writes the code section into its final buffer.
Use the same 4,096-callee fixture and alternating order above. Read each
child's stdout to EOF and collect its user plus system time and maximum RSS
with `os.wait4`. All 40 outputs matched the digest above.

| Writer | Median CPU ms | Median peak RSS KiB |
|---|---:|---:|
| Temporary body and section buffers | 10.199 | 23,200 |
| Direct code section | 9.9925 | 23,200 |

The CPU difference was small relative to variation between runs. Peak RSS
includes process startup and may include memory inherited from the Python
parent. This check establishes byte parity. It showed no measurable reduction
in median peak RSS.
