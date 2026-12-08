# Encrypted account backups

`backup.ts` reads and writes `waozi-account-backup-v3`, the current Entity/Mesh
encrypted recovery format. It imports no random generator, KDF provider, storage,
UI or transport. Callers retain control over account selection and persistence.

For a new backup, enforce the application's password policy, generate a fresh
16-byte salt and 12-byte nonce, and derive 64 bytes from the password's exact
UTF-8 bytes using Argon2id v1.3, 65536 KiB, 3 passes and 1 lane. The optional
`../argon2id/derive.ts` service performs that derivation without blocking the
native UI. `recoveryKeys` splits its result into the sealing key and node proof:

- Sealing key: first 32 derived bytes.
- Proof: SHA-256 of UTF-8 `waozi-account-backup-login-v3\n` followed by the last
  32 derived bytes, without hexadecimal encoding between those steps.
- Verifier: SHA-256 of the 32 proof bytes. Only the verifier is stored at the node.

Pass already validated account keys, the optional recovery context and those
credentials to `sealBackup`. It authenticates the exact fixed header through the
nonce with ChaCha20-Poly1305, then appends the ciphertext and tag as hexadecimal.
There is no plain backup export. The private device key document is a separate
storage format, never a file-export substitute.

For recovery, use `parseBackup` before starting the KDF. It rejects changed work
factors, malformed hexadecimal, embedded NUL and oversized input. A leading BOM
and trailing whitespace are accepted. Derive using its salt, then call
`openBackup`; no plaintext is returned before authentication, strict UTF-8
decoding and full ML-DSA key validation succeed. The optional `self_context` field
preserves up to 127 UTF-8 bytes of application recovery material, including
spaces and Unicode. ASCII controls, DEL and malformed Unicode fail explicitly.
Unrecognized formats fail explicitly. This module does not read older encrypted
schemas or silently choose a different KDF.

Callers must discard cancelled/stale results, compare the expected account before
replacing credentials, keep the sealed input for password retries, and clear
temporary byte arrays after use. Guest/runtime strings may retain copies; these
helpers do not promise whole-process secret erasure or constant-time execution.

`backup-operation.ts` composes this codec with an explicitly supplied asynchronous
Argon2id provider. `startSealBackup` captures keys and context, checks the current
Entity password policy, obtains fresh salt/nonce through the supplied random
source and returns sealed text after polling. `startOpenBackup` checks the file
before starting derivation and accepts existing passwords without the creation
policy. Both operations use the fixed current work factors, clear temporary byte
arrays, consume provider completion once and support cancellation. They bind no
host service, file picker, account store or timer. Providers must copy borrowed
input arrays before returning from `start`.

`passphrase.ts` preserves Entity's creation policy: at least eight Unicode
scalars, one supported decimal digit and one lowercase letter in the original
supported ranges, within 511 UTF-8 bytes. Passwords are not trimmed or normalized;
malformed UTF-16 fails. This policy is separate from opening an existing backup.
