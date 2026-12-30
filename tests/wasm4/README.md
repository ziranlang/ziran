# Direct WASM-4 providers

Run the fresh C and TypeScript cartridge builds and private-display checks:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS HARMONY_DESKTOP_RECOVERY=0 tools/private-display python3 tests/wasm4/verify.py
```

Star Drift has a 32 KiB limit for both Python and TypeScript. The silent cartridge has a 20 KiB limit and both save-enabled entries have a 48 KiB limit. All five images must exclude the JSON codec, Lua, LÖVE, TypeScript wrappers and embedded resources.

This uses a private display and a uniquely named PulseAudio null sink selected only for the test process. For each focused entry it checks rendered window pixels, real X11 keyboard/mouse press and release delivery, PCM mixing and channel replacement, binary save round-tripping, and clean process/window closure after releasing the inputs. The monitor must contain nonzero float PCM. The sink is unloaded on exit; the desktop default remains unchanged. It does not establish audible speaker output. The cartridge prints success only after provider calls complete; mixer startup and playback failures throw.

Before starting the cartridge, the test copies an isolated old-format save from a LÖVE-style directory into the files library. The cartridge reads all 1,024 bytes (every byte value, repeated four times) before its first write, then exercises replacement and readback. The original save must remain unchanged. This validates the manual migration in the module README without granting the player access outside its workspace.

Run `node tests/wasm4/browser.mjs` with a current compiler, Emscripten and Chromium. The first launch on a fresh origin expects `W4_MIGRATION_FAIL` because no save exists yet. After checking the new save in IndexedDB, the test replaces it with the full legacy file while the cartridge is closed. The second launch must read every byte and persist the shorter replacement.

Reuse: retain the existing WASM-4 2.7.1 framebuffer/font implementation and tone synthesis (BSD-3-Clause, upstream ISC notices), using `host` window request and `audio/mix-client.h` rather than importing language adapters. Persistent byte files use `files/workspace`. No compiler or runtime behavior is changed.

Feature pruning: build `silent.ts` to `build/wasm4-silent.zx`, run `inventory.py`, then run `silent.py` and `star.py` under the same private-Xvfb environment. Run `star.py star-drift-python.zx` to check the Python entry too. Silent must have neither audio nor files providers; Star Drift has audio but no saves; both full entries have both. Every image excludes JSON, Lua and LÖVE bodies. `synth.c` checks the shared value-free waveform, sample hold, pan, duration and replacement. Before/after image inventories live in `tests/benchmarks/wasm4/`.
