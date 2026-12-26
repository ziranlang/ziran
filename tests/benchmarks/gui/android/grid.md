# Rounded image grid on the Moto e6 play

Run `sh tests/benchmarks/gui/android/grid.sh` from the Ziran root. It builds the ARMv7 renderer with the Android NDK, takes the shared phone lock and runs an offscreen GLES test on the attached Moto. The temporary binary is removed on exit. The test uses generated textures and leaves the gallery alone.

## Results on the PowerVR Rogue GE8320

The [paired benchmark](https://git.waozi.xyz/ziran/ziran/commit/07f0d3f5b4280bc0e2e8b8002cc7ee243ba507c1) measured the [translated fill shader](https://git.waozi.xyz/ziran/ziran/commit/4d87d1562ef49d1f89a7ebace1a1ad4fb13f5357) at 720 × 1560. Each path drew the same 180 frames after 30 warmup frames. The largest channel difference across the full comparison frame was 0 out of 255.

| Path | Frames/s | Median | p95 | Worst | Over 16.67 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| General | 63.50 | 15.59 ms | 17.20 ms | 18.26 ms | 16/180 |
| Translated fill | 142.89 | 6.89 ms | 8.04 ms | 9.16 ms | 0/180 |

The grid has three columns, 30 distinct resident 256 × 256 textures, and rounded 238 × 238 placeholders and images. The scene moves 24 pixels per step. Each step advances the scene once and draws it twice, alternating which shader goes first. Each time includes the shared movement cost and waits for `glFinish` after drawing. The test checks that the pattern moves and compares both framebuffers at the end of warmup.

These numbers measure rendering capacity. The test excludes decoding, app work, window swaps and panel refresh. Use Photos’ physical scrolling trace to measure visible presentation intervals.
