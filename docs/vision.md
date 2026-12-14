# Ziran vision

Ziran's long-term goal is a portable operating system inspired by Inferno and
Limbo. Ziran compiles applications, services and reusable modules into portable
`.zx` images.

## Direction

[ZX is the common program format](architecture.md). TypeScript, TSX,
JavaScript, Lua, C99 and the experimental [Java subset](java.md) feed one
linker. The resulting ZX program can stay in memory or travel as a `.zx` file.
The SDK includes a compiler, execution engine and platform hosts. The complete
portable operating system remains the goal.

A host can interpret ZX directly. Native builds use the same translator as
standalone `zx2c` to turn linked ZX instructions into C for a target compiler.
C input goes through the [C99 frontend](c99.md) first, just like every other
source language. Both execution paths use ZX values, calls and modules.

Reusable modules implement their logic in portable C and expose typed ZX
exports. A framework such as [libGDX](libgdx.md) adapts its API to shared
capabilities such as math, drawing and audio. This keeps language support,
framework support and host selection independent. Adding libGDX requires no
Java virtual machine or separate game runtime.

Platform operations use explicit host interfaces for capabilities such as
rendering, input and storage. Existing native providers compile C into the
Linux/Android host or browser WebAssembly. That migration path currently
contains module logic as well as platform operations; an interface in ZX with
its implementation only in such a provider does not satisfy the portable
module requirement. Pure libraries must move their implementation into ZX.

A module contributes a capability to this system: computation, data, text,
storage, cryptography, networking, UI, appearance or another reusable service.
Modules should expose a clear interface, build without unrelated applications,
and keep platform details in explicit host providers. A pure library must not
start networking, choose a user account or initialize an application's UI when
imported. ZX should remain usable independently of a particular host or UI.

The execution core is general-purpose. Command-line programs, batch jobs,
services and reusable libraries must work without a graphical environment.
UI, input, rendering and platform appearance are optional capabilities selected
by programs that need them; they are not prerequisites for running a ZX image
or calling a C-backed module. The current compiler selects the headless runtime
for programs without a view and adds the graphical host for programs with one.

Applications are the specific products built from these capabilities. They own
their identity, business rules, screens, assets, translations and release
lifecycle. Waozi products live together under `apps/waozi/`: Dew, Entity, Habits
and Lumi. Generic functionality stays in `modules/`; small development windows
stay in `examples/`. Every generic module and released app has its own repository, mounted as a
pinned Git submodule without copying its history or build artifacts into the
core. Generic visual modules and generic standalone applications belong to the
Kryon organization. Generic nonvisual modules without a standalone application
belong to the Ziran organization. Waozi owns its released products. Private
Harmony applications compose the generic packages with agent orchestration,
runtime discovery, task dispatch and chat; those policies stay outside the
generic packages.

Application composition must use stable public contracts. An installed shared
app has one identity and one current compatible installation, so dependent apps
use the same Dew service and account state. Portable library linking and
calling an installed application are distinct responsibilities.

## Post-quantum direction

Post-quantum security is part of the operating-system goal. Mesh's authorization
and encrypted collection-key exchange use the released ML-DSA-44 and ML-KEM-768
interfaces, with explicit cryptographic providers. The liboqs module supplies
those building blocks to Ziran's native hosts; compatible browser providers must
interoperate on the same protocol bytes.

An algorithm being present does not establish security for the whole system.
Authentication, transport, key generation and storage, implementation behavior
and protocol composition all matter. Claims must match implemented and tested
behavior. Native/browser interoperability, binary-message handling, malformed
input rejection and released protocol compatibility are required before
claiming the corresponding port complete. "Quantum-proof" is a direction, not
an unconditional guarantee attached to unfinished code.

## Readability

A clean implementation must be readable. Maintained C, TypeScript, TSX, Java,
JavaScript and CSS use checked-in formatting rules and expanded control flow.
Do not compact source to reduce line counts. Generated binaries and deployment
bundles may be optimized without reducing source clarity.
