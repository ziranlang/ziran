# TypeScript and JavaScript operator lookup

[Compiler change](https://git.waozi.xyz/ziran/ziran-compiler/commit/6946167ba8d1d7c26f76e7601adfb8705b0d798d) selects precedence by the first character and recognizes assignment as level two. This removes a chain of spelling comparisons from parsing, binding, checking and lowering.

## Verification

Both versions agreed on all 1,118,484 inputs, including invalid suffixes. The [independent table](operators.c) also checks those inputs against the current parser. Run from the SDK root with these commands.

```sh
cc -O2 -std=gnu11 -Wall -Wextra -Werror -Isrc -ffunction-sections -fdata-sections -Wl,--gc-sections tests/benchmarks/platform-runners/compiler-speed-analysis/operators.c src/compiler/frontends/typescript/parser.c -o "$TMPDIR/operator-test"
"$TMPDIR/operator-test"
```

The [46 differential cases](operators-fixtures.json) passed on both frozen links. Each `type-layout.py` freeze used the same production configuration. The `header` field holds the digest of `frontends/typescript/parser.c` here. The other compiler inputs, including `core/source.h`, have matching fingerprints. Each pair alternates order with a fresh process, new output, empty compiler cache, disabled C99 cache and profiling, and the same prepared locked packages. Images are inspected and compared within each series. Each uninstrumented series has eight pairs. One extra metered pair is excluded from timing. These are source builds of app.tsx and its resolved dependencies, without a native host build or a module body census.

## Results

Elapsed and CPU times are milliseconds. Peak resident memory is MiB. Wins count pairs with lower elapsed, CPU and memory respectively.

| App | Median elapsed | Median CPU | Median peak memory | Wins | Max elapsed | Max CPU | Max memory |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Practice](operators-practice-1.json) | 958.98 → 889.93 | 879.86 → 883.02 | 270.08 → 270.21 | 4/4/2 | 1058.15 → 2331.39 | 1054.49 → 963.31 | 272.47 → 271.68 |
| [Breeze](operators-breeze-4.json) | 2926.27 → 2852.43 | 2725.22 → 2784.62 | 495.27 → 495.02 | 4/5/5 | 9099.82 → 7856.44 | 3547.87 → 3895.76 | 497.39 → 496.47 |

The median elapsed reductions of 7.2% and 2.5% did not establish consistent full-build gains. Both apps had four elapsed wins out of eight and higher median CPU. Practice's slowest run more than doubled. Neither reached the 1.5× target. All 18 accepted images per app matched within that app.

The initial [Practice](operators-practice.json) and [first](operators-breeze-1.json) and [second](operators-breeze-2.json) Breeze attempts had changing sources. The [third](operators-breeze-3.json) stopped on a changed dependency manifest. After the lockfile caught up, dependency installation timed out. Before using the prepared package directory for the fourth run, all 3,395 files were verified by relative path and SHA-256 against the installed snapshot for the same lock stamp.
