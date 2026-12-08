# Mesh login

This optional module implements the current Mesh challenge/login exchange. It
does not import a UI, select an account, store keys or start background work.
Entity and other applications can use the same protocol without depending on
each other's screens or storage.

`origin.ts` validates node origins using Entity's existing contract: HTTPS, or
HTTP on loopback for local development, without credentials, paths or parameters.
`auth.ts` prepares the exact login JSON, hashes its UTF-8 bytes and asks the
caller to sign the canonical `mesh-sync-v1` message. It validates ML-DSA-44 public
key and signature encodings and emits the current `X-Mesh-*` headers. The signer
must belong to the supplied identity and return `undefined` on failure. This
protocol code does not generate or verify ML-DSA signatures.

`keys.ts` supplies account creation and the current `account-key-v1` plaintext
key-file codec. Account IDs are SHA-256 of the decoded public-key bytes. Reading
checks the ID, derives the public key from the private key and verifies a signed
proof before returning normalized keys. Unknown fields, duplicate fields and
older formats fail; the current file accepts LF or CRLF and an optional UTF-8
BOM. Writing emits the original five fields in their canonical order.

`recovery.ts` extends that private device document with the current optional
`self_context` hex field. It preserves up to 127 UTF-8 bytes of recovery context,
including spaces and Unicode, and rejects controls, malformed Unicode, duplicate
fields and unknown fields. Device storage and sealed-backup plaintext use this
same codec so restoring an account retains its app recovery material. These
plaintext documents are internal storage; user-facing backups use `backup.ts`.

The codec accepts an explicit key provider; its type-only dependency does not
bind a signing service. The optional `../mldsa44/keys.ts` implements that provider
on native, Android and browser targets. `accountSigner` connects validated keys to the
login operation without selecting or persisting an identity.

`session.ts` parses the response, preserves known/unknown public-profile fields,
and calculates expiry with the existing 30-second margin. `sessionValid` checks
expiry against an integer Unix-seconds clock, including clock rollback. Invalid
or overflowing expiry calculations yield an immediately expired session.

`login.ts` accepts an explicit transport and returns one operation with `poll`
and `cancel`. `http.ts` binds that operation to the optional HTTP module:

```ts
import {login} from "../../modules/mesh/http";

const operation = login({origin, identity, sign, now});
// Poll on application ticks while state is "pending". Stop when ready,
// cancelled or error. Cancel when navigating away or switching accounts.
const result = operation.poll();
```

The operation snapshots the origin, account and client identity before sending
the challenge request. A ready result includes that scope with the session; it
does not silently apply the result to the application's currently selected
account. Polling a terminal result or cancelling again preserves the result.
Cancellation releases the outstanding request. Challenge and login responses are
bounded to 4,095 and 8,191 UTF-8 bytes, respectively. Each request times out after
10 seconds. The application owns polling and any explicit subsequent attempt.

Errors preserve the Mesh client result numbers: 1 invalid origin, 2 invalid
identity, 3 invalid payload/response, 4 challenge failure, 5 signing failure,
6 login request failure, 7 authentication rejection, and 8 two-factor required.
Transport failures also carry their original HTTP-module error. Successful
preparation corresponds to result 0. There are no retries, redirects or legacy
protocol-domain attempts. A two-factor challenge is terminal; a subsequent
operation receives the user's code explicitly.

`backup.ts` implements the current encrypted backup codec without selecting a
KDF provider, UI, storage or transport. See [encrypted backups](backup.md) for the
exact derivation parameters, authenticated format and recovery contract.
`backup-operation.ts` adds explicitly polled, cancellable preparation/opening with
a supplied KDF and random source; importing it binds no host service.

Applications still need key storage, account creation/recovery screens, account
switching, signed record requests and persistent sessions.
Importing the pure protocol modules
does not bind an HTTP service; importing `http.ts` does.
