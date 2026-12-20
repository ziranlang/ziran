# Native dynamic AVIF regression

Run from the SDK root, serializing with other heavy work:

```sh
flock /tmp/zx01-perf.aI5Mzl3l/bench.lock make -j1 build/ziran-compile
flock /tmp/zx01-perf.aI5Mzl3l/bench.lock python3 tests/native-dynamic-avif/run.py --artifacts /tmp/native-dynamic-avif
cc -std=c99 -Isrc tests/native-dynamic-avif/features.c src/compiler/codegen/native/native_features.c -o /tmp/native-avif-features
/tmp/native-avif-features
```

Requires Xvfb, xdotool, ImageMagick, avifenc and the native SDK dependencies.
The runner generates a tiny lossless AVIF with two colored quadrants and a
transparent half. It compiles the TSX and C application bodies into ZX01 and
native executables, using the actual assets client and Linux provider. Neither
consumer statically imports an image. It captures only a private Xvfb window,
checks colored and transparent regions, saves PNG evidence, graph dumps and
pixel counts outside Git, and terminates its processes. A missing decoder must
fail the colored pixel assertions even if the window opens normally.

The temporary app resolves the assets wrapper and client directly from the SDK
checkout and stages the unchanged Linux provider sources under its declared
service directory. No alternate provider or asset implementation is involved.
Native UI builds with the assets service conservatively include image and AVIF
capabilities because runtime paths do not expose their MIME types to the linker.

`--compiler PATH` permits comparison with an earlier compiler binary without
rebuilding it. Build the current SDK first for ordinary regression runs.
The small capability test additionally checks explicit decoder use, both service
instruction forms, unrelated providers, static resource MIME and headless builds.
