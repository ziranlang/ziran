# Lua frontend, love module and Shovey on Ziran; Entity and Dew in C

## Context

Ziran (`/mnt/storage/Projects/ziran`) is the C implementation that replaced the earlier Ziran/Kryon. Today it compiles only TypeScript/TSX into ZX images. C modules reach ZX only through `service("name")`, which passes strings through a 1 MiB buffer. That is fine for HTTP and much too slow for a graphics API that runs thousands of calls per frame.

The owner wants:

- a clean, modular Ziran with familiar APIs;
- Lua as a first-class frontend next to `.ts`/`.tsx`, compiled to ZX;
- a LÖVE-style `love` module written in C, for easy vibe coding (Ziran's own module, not LÖVE itself);
- modules written in C so that every frontend can use them;
- Shovey ported as a 1:1 remake of the legacy Ziran/Kryon game (`legacy/waozixyz/games/shovey`, about 33.6k lines), written in Lua against the love API, living at `tao/apps/waozi/shovey`;
- Entity and Dew rewritten in C, including their screens, because many apps use them.

## Owner decisions (2026-12-09)

- **Lua is compiled to ZX by Ziran's C compiler.** It is not an embedded Lua VM.
- **Dialect: Lua 5.1 with LuaJIT extensions** (`goto`, the `bit` library, `\x`/`\z` escapes), but without `ffi`. Optional Nelua/Luau-style type annotations come later. I looked at Nelua and decided against it:
  - it has no dynamic tables and no dynamic typing, so LÖVE-style code does not compile;
  - its compiler and its `##` preprocessor need Lua at build time;
  - its value records and pointers do not map onto ZX's tagged, garbage-collected values.
- **Platforms: Linux first, then Android, then Web.**
- **Entity and Dew move to C, with their screens**, built through a C UI API. The same screens then open in Lua/love games, in TSX apps (Habits) and in C apps. The TS versions are retired once the C versions reach parity.
- **`modules/crypto` and `modules/mesh` are ported to C** with wire bytes unchanged. Their TS entries become thin typed interfaces over the C code, so Habits, Practice and Diary keep working.
- **All modules move to C** (owner, later on 2026-12-09), so TS/TSX, Lua and C programs share one implementation. This includes `mui`. Generic logic lives in the module it belongs to: love's random generator, noise and color-byte conversion move into `modules/math`, and love binds to them. Modules share C code through their dependencies' headers, never copies. See Phase 6b.
- **mui in C is the shared UI layer for every frontend** (owner, 2026-12-09 evening). Buttons and pressed states, icon buttons versus plain icon-with-text displays, lists, dialogs, popovers, inputs and the theme live once in mui's C on core UI nodes. TSX, Lua and C use them through thin entries, and love's UI uses the same mui components instead of its own. Core UI issues (such as Android pressed state) are fixed there for all apps.

## Architecture

```
 .lua  ──┐                         ┌── C modules (love, audio, gl, crypto, mesh, entity, dew)
 .ts   ──┼─ C frontends ─► ZX image ┤   called through native imports (typed, no string marshalling)
 .tsx  ──┘   (one linker)           └── interpreter │ generated native C │ browser runtime
```

- Lua and TS modules import each other through ZX:
  - Lua uses `require("./x")` to load a `.ts`, `.lua` or `.zx` module;
  - TS uses `import x from "./x.lua"` and gets the module's returned value.
- Each C module ships three things: its C sources, a descriptor that lists its natives, and a typed TS entry. Lua uses the same ZX entry, so there is one binding for all frontends.
- Every capability is its own repository under `modules/<name>`, following `tools/packages/workflow/package.yml`. Core `src/` gets only generic hooks.

## Open work in the core (landed: Ziran 36cc28b, 438203a, f10bc9e, 10afce2, 5a41745, 989c5db, 89edf5a)

- Lua: `newproxy` and `__gc` finalizers, the `io` library
  and the rest of `debug`, fast paths for `pairs`/`ipairs`.
- Coroutines in the browser runtime (explicit frames).
- Lua in the browser: the Lua instructions in `src/platform/web/runtime.ts`
  (coordinate with the helper that holds that file).
- Optional Nelua/Luau-style type annotations with typed `.zx.d.ts` exports.
- Move the hardcoded `three` and `avif` cases in `src/compiler/build.c` onto
  `native.json` descriptors.

## Phase 3: Windowing and audio for love

- love.audio plays through `modules/audio` (Opus/WAV, PulseAudio mixer);
  Ogg Vorbis and MP3 decoding are still missing there.
- love owns its window and GL surface on each platform, like LÖVE itself:
  X11 + EGL + OpenGL ES 3 first. Presenting directly avoids per-frame
  readback.

## Phase 4: `modules/love` (C, Linux)

The C core is split into one folder per subsystem. Each subsystem is exported as natives, and the typed entry `love.ts` assembles the `love` table. Lua sees that table as the global `love`.

**Subsystems:**

- **graphics:**
  - a batched GLES3 2D renderer;
  - drawing calls: `rectangle`, `circle`, `ellipse`, `arc`, `line`, `polygon`, `points`, `print`/`printf`, `draw`;
  - objects: `Image`, `Quad`, `SpriteBatch`, `Canvas`, `Shader` and `Font`/`Text`;
  - state: transform stack, color, blend modes, scissor, stencil, line width and style.
- **text rendering:** a stb_truetype glyph atlas.
- **window, event, keyboard and mouse:** keyboard covers key constants and scancodes.
- **touch, timer and filesystem:**
  - filesystem reads the game source from embedded resources;
  - it writes to a save directory per identity.
- **image:** decodes images to RGBA through `x11_image_pixels` (`src/platform/x11/images.h`).
- **math:** `RandomGenerator`, noise, `triangulate`, `BezierCurve` and `Transform`.
- **system, data, sound and audio:** sound and audio are built on `modules/audio`.

**Game loop.** The default `love.run` loop lives in C:

1. `load`
2. pump events
3. `update(dt)`
4. clear
5. `draw`
6. present

`conf.lua` is honored, and games can override `love.run`.

**Documentation.** `modules/love/README.md` lists the implemented API and where it differs from LÖVE 11.5.

## Phase 5: Shovey on Linux (`apps/waozi/shovey`, Lua)

- Port the legacy solver's goal-chain search and check the spare-crate fixture for automatic editor proofs.
- Match the remaining legacy layouts, typography and screen animations.
- Reconnect Classic's automatic level updates to the published campaign service.
- Port Island gameplay through a private source and asset distribution path. The legacy public player contains the Classic and Editor covers. Preserve the Island save records and identifiers.
- **Not in this phase.**
  - Features that need accounts land in Phase 7: account, Dew purchases and the paid Island unlock.
  - Android packaging lands in Phase 8.

## Phase 6: `modules/crypto` and `modules/mesh` in C

- Port SHA-256, HMAC, HKDF, XChaCha20-Poly1305, the byte codecs and the full Mesh protocol (keys, auth, challenge/login, backups, recovery, origin and sessions) to C.
- Argon2id, Ed25519 and ML-DSA-44 already have C providers; switch them from services to natives.
- The TS entries keep their exported names and types.
- **Verification:**
  - byte-for-byte against the current TS output and the real Mesh server;
  - the existing Habits, Practice and Diary checks must still pass.

## Phase 6b: every remaining TS module in C

**Lane 1: core and data modules** (one task, worked through as a queue)

Landed: browser C natives (a114253), `modules/math` (803ea96), the twelve core and data modules, `crypto`, `ed25519`, `mldsa44`, `argon2id` and Mesh's account protocol, published in the 55-module SDK cohort (a9424da).

Open, from the module audit (portable TS logic still to move to C, browser-only adapters stay):
1. `storage` (verified, landing), then `http`.
2. `app`, `process`, `files`, `clipboard`, `private-storage` and the small wrappers (`assets`, `audio`, `migrate`, `namespace`, `place`, `print`, `tasks`).
3. `raster`, `paint`, `graphics`, `oqs`, and the thin facades of `embedded-app`, `gnumeric`, `kanban`, `terminal` and `three`.
4. Mesh beyond the account protocol (about 6,900 lines: authorization, records and sync, social, releases, rewards), staged by contract.

**Lane 2: UI modules** (one task, worked through as a queue)

Landed: the shared mask and shadow painter for the X11 and Android hosts (4f8f135).

1. `modules/ui` in C (first, because mui imports it).
2. Switch `love/ui_paint.c` onto the shared painter after the Shovey profile fixes land.
3. `mui` in C. Components are built with `zx_ui_element` (`src/zx/ui/builder.h`), and the CSS stays as CSS resources. The class names, roles and behavior that apps rely on stay the same. The change lands only once lane 1's browser ABI works for it.
4. `charts`, `icons`, and the TS parts of `theme` and `scroll`.

**Rules for both lanes:**

- Exported TS names and types stay unchanged. The TS entry becomes a thin typed interface over the natives, and Lua uses the same entry.
- Output and wire bytes match the TS version.
- `web.ts` remains only for providers that need a browser API.

**Verification:**

- `make check` and `npm run format:check`;
- the consuming apps' existing checks on Linux, Android (`make android-parity`) and web;
- for love, `examples/love` on a private Xvfb display.

## Phase 7: Entity and Dew in C, with screens

- **C UI API (core).** Wire native closures and CSS resource imports into C-only UI entry points.
- **Entity and Dew** are rewritten in C on top of crypto, Mesh, storage and HTTP. Entity covers the profile, sign-in, backups, recovery and pictures. Dew covers the wallet, packs, pricing, referrals and verified purchases.
- **Consumers.**
  - Habits embeds the C Entity screens through its existing provider contract.
- **Retirement.** The TS sources are removed only after the C versions reach parity.
- **Shovey completion.** This phase finishes the Shovey account features: the account screen, Dew, the Island purchase and protected package delivery.

## Phase 8: Android

Lua's runtime and standard library already run on Android: the basics,
coroutines and tables conformance programs, compiled with the NDK, pass on
the armv7 Moto (coroutines use the assembly context switch). love's text
uses stb_truetype, so it needs no FreeType there. Landed (love 0bd475e,
audio 12023a2, Ziran b404be9): the GLES surface host with touch, APK asset
reads, the AAudio sink and NativeActivity packaging. Open: installing the
love test game on the Pixel, then Shovey's APK editions.


Add the Android parts of `gl`, `audio`, `love` and Lua coroutines (aarch64 and armv7). Ship Shovey's three editions:

- the normal edition, published again as `-fdroid` with no Google libraries;
- `-gplay`, the only edition with Play Billing through Dew.

The package ID and signing key stay the same, so the update installs over existing data. Install the build on the desktop-connected Pixel, resolved with the `devices` tool.

## Phase 9: Web

- **C modules in the browser:**
  - C modules compile to wasm with a value/handle ABI between the browser runtime and wasm;
  - graphics runs on WebGL2 and audio on WebAudio;
  - Lua runs in `runtime.ts`, with coroutines as explicit frames.
- **Deploy:** Shovey goes to Cloudflare Pages `shovey` at https://shovey.xyz.
- **Verify on the real domain:** check the deployed revision and that the game is playable there.

## Reuse

- `modules/three/x11.c`: the EGL and compositing code that becomes `modules/gl`.
- `ZxNative` / `ZxFunction.native` (`src/zx/runtime.h`, `src/zx/value.c:886`): native dispatch.
- `src/compiler/services.c` and `modules/host`: the pattern for selecting providers.
- `x11_image_pixels` and the `x11_image_decoder` hook: RGBA decoding.
- `modules/i18n`, `modules/storage`, `modules/http`, and the existing C providers in `modules/argon2id`, `ed25519`, `mldsa44` and `oqs`.
- The legacy Shovey sources and assets are the behavior reference. The legacy Ziran Lua package tests (`legacy/ziranlang/packages/lua/tests/lua/*.lua`) are a conformance check, read only.

## Verification (each milestone is committed and pushed as Waozi)

- **Lua:**
  - the legacy Lua package's eight scripts (basics, coroutines, env, errors, mathlib, metatables, strings, tables);
  - the official Lua 5.1 test suite, downloaded into ignored `build/`;
  - each run under `ziran run` (interpreter) and as a native build.
- **Interop:** a temporary check in which a `.lua` module imports a `.ts` module and the other way round, deleted afterwards.
- **Existing checks:** `make check` and `npm run format:check` stay green, and `three` still renders `examples/three` after its move onto `gl`.
- **love:** a small `examples/love/main.lua` (shapes, image, font, input, sound), run on a private Xvfb display.
- **Shovey parity:**
  - compare the legacy player and the new one screen by screen on private Xvfb, at the same window sizes, levels and inputs: title, Classic map, levels, slides, editor, shop and Island;
- **Crypto and Mesh:** byte-compare against the TS output, run a live login and backup against the real Mesh server, and keep the existing Habits checks green.
- **Reporting:** report local tests as local tests. After each push, say "pushed, CI not checked yet".

## Out of scope

- A Windows host. The legacy game shipped Windows builds, but Ziran has no Windows platform.
- LuaJIT `ffi` and the `jit` library.
