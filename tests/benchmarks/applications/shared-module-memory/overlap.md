# Checked image overlap on Linux

Run from the SDK root after the phase 01 builds. Use the current portable runtime archive and restored spec. The benchmark includes the validating reader inside its own executable. Nothing is linked into a timed build.

```sh
d=tests/benchmarks/applications/shared-module-memory
sh "$d/overlap-build.sh" "$PWD/build/overlap"
python3 -B "$d/overlap_test.py" -v
for app in explorer kanban; do
  ./ziran build "../../kryon/$app/$app.tsx" --target zx -o "$PWD/build/overlap-$app.zx"
done
for mode in init all; do
  python3 -B "$d/overlap.py" ../../kryon/workbook/build/workbook.zx ../../waozi/werkzeug/build/workbook.zx.bin --profiles "$mode" "$mode"
  python3 -B "$d/overlap.py" build/overlap-explorer.zx build/overlap-kanban.zx --profiles "$mode" "$mode"
done
python3 -B "$d/overlap_baseline.py"
python3 -B "$d/overlap_review.py" "$d/results/paired/B.jsonl"
```

## What the numbers mean

`init` measures the two checked resident loaders after their header and initializer pass. `all` forces both through first-use decoding in function index order. The guest file is the phase 01 verified payload in Werkzeug. Its normal embedded loader eagerly decodes it. These two controlled sweeps use the resident decoder on both sides for comparability. The raw file page counts describe those mappings only. In particular the embedded payload does not have a separate file mapping in production.

Each `--profiles` argument can instead name a runner execution or complete module TSV from the same image. Only root program IDs are replayed. `executed` counts unique entries in that trace and is zero in artificial sweeps. Actual decode order can affect accessor inlining. `resident` counts functions whose entire packed allocation for instructions and live operands was present in the probe. Both runtimes stay alive while `/proc/self/pagemap` is sampled. A separate eager validation then supplies record boundaries. Partial allocations are excluded. Both the mapping and the code checks are snapshots, with no inference from reserved address space.

Raw comparisons use device, inode and offset before testing complete image equality and multiplicity-limited whole pages. A different aligned offset is allowed for the latter. An exact match requires the same module, entire checked record bytes, pointer-free decoded words, signature and normalized references. Potential matches require the same module, typed signature and normalized instructions. The reader supplies intrinsic roles, direct and closure targets, strings, provider names and resources. Functions use module, name, captures and typed signature. Global references retain the local slot under the symbolic module. Private slot renumbering, same-named local definitions, source identity collisions and transitive dependencies need phase 05 proof. Never reuse these estimates as binding decisions.

For one densely packed group the gross bytes are opcode and count words plus live operand words, once per matched pair. `including_potential` includes exact matches. Each matched function costs an offset and length (8 bytes), each symbolic use costs two local 32-bit bindings. Round the shared group including metadata up to a page. `--retained` and `--service` subtract extra wire and service bytes, both zero for an in-process estimate retaining the same mappings. Module contributions precede group padding. Negative contributions are retained. This is a model for the tested matching rules, not a guaranteed PSS reduction or a bound on other transformations.

Argument pointers and headers including dispatch hooks stay private. Packed operands are counted once. `allocator_slack` is the difference between usable allocation and live fields, including any shortened call operands. No savings are claimed for it. Text is counted as UTF-16 payload, with mapped blobs in wire only. Signatures include result type vectors. Debug and lookup figures describe live fields and exclude spare capacity. Phase 01 mapping groups cover private heap, anonymous pages, stack/kernel mappings, graphics and provider libraries. Documents, caches and graphics buffers inside anonymous allocations are unresolved and receive zero sharing credit. Common library backing means equal device, inode and mapping offset with RSS on both sides. It does not prove every mapped page is shared.

The controls compile identical sources, reorder definitions, change a constant and an imported parameter, and add an export. The production ZX driver has no optimization-level switch. The optimization control rebuilds the checked probe at `-O0` versus `-O2` on identical images. The tests also reject truncated input, exhaust single-byte changes in a small record and exercise shared and partially overlapping backing.

## Measured sweeps

Both pairs had zero additional identical-image bytes, zero matching complete aligned pages and zero exact records. The table shows potential decoded overlap in bytes. Per-module ranks and both linked inventories are in `results/overlap/*-all.json` and `*-init.json`.

| Pair | Decode | Matched | Gross | Bindings | Metadata | Padding | Net |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Workbook and Werkzeug | Initializers | 54 | 51,072 | 10,176 | 432 | 1,744 | 38,720 |
| Workbook and Werkzeug | All | 1,150 | 970,996 | 70,432 | 9,200 | 2,844 | 888,520 |
| Explorer and Kanban | Initializers | 9 | 5,012 | 600 | 72 | 3,108 | 1,232 |
| Explorer and Kanban | All | 24 | 6,684 | 784 | 192 | 1,316 | 4,392 |

Workbook's app and guest entries retained 1,591 and 1,637 functions. JavaScript math leads with 170,088 bytes before group padding, followed by JavaScript JSON with 104,156 and parent handling with 74,668. Formula references contribute 60,420, the toolbar 28,508 and CSV 25,344. Math alone retained 120 versus 161 functions. Entry differences and dead-code selection matter even before relocation. The comparison cannot assign every remaining mismatch to inlining or flags. Explorer and Kanban pin the same UI and text revisions but only 24 functions matched after normalization. Neither retained `text/text.c` under that name.

`overlap_review.py` independently reconstructs accepted checkpoint sums from raw paired rollups. It checks duplicate identities, phases, exit status, swap, rejected pairs and input consistency. It scans strings for paths, addresses and sensitive markers, requires document digests and reproduces 10,000 paired median resamples with seed 28467. Exploratory B-only results accepted 8 of 9 pairs. Idle median savings were 1,241 KiB with a 95% interval from −2,884 to 2,484 KiB. This comparison tests eager versus borrowed loading in one host. It cannot establish cross-image sharing.

## First-frame attribution and stopping decision

Use `baseline_pilot.py` from phase 01 for disposable HOME, Xvfb, the spreadsheet fixture and clean window closure. Keep these diagnostics outside timing and PSS campaigns.

```sh
d=tests/benchmarks/applications/shared-module-memory
python3 -B "$d/overlap_profile.py" ../../kryon/workbook/build/workbook.zx ../../waozi/werkzeug/build/workbook.zx.bin
python3 -B "$d/overlap_profile.py" build/overlap-explorer.zx build/overlap-kanban.zx
```

The profiles cover launch through window closure after the first nonblank frame. Entry counts come from the independent `ZIRAN_EXECUTION_PROFILE` table. The bounded span log dropped 16,521 Kanban events, so it cannot support call-count conclusions. The execution table continues counting beyond that limit. Heap counters are cumulative allocation diagnostics. They do not measure live bytes.

| Pair | Entered functions | Potential matches | Gross bytes | Bindings | Metadata | Padding | Net bytes |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Workbook and eager guest | 420 and untraced | 350 | 251,452 | 34,112 | 2,800 | 3,796 | 210,744 |
| Explorer and Kanban | 410 and 500 | 19 | 6,288 | 744 | 152 | 1,752 | 3,640 |

The main comparison replays the captured Workbook set against all 1,637 guest functions because the embedded loader decodes eagerly. No guest execution count is available. Both code sets are resident together in the probe. Live concurrent PSS comes separately from the phase 01 ledger. The toolbar leads this workload at 20,660 bytes before padding, followed by layout at 19,248, JavaScript parent handling at 18,748, grid cells at 18,592 and formula references at 12,532.

`results/overlap/baseline.json` reconciles both image digests, page size, aligned count and accepted idle rollups against the phase 01 mapping sums plus recorded residuals. Three accepted runs per launch order gave median combined PSS of 281,025 KiB for AB and 285,022 KiB for BA. Their ranges were 3,904 and 2,360 KiB. All six have common file backing for libspreadsheet, libgoffice and graphics libraries. Preserve those mappings. The main full sweep's 868 KiB potential is smaller than either observed range. Stop this cross-image route for these workloads. The second pair offers about one page even with every body decoded. Neither estimate justifies a new sharing service. Heap and anonymous mappings dominate the ledger, but it cannot establish how much is document data.

## Compact instruction views across images

Run `sh tests/benchmarks/applications/shared-module-memory/shape.sh` from the SDK with the same runtime archive and app images. Add `-fsanitize=address,undefined -fno-sanitize-recover=all` to instrument the probe and included reader. [Recorded inputs and results](results/overlap/shape.txt) include the image hashes. The Workbook pair matches the earlier phase 02 inputs.

The checked reader supplies finalized bodies. Sort by length and every opcode/count pair, breaking ties by local function index. Pair once per occurrence. Two native-endian 32-bit words store the low 16 bits of opcode with count in the upper half, then an offset into private operands. Skip bodies with fields too large. Independently check both streams before sealing the anonymous file. Only those descriptor words and zero page padding enter the file. No module names, user data, literals, signatures, call targets or other operands cross views. A shape match gives no authority to reuse another function or its bindings.

Two read-only mappings at different addresses survive descriptor close. The probe checks every reconstructed instruction and operand against its own decoder, rejects out-of-range slices and verifies both mappings are resident. Linux smaps must charge twice the mapped size in RSS and once in PSS. This is one process with two checked images. It retains both originals as test oracles. CPU includes image hashing, sorting, packing and comparison, excluding decode and smaps. There is no execution through the view or peer exchange.

| Workbook paired with | Sweep | Pairs | Different operands | Alias PSS KiB | Modeled saving B |
| --- | --- | ---: | ---: | ---: | ---: |
| Werkzeug Workbook | Init | 55 | 55 | 24 | 16,120 |
| Werkzeug Workbook | All | 1,263 | 1,084 | 508 | 505,176 |
| Werkzeug Calculator | Init | 9 | 9 | 4 | −1,416 |
| Werkzeug Calculator | All | 491 | 378 | 260 | 261,784 |

Compare two densely packed private views at 8 bytes per instruction each against one page-rounded group plus two 4-byte starts per pair. Existing private function lengths and operand words cancel. This isolates sharing from removing native pointers. It excludes search scratch, mapping handles, deployment and discovery. Both full sweeps are optimistic for a lazy workload. Even the larger modeled gain is below the earlier 2,360 KiB Workbook idle range. Calculator lacks its own noise baseline. Keep this as a representation test only. No production dispatch, wire change, or exchange service is justified by these measurements.
