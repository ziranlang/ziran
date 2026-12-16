# cleverWASM correctness follow-up

2026-12-16: **34/40 previously incorrect cases passed** the saved output validator.
6 recheck(s) remain unvalidated. The original 162-case corpus remains incomplete.

The six earlier checks and the 34-case continuation were audited together. The saved validator checked eight export calls per successful case against the original unsigned 32-bit expected result. All passing profiles entered compiled guest bodies and recorded zero interpreted calls.

The audit verified original corpus Wasm hashes, IDs, arguments, exports and expected values; frozen compiler, runner and adapter hashes; adapted source, packaged ZX04 image and AOT hashes; and execution-profile counters. Exact provenance and both raw batch results are in [the JSON report](cleverwasm-correctness.json). The binaries came from a modified checkout with concurrent SDK changes; they do not identify a clean source revision.

- Case 137, `serialization/yyjson-geojson-query`: package failed. The saved packaging command exceeded its 90-second limit (exit 124); no output verdict or compiled profile is available.
- Case 146, `text/md4c-gfm-tables`: package failed. The saved packaging command exceeded its 90-second limit (exit 124); no output verdict or compiled profile is available.
- Case 147, `text/md4c-markdown-html`: package failed. The saved packaging command exceeded its 90-second limit (exit 124); no output verdict or compiled profile is available.
- Case 152, `text/pulldown-cmark-html`: package failed. The saved packaging command exceeded its 90-second limit (exit 124); no output verdict or compiled profile is available.
- Case 153, `text/regex-lite-log-extract`: package failed. The saved packaging command exceeded its 90-second limit (exit 124); no output verdict or compiled profile is available.
- Case 157, `text/url-normalize-parse`: package failed. The saved packaging command exceeded its 90-second limit (exit 124); no output verdict or compiled profile is available.

This audit did not rerun workloads or measure comparative performance. Existing timing reports are unchanged. Interrupted original cases 72/74 and the unknown original build command were not replayed. Other historical rechecks outside these 40 are not reassessed here.
