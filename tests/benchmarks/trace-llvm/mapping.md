# Ordered-map policy and String semantics verification

Run `node tests/benchmarks/trace-llvm/verify-mapping.ts FRESH_OUTPUT` through the managed project runner with the shared benchmark lock and private display environment. Use a new output directory outside the checkout; inspect the saved command receipt before retrying.

Four cases run with ZX04 JIT off, authenticated `ZIRAN_ZX04_JIT=profile`, the portable interpreter and the portable numeric provider: sixteen executions in total. The driver scrubs inherited `ZIRAN_*` controls, retains each effective environment and requires the actual native profile line. It uses independent Node/CPython references and validates frozen source, imported package, tool and artifact hashes before and after execution.

The cases cover an independently computed dictionary hash, private primitive policy dispatch, foreign writes and synchronization, custom hash/equality effects and insertion order, live String method getters and borrowed original methods, guest String iterators and captured `next` methods. The primitive policy case requires actual dispatch without calling its throwing ordinary-operation probe. Runtime-private closure identity authorizes the bridge; guest field names alone do not.

Verified local run `4dd59550a27c24d5b57f69b86acb90d6477e` completed with code 0 on 17 December 2026. All sixteen executions passed. Result `/var/tmp/harmony/trace-llvm-calls-20261217/dictionary-bridge/current-2/checkpoint/result.json` has SHA-256 `51aeb7533e972a3520f0e7d89894979c5373dd382b74428bc0294a9687d70aae`; handoff JSON SHA-256 is `1e8d350f3d873d6925123cae20a07d626af428a06eb0570a49d6aae02de2ac53`. The implementation and fixture bytes matched that handoff before and after scoped formatting.

The Python dictionary module is commit `c515ca39bf16e8b2151e16bf593e7ac4b8e90e84`, pushed to its own public module repository; CI was not checked. The earlier native core run passed all nine correctness/work/matched-CPU budgets, but its portable String iterator failure was fixed and superseded by this full sixteen-execution run.

This is correctness evidence. Three authenticated profiles had zero compilation attempts; the Python case compiled one 108-byte kernel with zero entries. These cases do not establish LLVM native-loop admission or a speed gain. The separate nine-consumer callable-loop gate still fails required native entries for aliases, calls and map aliases and remains open.
