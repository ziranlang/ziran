# Go target checks grouped (2026-11-23)

Owner rule (2026-11-17): replace old and duplicate checks with fewer
table-driven Ziran checks, never drop coverage, and map every removed check to
its replacement.

## Open

- `tests/generic_multiple_results.sh` and `tests/proofs.sh` still compile
  `tests/saved_ir_mutations.zi` for each saved IR edit; once they are Ziran
  check programs they import `tests/saved_ir.zi` directly.
