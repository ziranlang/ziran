# Lua frontend, love module and Shovey on Tao; Entity and Dew in C

## Context

Tao (`/mnt/storage/Projects/tao`) is the new C implementation of Ziran/Kryon. Today it compiles only TypeScript/TSX into ZX images. C modules reach ZX only through `service("name")`, which passes strings through a 1 MiB buffer. That is fine for HTTP and much too slow for a graphics API that runs thousands of calls per frame.

The owner wants:

- a clean, modular Tao with familiar APIs;
- Lua as a first-class frontend next to `.ts`/`.tsx`, compiled to ZX;
- a LÖVE-style `love` module written in C, for easy vibe coding (Tao's own module, not LÖVE itself);
- modules written in C so that every frontend can use them;
- Shovey ported as a 1:1 remake of the legacy Ziran/Kryon game (`legacy/waozixyz/games/shovey`, about 33.6k lines), written in Lua against the love API, living at `tao/apps/waozi/shovey`;
- Entity and Dew rewritten in C, including their screens, because many apps use them.

## Owner decisions (2026-12-09)

- **Lua is compiled to ZX by Tao's C compiler.** It is not an embedded Lua VM.
- **Dialect: Lua 5.1 with LuaJIT extensions** (`goto`, the `bit` library, `\x`/`\z` escapes), but without `ffi`. Optional Nelua/Luau-style type annotations come later. I looked at Nelua and decided against it:
  - it has no dynamic tables and no dynamic typing, so LÖVE-style code does not compile;
  - its compiler and its `##` preprocessor need Lua at build time;
  - its value records and pointers do not map onto ZX's tagged, garbage-collected values.
- **Platforms: Linux first, then Android, then Web.**
- **Entity and Dew move to C, with their screens**, built through a C UI API. The same screens then open in Lua/love games, in TSX apps (Habits) and in C apps. The TS versions are retired once the C versions reach parity.
- **`modules/crypto` and `modules/mesh` are ported to C** with wire bytes unchanged. Their TS entries become thin typed interfaces over the C code, so Habits, Practice and Diary keep working.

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
- Every capability is its own repository under `tao/modules/<name>`, following `tools/packages/workflow/package.yml`. Core `src/` gets only generic hooks.

## Open work in the core (landed: Tao 36cc28b, 438203a, f10bc9e, 10afce2, 5a41745)

- Lua: `load`/`loadstring`/`dofile` (link the Lua frontend into programs that
  use them and interpret their functions), `getfenv`/`setfenv`, `newproxy`
  and `__gc` finalizers, the `io` library and the rest of `debug`, fast paths for
  `pairs`/`ipairs`.
- Coroutines in the browser runtime (explicit frames).
- Lua in the browser: the Lua instructions in `src/platform/web/runtime.ts`
  (coordinate with the helper that holds that file).
- Optional Nelua/Luau-style type annotations with typed `.zx.d.ts` exports.
- Native modules in the browser: compile C modules to wasm with a value ABI.
- Move the hardcoded `three` and `avif` cases in `src/compiler/build.c` onto
  `native.json` descriptors.

## Phase 3: Windowing and audio for love

- love.audio plays through `modules/audio` (Opus/WAV, PulseAudio mixer);
  Ogg Vorbis and MP3 decoding are still missing there.
- love owns its window and GL surface on each platform, like LÖVE itself:
  X11 + EGL + OpenGL ES 3 first. Presenting directly avoids per-frame
  readback. Entity and Dew screens (Phase 7) are painted into the love
  window by a GL painter for Tao scenes instead of compositing two hosts.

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

**Hosting.**
- The game draws into a GPU-surface element (from `modules/gl`) inside the Tao UI host, so Tao UI screens (Entity and Dew) can overlay the game.
- A bare `main.lua` gets a full-window game surface as its default root.

**Documentation.** `modules/love/README.md` lists the implemented API and where it differs from LÖVE 11.5.

## Phase 5: Shovey on Linux (`apps/waozi/shovey`, Lua)

- **Source layout.**
  - The Lua modules mirror the legacy module boundaries: `rules`, `engine`, `pieces`, `levels`, `shovey_board`, `solver/*`, `hints`, `progress`, `rewards`, `collectibles`, `world_map_*`, `title`, `shop`, `settings`, `editor/*` and `island/*`.
  - Screens are drawn with `love.graphics`, using the same layout metrics, sprites, fonts and animations as the legacy Kryon screens. Examples: the 0.06 s slide steps and swipe/pad/keyboard controls in `src/shovey_view.zi` and `src/controls.zi`.
- **Content and data.**
  - The level JSON files, the sprite atlas, the art and the 12 locale catalogs are embedded resources. Translation lookup uses `modules/i18n` through `require`.
  - Save records and their identifiers are unchanged. Existing legacy progress is imported once on first start.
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

## Phase 7: Entity and Dew in C, with screens

- **C UI API (core).** Add a C API (`src/zx/ui/` builder) that builds the same element trees TSX produces, using signals and native-closure handlers, and carries CSS resources such as the mui styles.
- **Entity and Dew** are rewritten in C on top of crypto, Mesh, storage and HTTP. Entity covers the profile, sign-in, backups, recovery and pictures. Dew covers the wallet, packs, pricing, referrals and verified purchases.
- **Consumers.**
  - Habits embeds the C Entity screens through its existing provider contract.
  - Shovey opens them over the love surface.
- **Retirement.** The TS sources are removed only after the C versions reach parity.
- **Shovey completion.** This phase finishes the Shovey account features: the account screen, Dew, the Island purchase and protected package delivery.

## Phase 8: Android

Lua's runtime and standard library already run on Android: the basics,
coroutines and tables conformance programs, compiled with the NDK, pass on
the armv7 Moto (coroutines use the assembly context switch). love's text
uses stb_truetype, so it needs no FreeType there. Open: love's GLES surface
host, touch, APK assets and the AAudio sink (lane
glm-tao-lua-complete-love-platforms), then Shovey's APK editions.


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

- A Windows host. The legacy game shipped Windows builds, but Tao has no Windows platform.
- LuaJIT `ffi` and the `jit` library.
