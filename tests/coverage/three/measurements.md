# Three r180 local measurements

Of 3,088 inventory entries, 3,080 matched on both ZX and native (99.74%). The original gap was 272. This pass closed 50 of the last 58 entries, including all 14 loader gaps. Each covered entry compares the same probe against the pinned Three package or its offline browser execution. A match covers the tested observations only.

## Remaining eight

The portable canvas does not expose the owning GLES context or its external resource handles. The native window host has a separate program registry. Compiling there would not populate the Three renderer’s program cache.

- Shader preparation requires `WebGLRenderer.compile`, `compileAsync`, `PMREMGenerator.compileCubemapShader` and `compileEquirectangularShader`.
- Context lifecycle requires `forceContextLoss` and `forceContextRestore`.
- External attachments require `setRenderTargetFramebuffer` and `setRenderTargetTextures`.

Loader checks use cached assets with host decoding. XR checks drive pose events. Offscreen tests cover unlit triangles, 2D RGBA transfers and selected environment samples. The CPU roughness filter differs from WebGL. ShapeUtils covers simple polygons and holes. Separate shape and extrusion cap generation still has limitations with holes.

## Matched ZX benchmarks

Each row uses five local rounds. Baselines are medians recorded before the respective changes. The current times come from reruns of the same workloads. The scripts compare every recorded value with r180. Short runs vary with host load and millisecond timer resolution. These ratios include changes to the runtime between runs.

| Workload | Checked values | Baseline revision | Before ms | Five rounds in ms | Median ms | Ratio |
| --- | ---: | --- | ---: | --- | ---: | ---: |
| Stable keyframe order | 76,800 | `b4dc044` | 1,080 | 10, 10, 9, 10, 9 | 10 | 108× |
| Bounds from arrays | 180 | `b382daa` | 143 | 7, 5, 6, 5, 6 | 6 | 23.8× |
| Bounds from attributes | 180 | `b382daa` | 179 | 13, 11, 10, 12, 10 | 11 | 16.3× |
| Matrix multiplication and output | 655,360 | `b382daa` | 86 | 36, 36, 38, 35, 38 | 36 | 2.4× |
| Positions | 61,440 | `6a0e1be` | 149 | 8, 7, 6, 7, 7 | 7 | 21.3× |
| Normals | 61,440 | `49ff6ff` | 123 | 11, 8, 7, 8, 8 | 8 | 15.4× |
| Property binding | 327,685 | `21839f1` | 81 | 48, 44, 44, 45, 44 | 44 | 1.8× |
| Curve path | 10,240 | — | — | 3, 3, 3, 3, 3 | 3 | — |

The first property binding reruns took 70 and 78 ms. The later 44 ms median cannot be attributed solely to dispatch changes. Whole probe medians were 15 ms for 356 math observations, 28 ms for 219 spatial observations and 34 ms for 177 curve observations. These include setup and have no fixed baseline.

Run each benchmark separately from the Ziran root with `node --experimental-transform-types tests/coverage/three/<name>-bench.ts`, substituting `keyframe`, `math`, `transform`, `binding` or `path`.

## Implementation and reference commits

| Change | Three | Ziran tests |
| --- | --- | --- |
| Shared loader resources | [671ae09](https://git.waozi.xyz/ziran/three/commit/671ae096702c8104b212da67f2a048c78d18f60a) | [f4bf39e75](https://git.waozi.xyz/ziran/ziran/commit/f4bf39e7583c54b87fe7e9ae628202ac3c1c90a7) |
| Async loaders | [21839f1](https://git.waozi.xyz/ziran/three/commit/21839f17fb44f412e236f2b36da03666f042e214) | [daa9b9605](https://git.waozi.xyz/ziran/ziran/commit/daa9b96054cd2d67e2386bf023fd121c1fd015b1) |
| Property binding | [3e536b2](https://git.waozi.xyz/ziran/three/commit/3e536b20933abfa314bbfbad5f303c7efaa85b93) | [cb4edd6db](https://git.waozi.xyz/ziran/ziran/commit/cb4edd6db4cf27954ebfd2ca2b14d6f2de866bb9) |
| Typed tracks | [ffed22a](https://git.waozi.xyz/ziran/three/commit/ffed22a7b91a7cfff6b863ebf78328c782fc3b3e) | [4412d041f](https://git.waozi.xyz/ziran/ziran/commit/4412d041fb9d94260c76ea75750968bbe980ffd4) |
| Mesh and sprite picking | [942a8c1](https://git.waozi.xyz/ziran/three/commit/942a8c135093f0d8c72e884a01a9d91a66bcbb6f) | [9402eaa8f](https://git.waozi.xyz/ziran/ziran/commit/9402eaa8f70109a124b520c45c977c197abfa69f) |
| Batch sorting and shadows | [67379da](https://git.waozi.xyz/ziran/three/commit/67379dae6f5fc57f75864ecf8c93519dfef06923) | [e4bca4582](https://git.waozi.xyz/ziran/ziran/commit/e4bca4582145ea75686d72523f6b1636b69efe4e) |
| Triangulation | [432938f](https://git.waozi.xyz/ziran/three/commit/432938f389a10a9cdb075210b5ff6749fdcdf4b9) | [73cc95de2](https://git.waozi.xyz/ziran/ziran/commit/73cc95de2eafebe45865c473bedb842d81d73174) |
| Cube camera, image URLs and cache keys | [b45be4d](https://git.waozi.xyz/ziran/three/commit/b45be4dde7c49875044b63c14aed5620eb821d75) | [596f8f9b1](https://git.waozi.xyz/ziran/ziran/commit/596f8f9b1cf0e6a7965960d98a53d6156c26f757) |
| XR tracking | [8286797](https://git.waozi.xyz/ziran/three/commit/82867970a749b2fe127317ea266959dfa79e7186) | [61b693f8e](https://git.waozi.xyz/ziran/ziran/commit/61b693f8ebc4b0e27355cdd84684f6bf9e2f35fc) |
| Texture transfers and readback | [95904ab](https://git.waozi.xyz/ziran/three/commit/95904ab1c2a125ccc365e35be526c3f83a058d1d) | [54c4f9021](https://git.waozi.xyz/ziran/ziran/commit/54c4f9021a366d28cb6f225190921bdb1aacfbf8) |
| Cube maps | [e5d9af0](https://git.waozi.xyz/ziran/three/commit/e5d9af055a0d0f204d7df37e8470a3483b8e286c) | [08d0377c9](https://git.waozi.xyz/ziran/ziran/commit/08d0377c98192dcba8d43cad000d4f008bcef53c) |
| Render queues and animation loop | [8ca8a20](https://git.waozi.xyz/ziran/three/commit/8ca8a20e7817d2553687787927ea497ea8a4be65) | [4dc8ccd8c](https://git.waozi.xyz/ziran/ziran/commit/4dc8ccd8c1c527d83e241d379405a0770d8dcda8) |
| Direct triangles and scene capture | [6ff1fd8](https://git.waozi.xyz/ziran/three/commit/6ff1fd8b593c71e63e27e62ab58051a15018019d) | [cc581fbf9](https://git.waozi.xyz/ziran/ziran/commit/cc581fbf91d83d52bde8d50f0a1daa299eadd2e5) |
