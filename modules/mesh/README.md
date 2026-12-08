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
module does not generate or verify ML-DSA signatures.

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

Real account authentication still requires an application key provider. Account
creation/recovery, encrypted backups, account switching, signed record requests
and persistent sessions are separate work. Importing the pure protocol modules
does not bind an HTTP service; importing `http.ts` does.
