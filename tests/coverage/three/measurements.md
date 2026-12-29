# Three r180 local measurements

The focused audit passed 3,088 of 3,088 public inventory entries. It closed the original gap of 272. The portable run matched 3,080 on both ZX and native (99.74%). The compiled ZX module on the web runtime matched the remaining eight in WebGL2. This measures the observations below. It does not establish every behavior or branch on every backend.

## WebGL2 checks

The regular Three suite runs both sets of checks. It uses one `three.zx` module for the portable clients and the offline WebGL2 comparison. The eight graphics cases have only a `webgl2` backend. A missing context or failed comparison aborts measurement. The report includes the source capture, portable artifact hashes and separate WebGL2 module, bundle and observation hashes.

```sh
npm run coverage:three -- --require-complete --output "$HOME/.local/share/ziran/coverage/three.json"
```

Run `node --experimental-transform-types tests/coverage/three/full.ts` to check the exact inventory and backend split, or use `webgl.ts` for the graphics checks alone.

The same script exercised Three r180 and the compiled module on separate Chromium WebGL2 canvases using SwiftShader. It checked 6,144 RGBA bytes across six frames and 48 half-float components across twelve projection samples exactly.

- `forceContextLoss` and `forceContextRestore` triggered browser events, invalidated an existing buffer, restored the original frame and allowed a new material color to draw.
- `setRenderTargetFramebuffer` and `setRenderTargetTextures` selected the supplied GL objects. Drawing into a second target preserved the first target’s pixels.
- `compile` and `compileAsync` linked programs reused by the next draws. The tests check material membership and the resolved scene.
- `compileCubemapShader` and `compileEquirectangularShader` linked distinct samplers once each. Projection draws reused the programs with matching linear output and returned the expected face colors.

These eight checks require a supplied WebGL2 context. Native headless execution lacks the browser context and external GL handles. The web adapter handles unlit geometry, basic raw shaders, 2D attachments and sharp RGBA8 environment projection. Roughness levels still use the shared CPU filter.

Loader checks use cached assets with host decoding. XR checks drive pose events. Offscreen tests cover unlit triangles, 2D RGBA transfers and selected environment samples. The CPU roughness filter differs from WebGL. ShapeUtils covers simple polygons and holes. ShapeGeometry and ExtrudeGeometry use the same triangulator. The mesh probe compares a concave plate with two holes and a separate island with one hole against r180. It checks each cap’s area and winding, probes the holes, notch and gap for unwanted triangles, and checks wall area and signed volume for straight extrusions. Beveled extrusions are checked at both cap planes.

## Matched ZX benchmarks

Each row uses five local rounds. Baselines are medians recorded before the respective changes. The current times come from reruns of the same workloads. The scripts compare every recorded value with r180. Short runs vary with host load and millisecond timer resolution. These ratios include changes to the runtime between runs.

| Workload | Checked values | Baseline revision | Before ms | Five rounds in ms | Median ms | Ratio |
| --- | ---: | --- | ---: | --- | ---: | ---: |
| Stable keyframe order | 76,800 | `b4dc044` | 1,080 | 10, 9, 9, 9, 9 | 9 | 120× |
| Bounds from arrays | 180 | `b382daa` | 143 | 6, 5, 6, 5, 5 | 5 | 28.6× |
| Bounds from attributes | 180 | `b382daa` | 179 | 13, 10, 9, 9, 9 | 9 | 19.9× |
| Matrix multiplication and output | 655,360 | `b382daa` | 86 | 44, 39, 40, 37, 35 | 39 | 2.2× |
| Positions | 61,440 | `6a0e1be` | 149 | 7, 6, 7, 7, 6 | 7 | 21.3× |
| Normals | 61,440 | `49ff6ff` | 123 | 9, 8, 8, 8, 7 | 8 | 15.4× |
| Property binding | 327,685 | `21839f1` | 81 | 49, 45, 46, 48, 48 | 48 | 1.7× |
| Shape and extrusion construction | 160 meshes | `715cd75` | 37 | 9, 8, 8, 9, 10 | 9 | 4.1× |
| Curve path | 10,240 | — | — | 3, 3, 3, 3, 3 | 3 | — |

Each shape round constructs 16 flat and 16 straight extruded meshes from the same two shapes. The timer excludes shape setup and verification. All 160 mesh summaries matched r180 exactly. The initial baseline rounds took 37, 32, 40, 39 and 33 ms. A second baseline run took 56 ms at the median. The ratio uses the faster baseline. The benchmark checks overridden samplers and compares the serialized position, normal, UV and index buffers for flat, straight and beveled meshes against the baseline digest outside the timed loop.

The first property binding reruns took 70 and 78 ms. The latest 48 ms median cannot be attributed solely to dispatch changes. Whole probe medians were 11 ms for 356 math observations, 21 ms for 219 spatial observations and 23 ms for 177 curve observations. These include setup and have no fixed baseline.

Run each benchmark separately from the Ziran root with `node --experimental-transform-types tests/coverage/three/<name>-bench.ts`, substituting `keyframe`, `math`, `transform`, `binding`, `shape` or `path`.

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
| Context loss and restoration | [14c8353](https://git.waozi.xyz/ziran/three/commit/14c8353b579ec17f630392951cd815534be68148) | [ddd926d96](https://git.waozi.xyz/ziran/ziran/commit/ddd926d966befb687c57663b86df11b93dadc87d) |
| External attachments | [b7e3b0a](https://git.waozi.xyz/ziran/three/commit/b7e3b0af976ec4b0d5765b62aaa5139ca63aa0af) | [a890c361e](https://git.waozi.xyz/ziran/ziran/commit/a890c361e513b36c7c753b73b1646f9cc82449fa) |
| Program preparation | [00e2e9f](https://git.waozi.xyz/ziran/three/commit/00e2e9f60ce77e78da02f22462f60b99f2c88d56) | [4aa46a170](https://git.waozi.xyz/ziran/ziran/commit/4aa46a17077c359abc22d829807321468024a26c) |
| Environment projection | [d820c21](https://git.waozi.xyz/ziran/three/commit/d820c21d8c2d8d8d7632826b8152240a377dfd61) | [d2be3f372](https://git.waozi.xyz/ziran/ziran/commit/d2be3f37290cc318b654866ea5efc4c2ced63855) |
