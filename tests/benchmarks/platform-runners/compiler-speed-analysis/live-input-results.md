# Block input classification experiment

The prototype classifies 32 registers together with portable C99 bit operations. Three bit planes saturate live-block counts at five, while two masks distinguish one defining block from multiple defining blocks. It retains the original early rejection and the first live-block test. The fixed temporary array uses 128 stack bytes and allocates no heap memory.

This is a component experiment, not a whole compilation result. `live-input-kernel.json` retains all 96 observations, source hashes and iteration counts. Sixteen pairs alternate arm order, use process CPU time and include the same array reset in both arms. The function is called through a volatile pointer and its outputs are observed.

| Matrix | Registers / blocks | Scalar ns / call | Bit parallel ns / call | Ratio |
|---|---:|---:|---:|---:|
| Tiny | 32 / 4 | 66.92 | 45.12 | 1.48× |
| Dense | 1,024 / 512 | 5,652.50 | 2,219.25 | 2.55× |
| Sparse | 8,192 / 4,096 | 17,517,692.50 | 2,095,332.50 | 8.36× |

`live-input-differential.c` compares the complete spill and flow arrays against the original register-by-block loop: all 589,824 exhaustive eight-block threshold/definition/last-definition cases and 20,000 deterministic dense, sparse and partial-word matrices matched. It covers named registers, ignored spill slots and zero register/block counts. Strict C99 `-O2 -Wall -Wextra -Werror` and repository format checks passed in managed command `ee7eace73a836034bfc9343794d5ba748490`. The prototype has not yet been integrated or measured in an actual application compile. No whole-build gain is claimed.
