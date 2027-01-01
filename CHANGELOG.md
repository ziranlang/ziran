# Changelog

## [Unreleased]

- React Native's texts, fields and dialogs on Android have the same line breaks, line heights, font sizes and room around the letters as in the original. Some lines are a little higher or lower than before, so look at tight layouts once.
- `new` works again in TypeScript on a function expression without a name, such as `new THREE.DirectionalLight()`. 0.14.0 and 0.14.1 stopped with “expected a constructor”.
- Native Lua programs are almost half the size again. Only programs that can look at Lua's local variables need the larger code.
- Scripts of web workers and audio processors can use the methods of typed arrays, maps and sets that they receive in messages.
- On phones, cards and buttons with a border no longer show a faint line across their fill.
- `ziran --version` prints the version, on Linux and Windows.
- `ziran/http` offers `parseEvents` and its types to TypeScript.
- Builds for Linux, Windows, Android and the web keep compiled parts in the `build/` folder of each module, and only the newest version.
- `ziran run` keeps a program's machine code beside it in `build/`, in one file that a changed program replaces.
- Apps keep one copy of each package in `modules/`. Run `ziran install` once to remove old cached copies. Type checks now show where to reinstall missing declarations.

## [0.14.1] - 2026-12-31

This release fixes TypeScript web pages and Python projects that could not start. Short programs, scrolling, glows and memory cleanup are faster.

### All changes

- TypeScript web pages that use `globalThis` and `Function` start again. They stopped with a stack overflow.
- Python programs in a project with a `ziran.toml` can import `os` and `pathlib` again without adding `ziran/process`. C programs that use files, `fork` or the environment need no declaration either.
- A web app that fails on its first screen now closes fully. It no longer catches clicks meant for the page around it.
- On Linux, the cursor changes over buttons and text fields in every window of an app, not only the first one.
- TypeScript accepts imports of `.ts` files when `rewriteRelativeImportExtensions` is set.
- Python, TypeScript and other programs that end within a second start running compiled functions after some launches with `ziran run`.
- Apps with much data stop for less time while memory is cleaned up. Freeing happens in small steps, and on Linux and Android several processor cores share the search.
- Radial gradients draw much faster on ARM. A small glow behind a full page took two seconds on a Pixel 4a and now takes under 0.1 seconds. Large glows are four times as fast again on 32-bit phones.
- Scroll areas with rounded corners or sticky headers move without a new layout. CPU rendering keeps moving them at fractional display scales.
- `ziran cc` runs short loops without counters, keeps nested sums in vector registers and compares short strings in place.
