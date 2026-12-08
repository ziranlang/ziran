# Argon2id

Optional Argon2id v1.3 key derivation. Import `start`, `poll`, and `cancel` from
`derive.ts`. Inputs are byte arrays; `Options` specifies `memoryKiB`, `passes`,
`lanes`, and output `length`. No password normalization or text encoding is
implicit. The module does not store passwords or account keys.

`start` returns a positive request ID. Poll it until `done` or `error`; a terminal
result is consumed once. Cancellation immediately discards interest in the
result, and later polls reject that ID. One request owns the provider until it
finishes cleaning up, including after cancellation; another start returns `busy`.
IDs are not reused during the provider's lifetime. Dispose releases its work.

Inputs are bounded to a 511-byte password, an 8–64-byte salt, 16–64 output bytes,
1–4 lanes, at most 64 MiB and at most the work of three full 64 MiB passes.
The caller selects costs; the current Mesh backup requires exactly 65536 KiB,
3 passes, 1 lane and 64 output bytes.

Native and Android use an OpenSSL 3.2+ KDF on a private pthread. Runtime calls
never wait for derivation; shutdown joins its own worker. Cancellation abandons
the native computation, which finishes before the provider can accept more work.
The browser uses pinned Noble hashes, yielding between short chunks and checking
cancellation during progress. Neither provider has a weaker KDF fallback.

Native password/output buffers and browser working arrays are cleared when no
longer needed. The JSON boundary and guest runtime also hold strings or copies;
this is not a guarantee of whole-process secret erasure or constant-time code.
Providers are linked only when this module's service is imported.

Provider contracts: [OpenSSL Argon2](https://docs.openssl.org/3.5/man7/EVP_KDF-ARGON2/)
and [Noble hashes](https://github.com/paulmillr/noble-hashes). Android requires
cross-compiled `libcrypto` metadata in `build/android-deps/<abi>/`; the existing
`../mldsa44/prepare-android.sh` prepares the shared OpenSSL dependency for both
optional providers, without adding either provider to an application's imports.
