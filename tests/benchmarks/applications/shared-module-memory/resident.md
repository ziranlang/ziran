# Checked resident control on Linux

From the SDK root, build the fresh Werkzeug guest with the app's `make linux` first.

```sh
make -C zx-runtime build/libzx.a
make -f tests/benchmarks/applications/shared-module-memory/resident.mk
python3 -B tests/benchmarks/applications/shared-module-memory/resident.py
python3 -B tests/benchmarks/applications/shared-module-memory/isolation.py
```

The parent passes a single read-only file descriptor to independent processes. Each maps offset zero privately with read permission and closes its descriptor. Each process validates the complete image before reporting readiness. The eager arm retains its decode. The borrowed arm uses the original pointer-free ZX01 body records and keeps the reader, indices, bindings, initializer code and decode gates private. It verifies cold functions one at a time, discards verifier output, then decodes on demand. No pointer-bearing `ZxInstruction`, mutable operand array, line table, native entry, heap or app data crosses a runtime boundary. The wire bytes are the only shared representation. They must remain immutable until disposal. Neither path writes a cache.

`results/resident.json` records 12 alternating trials at each size using the current Workbook guest. Linux process PSS in KiB before initialization follows. CPU is the median loader time for the first process in milliseconds.

| Processes | Eager | Borrowed | Eager CPU | Borrowed CPU |
|---|---:|---:|---:|---:|
| 1 | 5080 | 2662 | 12.67 | 13.02 |
| 2 | 9253.5 | 4411 | 13.47 | 13.25 |
| 5 | 21726.5 | 9602.5 | 13.59 | 13.40 |

Both arms already use the same backing. The difference comes from private retention. The borrowed loader kept 68 initializers of 1,637 functions. Before exit every process decodes all remaining functions. In 100 reuse cycles the two processes held three descriptors each. Combined PSS rose from 4,408 KiB to about 9,400 KiB after full decode and allocator reuse. This is a cold-body optimization. A workload using every function pays for a second decode and loses the memory advantage. ASan and UBSan passed two full decode and dispose cycles on the Workbook guest control.

The separate sealed descriptor test compares the entire bounded candidate against each process's local image before validation. With 2, 5 and 10 consumers the aggregate mapping PSS was 624, 620 and 620 KiB respectively, including kernel rounding. A normal shared file already gives this benefit. Writes and resizing failed. Unsealed, short and same-size changed candidates used the checked local image. The parent closed its descriptor before child teardown. An atomic test-local symlink replacement and rollback retained all three live mappings and decoded 1,637, 1,591 and 1,637 functions. The control creates no discovery service and exchanges no document data. It tests identical images only. It cannot demonstrate savings for different editor images.

## Aliases and invalid originals

`isolation.py` opens the actual guest through its build name and a temporary symlink. Both checked mappings had 624 KiB Shared_Clean and together cost 624 KiB image PSS on Omega (guest SHA-256 prefix `892d243c71eb`). While both readers remained live, the test replaced only the temporary name with a truncated four-byte header. A valid sealed guest did not override this local input. A sealed offer matching the truncated header exactly passed the byte comparison and was then rejected by the reader with the same truncated-image diagnostic. Both original readers completed full decode and closed cleanly in reverse order.

Atomic replacement and rollback in this run loaded 1,638, 1,601 and 1,638 functions. Aggregate image PSS for 2, 5 and 10 sealed readers was 624, 620 and 620 KiB. The unsealed, short and altered offers all kept their local image. This controls for file-page sharing separately from the [native resource copy savings](static.md).
