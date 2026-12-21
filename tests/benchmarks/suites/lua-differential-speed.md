# Lua differential test speed

The five Lua differentials (bit, number, math, os and io) take **39.6 s**
instead of about **414 s** with a warm cache (**10.5×**). The os differential
alone takes **9.3 s** instead of **138.8 s** (median of three warm runs,
**14.9×**). It still checks every case: 395 LuaJIT and 48
Lua 5.1 lines on the interpreter and on native code, plus five exit statuses.
A cold cache takes 33.5 s (4.1×). Every run, its per-program samples and the
fingerprints of the cache script, compiler and harness are in
[lua-differential-speed.json](lua-differential-speed.json). The os timing runs
used harness 1bdd09c89ba04341 with an explicit `ZIRAN_TEST_JOBS`; the
whole-gate runs used the final harness c8a4f3e54f8f2b46 with its default
budget.

## Where the time went

The test builds six programs, each into a fresh image and a native
executable. Before the change, every native build compiled the same 42
runtime and provider C units at `-O2`: `cc` took 119.6 s of the 138.8 s, and
`clang -O2` on each program's own code took 18.1 s.

## What changed

- The native build reuses compiled C units
  ([compiler cache](../../../tools/compiler-cache.py)). A unit's key is its
  preprocessed text with comments kept, plus the compiler and its flags, so
  a changed source or header always recompiles. A warm build reuses all 42
  units in 1.4 s and links in 0.04 s.
- The test harness ([lua_programs.py](../../zx-image/lua_programs.py))
  builds independent programs at once. Its budget is min(4, usable CPUs),
  and `ZIRAN_TEST_JOBS` can only lower it. Each driver gets an equal share
  through `ZIRAN_BUILD_JOBS`, so the total stays within the budget. Runs,
  environments, working directories and exit checks are unchanged.

The remaining cost is `clang -O2` on each program, about 3 s per image.

## Measurements

| Run | Builders | Wall s | Largest process MiB | Speedup |
|---|---:|---:|---:|---:|
| Before | 1 | 138.8 | 282 | 1.0× |
| Cold cache | 2 | 33.5 | 275 | 4.1× |
| Warm cache | 2 | 45.2 | 179 | 3.1× |
| Warm cache, repeated | 2 | 15.5 | 180 | 9.0× |
| Warm cache (median of 9.1, 9.3, 9.6) | 4 | 9.3 | 179 | 14.9× |

The largest-process column is the peak resident size of the biggest single
process the test waited for, not the total of processes running at once.

With the default budget of 4 and a warm cache, the whole gate measures
bit 14.2 s, number 3.5 s, math 6.4 s, os 10.0 s and io 5.5 s, 39.6 s in all.
The before times (bit, number and math 243 s together, os 140 s, io at most
31 s) come from single runs of the same tests before unit reuse.

The first warm 2-builder run took 45.2 s. In it, one native build took
34.5 s although its cache reused every unit in 1.3 s and its `clang` took
the usual time. The cache retention scan marker was touched at that run's
end, so the wait is suspected to be the retention scan lock, inferred from
timing and not profiled. Its repeat took 15.5 s.

The bit, number, math, os and io differentials and the two-case Lua coverage
subset all pass with the harness.
