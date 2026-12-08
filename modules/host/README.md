# Host services

The core exposes one generic binding, `service("name")` from `ziran/host`.
Names are literal lowercase identifiers with optional digits and hyphens.
Binding returns a normal callable value, including across compiled ZX imports.
It accepts a string request and returns a string response, or `undefined` when
the host has no provider. Modules own their typed API and wire representation.

C embeddings can provide `ZxRuntime.call_service` directly. The optional registry
in `services.c` supports several providers with per-runtime state and disposal;
it is outside the execution core. Providers must return strings or undefined.
Keep asynchronously retained data in provider-owned memory, rather than holding
unrooted runtime values. `zx_dispose` closes registered services before freeing
the program heap.

`modules/<name>/service.json` declares target-specific sources, native pkg-config
packages, Android sources/packages/Java files/permissions, and a browser provider. The compiler
selects providers by scanning service bindings in the linked image. A provider
that calls the optional native UI host declares `"ui":true`; headless native
and Android builds then reject the dependency with a direct diagnostic. Initializers
take `(ZxRuntime *, void *platform)`; Android passes a borrowed `ZxAndroidContext`
from `android.h` with its JNI environment and owning Activity, while the native
host passes NULL. Java providers share the optional JNI bridge in `android.c`;
their constructor takes an Activity, `call(String)` returns a String, and
`close()` releases their resources. Activity-based UI providers can use the
host's one-shot `ResultActivity` registry without adding app-specific callbacks
to the drawing host. Browser providers export `prepare()` returning
`call(request)` and `dispose()`.

Descriptors and provider sources are maintained files. Initializer headers,
source lists and transpiled JavaScript belong in ignored build output. Type-only
imports do not introduce runtime modules or providers.

Android package lists are resolved per ABI with pkg-config, exclusively under
`build/android-deps/<abi>/` (or `ZIRAN_ANDROID_DEPS/<abi>/`). Module owners supply
their dependency preparation; the app packager does not download or substitute
host libraries. Generated `services.packages` belongs beside the other ignored
service lists.
