# Held-type replay review

Production verification failed byte comparison for both apps. Both images passed `inspect` and both profiles were complete. The comparison cannot establish production equivalence or isolate a compiler regression.

| App | Diagnostic bytes | Production bytes | Diagnostic linked functions | Production linked functions |
| --- | ---: | ---: | ---: | ---: |
| Breeze | 21,848,856 | 21,850,700 | 15,296 | 15,301 |
| Practice | 13,425,704 | 13,427,544 | 7,366 | 7,371 |

`verify-held.py` used `build/ziran-compile` from compiler `9f6b59d` directly with `ZIRAN_OPERAND_CONTROL` unset, fresh XDG directories and the C99 cache disabled. Both rows in `held-production.rejected.json` identify binary SHA-256 `f26e2bc57ec84adb07983e545b9b00d7b119f231c7631ab34ae37065ab263e90`. The verifier checked entry, manifest and lock hashes and overlaid the recorded Habits, React and JavaScript files. These overlays covered only part of the dependency changes. React changed `native.c`, `native_access.h` and `native_props.h` between `bbd214f` and `d760ec9` outside the overlay. Each production profile counted 471 more preprocessed C99 tokens. The exact contribution of each change remains unknown.

The earlier Breeze, Breeze overlay and Practice attempts are retained alongside this run as `held-*.rejected.json`. All four are excluded from timing comparisons.

## Diagnostic comparison

`held-pairs.json` contains ten matching images per app across traversal and replay. Each mode has one profiled observation and four timed builds per app. The held-type figures are single observations. Full-build times are medians in milliseconds.

| App | Held traversal | Held replay | Full traversal | Full replay |
| --- | ---: | ---: | ---: | ---: |
| Breeze | 220.43 | 189.61 | 2375.22 | 2409.71 |
| Practice | 121.81 | 69.85 | 1095.29 | 1058.33 |

Replay reduced observed held-type time in both apps. Full builds slowed on Breeze and improved on Practice. These measurements do not establish a 2× speedup.
