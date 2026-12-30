# Compiler profiler lookup

A scope used to find its record by scanning every preceding phase and module pair. The lookup happens before the child clock starts. Inside a parent scope that overhead appears in the parent's self time. Profiles from the two implementations therefore attribute different amounts of time to parent phases even for identical work.

The new lookup hashes both strings, including the phase terminator. It checks both strings on a hash match. Rehashing links the same records into larger buckets, so active scope pointers and first-seen report order stay intact. Profiling off bypasses lookup entirely.

## Method

`profile-index-control.py` emits a temporary diagnostic patch against the indexed compiler. It imports the original lookup from compiler revision `ac5cd25`. `ZIRAN_PROFILE_LINEAR=1` selects that lookup in the diagnostic build. Production has no selector. The diagnostic uses the current record layout for both modes.

Each application runs three rotations of linear profiling, indexed profiling and profiling off. Each row is a fresh direct compiler process with an empty private XDG directory and the C99 cache disabled. OS caches remain warm. Restoration of locked source packages and inspection of the resulting ZX image are outside the timer. The harness compares image hashes, ordered phase and module names, calls, counts, input hashes and scope accounting. It replaces the private directory prefix with `$TRIAL` in reported module paths. The compressed JSON contains all rows, full profiles and the diagnostic source diff.

From Ziran with the indexed compiler source and the sibling Breeze and Practice repositories available, use new output filenames for each capture.

```sh
d=tests/benchmarks/platform-runners/compiler-speed-analysis
patch=$(mktemp)
python3 "$d/profile-index-control.py" > "$patch"
git -C src/compiler apply "$patch"
make -j1 build/ziran-compile
for app in breeze practice; do
  python3 "$d/profile-index-measure.py" "$TMPDIR/$app.json.gz" "$app"
done
ZIRAN_C99_CACHE=0 python3 -B "$d/sample-hotspots.py" "$TMPDIR/pc.json" ../../waozi/breeze/app.tsx ../../waozi/practice/app.tsx --runs 1
git -C src/compiler apply -R "$patch"
unlink "$patch"
make -j1 build/ziran-compile
python3 -B src/compiler/tests/test_compiler_profile.py
```

`profile-index-standalone.json` records the earlier focused C99 test. It keeps two parent scopes open across the insertion of thousands of records, then unwinds a child with `longjmp`. It exercises repeated names from reused buffers, two colliding hashes, merged null and empty module names, repeated leaves, disabled output and exact insertion order.

## Local observations

The two completed runs used the same Linux diagnostic executable, SHA-256 `22f8f513fcac063f83fc228111cdd6fae1d4a6c73d89b748e7768bc4bee688f8`. All nine images within each app matched. All six profiles per app had identical ordered keys, calls and counts, with 2483 records for Breeze and 1097 for Practice. Every profile balanced self and unscoped time against elapsed time.

The harness flagged both runs as invalid because concurrent Lua frontend edits changed files in the compiler source manifest. The executable hash, application inputs and recorded module hashes remained stable during each completed run. These observations describe that frozen executable only. The source revisions in the manifests describe the checkout at capture time, which changed after the executable was built.

| App | Lookup | Median wall ms | Median CPU ms | Median peak RSS KiB |
| --- | --- | ---: | ---: | ---: |
| Breeze | Linear | 3727.65 | 3662.90 | 587000 |
| Breeze | Indexed | 2091.51 | 2080.19 | 586960 |
| Breeze | Off | 2261.16 | 2254.68 | 586180 |
| Practice retry | Linear | 1239.27 | 1187.52 | 317128 |
| Practice retry | Indexed | 842.60 | 841.00 | 316928 |
| Practice retry | Off | 891.93 | 888.96 | 317096 |

Three measurements per mode leave substantial noise. Indexed and off timings overlap. This change targets instrumentation overhead and gives no evidence of a speedup with profiling disabled. In the first Breeze profile the inclusive encode time fell from 2057.6 to 531.7 ms, with the allocation of time to parent scopes affected by lookup cost.

The original Practice run stopped after three matching rows and a fourth with a different image. `modules/react/native_registry.h` and `modules/react/react.c` changed. `profile-index-practice.json.gz` retains all four rows separately from the retry.

`hotspots-after-operand.json` contains a separate unscored CPU sample with compiler profiling disabled. Breeze recorded 495 samples and Practice 223. `analyze` had the most in-executable samples in each, with 38 and 13 respectively. The sampled Practice image matched the retry. The sampled Breeze image differed from the earlier timing run, so the samples do not establish phase costs for that exact image.

After removing the diagnostic patch, the local production compiler (`ac9a6b7b3a879541c339fa723a4d17ea68b0a292aaba98b19b4a09def8562650`) passed the seven-image suite across TypeScript, JavaScript, Java, Lua, Python, TSX and C, including inspection, quiet mode, fatal diagnostics and the standalone scope test.

## Independent evidence review

`python3 -B tests/benchmarks/platform-runners/compiler-speed-analysis/profile-index-review.py` recomputes the three captures' medians, exclusions, image counts, ordered record identities and exact scope accounting. It requires the completed captures' manifest drift to be confined to Lua compiler sources, and the interrupted capture to retain both image hashes and the changed React inputs. It deliberately marks every capture as ineligible for an accepted performance claim. A manifest captured after building also cannot prove that those source bytes were the executable's build preimage.

One corrected Breeze indexed profile attributed 379.9 ms self time to type checking, 187.3 ms to discovery, 154.3 ms to frontend checking, 147.2 ms to counter analysis, 143.1 ms to frontend lowering and 124.0 ms to C99 preprocessing. These are prioritization estimates from an instrumented capture with the exclusion above, not measured production phase budgets. The prior linear-profiler parent self times must not be used to rank work.

The separate unprofiled interrupted-PC sample retains external-library addresses: 114 of 495 Breeze samples and 66 of 223 Practice samples. `analyze` had 38/13 samples and `counter_pass` 15/5. These flat counts include inlining and are neither inclusive stacks nor exact phase percentages. They support investigating counter matrix width, with a new independent differential and fresh unprofiled paired controls required before retaining that candidate.
