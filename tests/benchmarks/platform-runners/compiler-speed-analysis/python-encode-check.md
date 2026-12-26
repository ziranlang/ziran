# Independent fresh Python compilation check

The original run had no retained samples. This new capture uses the Python program in `languages-final.json` and the diagnostic compiler built with `encode-control.patch`. Run `python3 -B tests/benchmarks/platform-runners/compiler-speed-analysis/check-python-encode.py` from the SDK root with that build. The script writes `build/python-encode-check.json` and refuses to overwrite a capture.

Each execution starts a new process and an empty cache. The prebuilt compiler reads source and writes a portable image. Inspection runs outside the timer. OS file pages may be warm. All six orderings of the three variants ran twice. One profile per variant ran separately before the timed rounds.

| Variant | Median of 12 builds |
| --- | ---: |
| Full counter sweeps and scalar merges | 194.69 ms |
| Changed blocks and scalar merges | 151.67 ms |
| Changed blocks and SIMD merges | 153.19 ms |

The optimized path beat the baseline in 12 of 12 rounds. Its median was 21.3% lower. The scalar version already captured the improvement. This sample gives no evidence of an additional SIMD benefit. The three profile runs and 36 timed runs produced one identical image hash and passed inspection. The [raw timings and profiles](python-encode-check.json) include the compiler identity and source hash. These figures apply only to this Python fixture.

A [second capture](python-encode-repeat.json) with the same compiler and source gave 163.49 ms baseline, 127.77 ms scalar and 125.30 ms optimized. The median fell by 23.4% and the optimized variant again won all 12 rounds. All 78 images across both captures matched. The order of the scalar and SIMD medians changed between captures, so the incremental SIMD effect remains uncertain.
