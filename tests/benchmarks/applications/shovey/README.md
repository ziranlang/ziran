# Shovey full-application benchmark (Linux: ZX vs stock LÖVE 11.5)

Measures current-tree Shovey end to end. First it builds the canonical
production player with `scripts/player.py linux`. It then compiles a scratch
entry around the unchanged game and measures that image with a copy of the
same production runtime, launcher and assets. Production package sizes and
instrumented image hashes are recorded separately. Hooks inject real key
events, observe game state and save raw measurements in an isolated profile.

## Scenario

`classic-level-1`: a fresh profile boots to the title, the harness presses
return, then replays the campaign's own authored solution digits for classic
level 1 as keyboard events and waits for the real win state and result screen.
The first-run download dialog is declined through queued pointer events and
tutorial prompts are acknowledged through the game's keyboard handler.
Every run validates: campaign count, title page, fresh-profile level, download choice, authored
solution, level won, move count, saved checkpoint and clean completion, plus
identical end state across runs.

## Run

```sh
TMPDIR=/mnt/storage/Projects/tmp \
  python3 tests/benchmarks/applications/shovey/run.py
```

Options: `--runs N` (default 5), `--json FILE` (default
`site/assets/shovey-benchmarks-linux.json`), `--keep` (retain the scratch tree
under TMPDIR for debugging). Each run uses a private Xvfb display with
`DISPLAY`/`WAYLAND_DISPLAY`/`XAUTHORITY`/`DBUS_SESSION_BUS_ADDRESS` scrubbed
and a fresh `HOME`/`XDG_DATA_HOME`, so no owner save data is read or written.
The production build writes its normal generated assets and build artifacts.
The harness never changes game code, owner profiles or commits.

## Stock LÖVE reference status

The same game is zipped as a `.love` package and attempted under stock
LÖVE 11.5 with the same environment. Its scratch entry first installs
`stock-require.lua`: every Lua chunk gets a source-relative `require` binding,
with canonical cache keys shared across relative import spellings. This also handles
imports inside later callbacks and tail calls. It resolves imports such as
`./shop/reward_card` from `game/player.lua` without changing game files.

Stock LÖVE then reaches the first non-Lua dependency, `game/i18n/localize.ts`.
The current production entry requires compiled i18n and catalog providers, the
TSX Entity host (`waozi/entity/hosted`), the Ziran `love.ui` C natives
(`ziran/love/ui`), the TS platform binding (`game/platform.ts`), the Island
guest bridge (`game/island_guest.ts`) and the Ziran `love.filesystem.isReady`
extension, so stock LÖVE 11.5 cannot run the full game. The harness records
the real failure verbatim (`participants.love.status = "unavailable"`), keeps
the reference sample arrays empty and computes no speed comparison. Building a
working stock-LÖVE provider bridge remains unfinished: the ZX runtime has no
Lua 5.1 C module ABI adapter, and its installed packages are compiled ZX images.
The remaining port must preserve Entity, profile UI, Island and all other game
features before a full-game comparison can be measured.

## Measurement notes

- Startup: process spawn to the first completed `love.draw` via flushed
  markers, plus entry-evaluation and entry-completion-to-first-draw intervals.
- Frame pacing: draw-completion to draw-completion boundaries per frame; the
  first frame has no previous completion and is excluded from intervals and
  jank. Under Xvfb software GL there is no display-refresh pacing; raw
  intervals are reported as measured.
- Memory: peak process RSS via `getrusage` (`ru_maxrss` through `os.wait4`);
  Xvfb runs outside that process tree. ZX `collectgarbage('count')` is a heap-slot estimate (64
  bytes per slot) recorded as a labeled diagnostic only, never compared as
  real Lua memory.
