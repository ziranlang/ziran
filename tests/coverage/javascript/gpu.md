# JavaScript graphics comparisons

The WebGPU and WebGL cards group distinct entries in the JavaScript library inventory. A second case for a member can expose another failure without increasing the number of covered entries. The details view keeps untested entries visible and supports filtering by backend.

## What the probes exercise

- `gpu-properties.ts` and `gpu-receivers.ts` check Web IDL accessors, receiver validation, error realms and argument conversion order. These checks can pass without executing a shader.
- `gpu-hardware.ts` interrupts dictionary conversion with a throwing getter and then retries with a valid descriptor. The successful call must complete without a validation error. The same file tests WebGL2 normalized 16-bit texture uploads.
- `gpu-bindings.ts` checks valid layouts and invalid resource bindings against the device's validation scopes.
- `gpu-readback.ts` submits queue work and compares mapped bytes with Chromium. It covers buffer and texture copies, render attachment clears, compute storage writes and scissored triangle rendering.

## CPU and hardware runs

Set `ZIRAN_COVERAGE_GPU=cpu` in the JavaScript measurement environment to use Chromium's software path. `ZIRAN_COVERAGE_GPU=hardware` requests Vulkan hardware. The reference checks the selected adapter class. Without an override the launcher inspects available Vulkan devices. A missing adapter cannot satisfy the device probes.

The standalone HTML provider implements a CPU subset in C99. It uses traced buffers and textures and validates resources again at submission. The portable browser path uses the browser's implementation. A successful portable run alone provides no evidence about standalone execution.

For focused standalone diagnostics run `./ziran run tests/ui/dom_gpu_dispatch.ts` and `./ziran run tests/ui/dom_gpu_draw.ts`. Both tests inspect mapped output after submission. The other `tests/ui/dom_gpu_*.ts` cases exercise lifecycle, invalid operations, shader diagnostics, timestamps, bundle replay and transfers.

## Limits

The CPU evaluator accepts a restricted WGSL grammar. Compute execution supports straight-line unsigned integer kernels with storage arrays. Triangle drawing supports a single float vector vertex attribute and constant fragment color on a single-sample RGBA8 or BGRA8 unorm attachment. Accepting a pipeline descriptor does not establish drawing support for its blend, multisample or depth-stencil settings. The comparisons are API examples and do not constitute WebGPU conformance testing.
