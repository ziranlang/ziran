# Benchmark inputs checked on 26 December 2026

The [commands](../../README.md) reproduce the groups in the [platform index](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/benchmark-platforms.json) and the [runtime and GUI index](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/benchmark-pairs.json). This inventory records the inputs available before a release candidate was selected. The [diagnostic results](README.md) identify the runs that actually finished. No score is inferred from a build, a saved report or an available tool.

## Hosts

* Omega has an AMD Ryzen 9 9950X, 32 logical CPUs, 31 GiB of RAM and Linux 7.2.12+deb13-amd64. The host is shared. It matches the processor model in the earlier desktop microbenchmarks. The earlier ZX01 and GUI runs used CPUs 0 and 31 respectively. Browser tests use private displays and Chromium 156.0.8078.159. Earlier browser captures include 156.0.8078.114.
* Alpha was reachable and idle with an Intel Core i7-8700, 12 logical CPUs and 15 GiB of RAM. At inspection the SDK was at `29547543c`, 2,350 commits behind `d03056c21`, with local SDK and compiler changes. Shovey at `0a3d877` had local manifest and lock changes. The checked environment also lacked Java, stock LÖVE, LuaJIT, Uxn, Diary, Practice and Breeze. These checkouts were left intact and excluded from current measurements.
* The USB Moto e6 play runs Android 9 on ARMv7. The Android reports identify the model and ABI. The temporary packages use development signing. The stock LÖVE embed preserved six original DEX, resource and ARM files in a signed packaging check. Both grid probes passed compilation and signature verification. These checks ran on the build host.
* No native Windows host was available. The LÖVE Win64 comparison uses Wine on Linux and a checksummed UCRT64 toolchain. Its result belongs only to the compatibility entry.

## Page baselines

| Group | Earlier measurement | Inputs and comparison boundary |
| --- | --- | --- |
| [ZX01](../zx01-measured.json) | 21 Dec, 54 cells, 3,456 processes | Ten contracts. Native C, Uxn, Node WebAssembly, JVM and the LuaJIT library embedding. Node 22.24.0, OpenJDK 21, Clang and LLD 19 are available. The new references add two allocation and three scalar cells. Uxn has no f64 instruction. Lua CLI and Dis are absent and have no scored page pairs. |
| [CUI](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/cui-benchmarks.json) | 16 Dec, 8 scenes | Linux direct C and ZX, 57 frame hashes per scene. |
| [LÖVE Linux](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/love-benchmarks-linux.json), [web](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/love-benchmarks-web.json), [Android](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/love-benchmarks-android.json), [Wine](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/love-benchmarks-windows-wine.json) | 16 Dec, 24 per target | Stock 11.5, LuaJIT 2.1.1737090214 on Linux. The three pinned LÖVE.js files, embed APK and Win64 archive were fetched and checked. Keep the 64-call WebGL arithmetic batch separate from single native calls. |
| [React Native](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/react-native-benchmarks.json) | 16 Dec, 8 patterns | React Native Community template 0.88.1, release Hermes, Android platform 37.0, build tools 37.0.0 and NDK 28.2.13676358. The grid probe now reads the rendering surface. Compare the two apps within the new run. |
| [Material UI](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/mui-benchmarks.json) | 16 Dec, 30 interactions | Six Chromium examples. Check each example's source and stylesheet before comparing snapshots. |
| [WASM-4](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/wasm4-benchmarks.json) | 17 Dec, 9 cartridge workloads | Stock 2.7.1 in Chromium, 128 repeated calls and a seeded framebuffer check for each bracket. |
| [GUI](../gui-current-20261218.json) | 18 Dec, 2 complete app pairs | Counter and Account forms have both Linux and web observations. Practice and Breeze have native results only. Diary failed to build and Material UI was absent. The current catalog requests all six. |
| [Shovey rendered](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/shovey-benchmarks-linux.json) | 23 Dec, 7 alternating pairs on Alpha | ZX 1,724.481 ms and stock LÖVE 2,211.406 ms, 1.282×. The twofold goal requires twice the ZX median to fit inside the stock median of one verified capture. Campaign and phase times are separate. |
| [cleverWASM](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/cleverwasm-benchmarks-linux.json) | 17 Dec, 152 complete pairs of 162 | All 162 original Wasm hashes, exports, arguments and expected outputs were recovered from pinned archives with WABT 1.0.39. The separate [fixed baseline](../cleverwasm.json) defines the original 65. The 11 additional cases bring that subset to 76. A full refresh requires the exact JIT host hash in both reports. |

### Previously unpaired cleverWASM inputs

| Prior failure | Workloads |
| --- | --- |
| Requires the external host boundary | `calls/host-to-wasm`, `calls/wasm-to-host` |
| Process exit −6 | `compute/nalgebra-svd-solve`, `graphics/lyon-path-tessellate`, `text/tinyexpr-formula-eval` |
| Process exceeded 15 seconds | `crypto/zig-ed25519-verify` |
| AOT packaging failed | `edge/minijinja-template-render`, `text/sqlparser-query-ast` |
| wasm2c failed | `text/wasmparser-module-walk` |
| Incomplete reference native compilation | `serialization/tinygo-json-twitter-parse` |

### Other platform selections

The current paired runners require Android instrumentation for React Native, a browser for Material UI and WASM-4, Linux for the direct CUI host and Linux x86-64 for cleverWASM. No corresponding stock and ZX measurements are supplied for their other platform selections. Shovey's rendered Linux capture uses X11. The Linux result cannot supply the Windows, Android or web entries. These limits describe the benchmark protocols, independent of application portability.
