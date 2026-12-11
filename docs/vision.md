# Ziran vision

Ziran's ultimate goal is a portable operating system inspired by Inferno and
Limbo. Its common executable format is ZX: applications, services and reusable
modules are authored as typed source and compiled into `.zx` images. ZX takes
the role that Dis has in that inspiration; Ziran is a new implementation rather
than a wrapper around the legacy Ziran compiler or Kryon.

## Direction

The compiler, execution engine, native UI and platform bindings are implemented
cleanly in C. Current TypeScript and TSX sources compile through this checkout's
`./ziran` command. Optional browser packaging provides another host for the same
compiled module model. The repository currently implements a compiler, runtime
and application SDK; the complete portable operating system remains the goal.

C and TypeScript are first-class module source languages. Every module's C
implementation must compile into portable ZX, with a thin typed interface
for callers. A ZX image contains the implementation and runs on each host's
ZX engine; a browser may run that engine in JavaScript or WebAssembly. Direct
C-to-ZX compilation ships as the C99 compiler (docs/c99.md).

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
