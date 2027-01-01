# Changelog

## [Unreleased]

## [0.14.2] - 2026-12-31

This release fixes TypeScript programs that stopped with “expected a constructor”, for example with Three.js lights. Native Lua programs are almost half the size again.

### All changes

- `new` works again in TypeScript on a function expression without a name, such as `new THREE.DirectionalLight()`. 0.14.0 and 0.14.1 stopped with “expected a constructor”.
- Native Lua programs are almost half the size again. Only programs that can look at Lua's local variables need the larger code.
- Scripts of web workers and audio processors can use the methods of typed arrays, maps and sets that they receive in messages. Errors, dates, patterns and big integers keep their kind.
- `ziran --version` prints the version, on Linux and Windows.
- `ziran/http` offers `parseEvents` and its types to TypeScript.
- An app keeps one copy of each installed package, in its `modules/` folder. Run `ziran install` once after the update. Old copies in the cache are removed.
