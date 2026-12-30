# Shader validation

`python3 tests/coverage/shaders/inventory.py` downloads the pinned Khronos and W3C documents, verifies their SHA-256 digests and regenerates both inventories. Install Poppler `pdftotext` and curl. The denominator combines selected validation rules with distinct built-in names extracted from GLSL chapter 8 signature lines and WGSL chapter 17 single-name code headings. Grouped headings, overloads, extensions, runtime behavior, rendering and pipeline linking are outside this inventory. A passing row describes only the listed inputs.

`npm run coverage:glsl` compares C99 `zs_validate` acceptance against the checksum-pinned Linux glslang executable in the Ziran cache (or `GLSLANG`). `npm run coverage:wgsl` uses uv, wgpu 0.28.1 and the default WebGPU adapter to check module creation. Every fixture declares main in the specified stage. Missing reference tools stop the run. The suite checks C99 diagnostics are present for rejection and empty for acceptance. It does not compare message wording.

For each `LANG` (`glsl` or `wgsl`), run from the SDK root, with no changes to measured inputs between steps.

```sh
python3 scripts/site_coverage.py capture "$LANG" --output "/tmp/$LANG-inputs.json"
npm run "coverage:$LANG" -- --output "/tmp/$LANG-report.json"
python3 website/scripts/site_reports.py update --inputs "/tmp/$LANG-inputs.json" --report "/tmp/$LANG-report.json"
```

Each inventoried function gets a call with arguments from `signatures.py` or a scalar probe in `run.py`. A reference rejection of an intended positive built-in call is unresolved. This includes unsupported reference extensions. Such a call cannot produce a passing feature. The runner returns a nonzero status on a newly observed mismatch and preserves the report for inspection.

GLSL `subpassLoad` uses Vulkan mode and writes SPIR-V only inside the temporary runner directory. The WGSL comparison requests the adapter's subgroup feature when available. Naga in this version exposes subgroup calls through the device feature and rejects the `enable subgroups` directive. The two validators receive identical source.
