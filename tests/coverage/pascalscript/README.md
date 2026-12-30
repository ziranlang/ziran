# Pascal Script

`python3 tests/coverage/pascalscript/refresh.py` regenerates the inventory from
the checksum-pinned RemObjects `TPSPasToken` declaration. It includes trivia,
literals, punctuation, operators and keywords, including reserved tokens.
EOF and commented-out entries are excluded. This is a lexical inventory,
not a count of grammar productions, library APIs or host registrations.

`node tests/coverage/run.ts pascalscript` runs each hand-written fixture as
both `.ps` and `.script`. `WriteLn` is the console probe. The expected stdout
in `cases.ts` is independent of Ziran and includes a final newline added by
the runner. Each fixture must build a fresh image and match stdout and zero
exit status on both `ziran run image.zx` and `ziran run source`. A failed
build skips the image stage. Each assigned token gets one result per suffix.
A failure on either suffix fails the token. Tokens without fixtures receive
no credit. Use `--only block,names` for a sample, `--inventory-only` for no
observations or `--require-complete` to reject any gap.

To refresh the local site, run these commands from the repository root.
The runner saves JSON before returning a nonzero status for new failures.

```sh
python3 scripts/site_coverage.py capture pascalscript --output "$TMPDIR/ps-inputs.json"
node tests/coverage/run.ts pascalscript --output "$TMPDIR/ps-report.json"
python3 website/scripts/site_reports.py update --inputs "$TMPDIR/ps-inputs.json" --report "$TMPDIR/ps-report.json"
```
