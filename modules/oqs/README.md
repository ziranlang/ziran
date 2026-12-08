# Oqs

This optional host module provides ML-DSA-44 (FIPS 204) signatures and
ML-KEM-768 (FIPS 203) key exchange from liboqs, matching the original liboqs
module for Ziran (`ziranlang/packages/oqs`). Import `keys.ts` to bind the
service. Programs that do not import it acquire no post-quantum provider or
crypto library. There is no account selection, storage, network activity or
retained key store.

All keys, signatures, ciphertexts, shared secrets and messages are binary
`number[]` bytes, like the original module's slices. The host request and reply
transport hex strings internally; validated inputs never leak through as text.
Failed requests return `undefined`, except that verification reports `false`
for malformed or invalid signatures. Only these two algorithms are exposed,
configured with the original module's minimal build.

| Procedure | Does |
| --- | --- |
| `mlDsa44KeyPair()` | Makes an ML-DSA-44 key pair |
| `mlDsa44Sign(secret_key, message)` | Signs binary bytes (empty allowed); returns the 2420-byte signature |
| `mlDsa44Verify(public_key, message, signature)` | Checks a signature; `false` for invalid or malformed, `undefined` only when the provider fails |
| `mlKem768KeyPair()` | Makes an ML-KEM-768 key pair |
| `mlKem768Encapsulate(public_key)` | Encapsulates a fresh shared secret |
| `mlKem768Decapsulate(ciphertext, secret_key)` | Recovers the shared secret; altered ciphertexts decapsulate into a different secret (FIPS 203 implicit rejection) |
| `randomBytes(count)` | Returns count bytes from the system's secure random source |
| `cleanse(memory)` | Zeroes secret bytes in place before release |

The `mlDsa44*Bytes` and `mlKem768*Bytes` constants carry the original sizes:
public 1312, secret 2560, signature 2420, KEM public 1184, secret 2400,
ciphertext 1088 and shared secret 32. Messages and random requests are bounded
to 1 MiB. The Mesh envelope binds the KEM trio as its injected
`MlKem768Provider` (`{keygen,encapsulate,decapsulate}` over the same
`number[]` shapes).

## Providers

The native and Android providers use the real liboqs C library through one
host service (`zx_oqs_prepare`, op contract in `liboqs.c`). The browser
provider uses the exact `@noble/post-quantum` version in the root lockfile.
Both implement the same FIPS 204/203 algorithms and the identical request and
reply contract, so the pinned fixtures in `tests/` verify each side against
the other. This is honest wire compatibility between independent
implementations, not liboqs WASM. The providers cleanse their own temporary
secret buffers; guest values, serialized requests and JavaScript strings can
retain copies, and neither runtime guarantees constant-time execution.

## Building liboqs

The pinned upstream commit
`3ad27a398f00c7066585aca4c5d2f210991f119b` (liboqs 0.16.0) is downloaded as a
release archive, verified against a SHA-256 digest and built from source; the
repository never clones or vendors it. Source and build trees stay under
ignored `build/dependencies/`. The native static library, headers and
pkg-config metadata live in the stable prefix `build/dependencies/liboqs/`,
which `service.json` references for native links:

```sh
sh modules/oqs/prepare.sh
```

Android uses the same pinned archive and configuration, cross-compiled into
`build/android-deps/<abi>/` whose metadata `android/packages.sh` resolves:

```sh
sh modules/oqs/prepare-android.sh
```

Both scripts use the original module's minimal configuration: only
ML-DSA-44 and ML-KEM-768, generic code, no OpenSSL, no shared library.

## Checks

```sh
./ziran run modules/oqs/tests/check.ts     # guest API on the real liboqs service
node modules/oqs/tests/web-check.ts        # browser provider and interop fixtures
```

Both suites cover key generation, signing and verification of empty and binary
messages, tamper rejection, cross-encapsulation and decapsulation, altered
ciphertext implicit rejection, malformed inputs, secure random bytes and
cleansing, plus the native/browser fixtures in `tests/fixtures.ts`. Regenerate
the fixture halves with `./ziran run modules/oqs/tests/generate.ts` and
`node modules/oqs/tests/generate-web.ts` whenever liboqs or
`@noble/post-quantum` changes, and merge the printed JSON into
`tests/fixtures.ts`.
