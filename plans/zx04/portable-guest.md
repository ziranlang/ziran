# Verified guest startup

The [embedded-app provider](https://git.waozi.xyz/ziran/embedded-app/commit/ec1e6266ede7470b71e86a9eafdf40e40dc9fd81)
adds `openPinnedEmbeddedFile(path, id, sha256, broker, taken)`. Use it when
the host has authenticated the publisher metadata for a downloaded image.
The host supplies the expected ID, lowercase SHA-256, active and reserved
IDs and a broker that limits the operations available to that app.

The file reader stages at most 64 MiB from a regular file. The provider
checks the digest over the same bytes it passes to the protected loader.
The child runs in portable mode. Initialization and the identity exchange
run with the broker closed. This entry accepts no additional native grants.
The expected ID must match and must be absent from the host's exclusion
list. The new request has its own field so an older provider cannot open the
path while ignoring the verification parameters. Browsers reject file paths.

## Measurements

The Linux check launched 30 portable and 30 packaged AOT hosts in fresh
processes with an empty executable search path. Every guest ran portably.
The host rejected a wrong ID, reserved ID, missing digest, uppercase digest,
modified file, truncated file with the matching digest and missing path.
The broker observed no calls before verification. The first two commands
returned sequential replies, closing stopped further calls and a fresh
instance started at one. The browser provider's path rejection was checked
in Node.

On a Moto e6 play running Android API 28, two temporary ARMv7 debug APKs
opened the same 2,840-byte guest staged separately in each app's private
files directory. Each host used the SDK's platform test harness. One used
`openEmbeddedFile` and one used `openPinnedEmbeddedFile`. Each APK was
873,116 bytes. No guest native artifact or compilation was required.

Each of 30 pairs alternated which host ran first. The first guest open in
a fresh host process was cold. A second open after closing that instance
was warm. Both had to produce a view containing a button, return the first
command reply through the broker and pass the identity check. Each process
also checked a bad digest, mismatched ID, reserved ID and the exact number
of broker calls. All 120 opens passed. Both packages were removed and the
device package list was checked afterward.

Cumulative milliseconds from the call to open the guest, median / p95.

| File entry | Open | Identified | View returned | Command acknowledged |
| --- | --- | ---: | ---: | ---: |
| Ordinary | Cold | 1 / 1 | 1 / 1 | 1 / 1 |
| Pinned | Cold | 0.5 / 1 | 1 / 1 | 1 / 1 |
| Ordinary | Warm | 0 / 1 | 0 / 1 | 0.5 / 1 |
| Pinned | Warm | 0 / 1 | 0 / 1 | 0 / 1 |

The millisecond clock is too coarse to establish a speed difference or
exclude a 5% regression. Zero means the clock did not advance. The interval
excludes host launch and staging. The harness requests the guest's view and
sends a command directly. It does not measure screen presentation, physical
input, frame intervals or peak memory. Inner Breeze still needs integration,
authenticated downloads, revocation, interrupted updates, offline recovery
and end-to-end measurements on representative guests. The digest check
alone cannot authenticate a publisher.

## Closing a guest from its broker

The [provider change](https://git.waozi.xyz/ziran/embedded-app/commit/2c9cdf80361edd8b110ed90d051cb31008221fa0)
honors a close requested by a broker while the guest is still running.
The previous native provider ignored that request. The JavaScript provider
allowed another service request from the current call. Both now block
reentry into a busy guest and stop forwarding requests immediately. The
native provider waits for the protected call to unwind before disposal.
A nested image property can close its guest during view projection, so the
outer projection stops before touching any more of the child's data.

Seven cases exercised a command, a throwing broker, a throwing guest, a saved
click handler, a view and the `when` and `src` callbacks of a nested image.
Each guest sent a ping, asked the broker to close it and attempted another
request. The broker tried a nested command, closed twice and tried an image
grant. Each host then checked the pending result, saved callback, new command,
view and grant. Only the ping and close request reached the broker. Every
case passed with identical logs on packaged and portable Linux hosts and the
web runtime under Node. The Linux provider also passed both configurations
with address, leak and undefined behavior checks. This covers synchronous
closure during reentry. Suspended native code retirement remains open.

```text
Guest SHA-256  8670748db67cb1fc0b45411cea40c9c77c54443387852adae7f31ec65f937cb6
Host SHA-256   3f210a1c7105c2c0b40eba9112d8b926da0643028f44b375480ec38c71ced791
Log SHA-256    396b6e042790167844de76b0058e90d511a1417ae549023859e897e5324fd4c0
```

## Reproduction data

Each three-digit group below gives the elapsed milliseconds at identity,
view and acknowledgement in pair order. The largest observation was 1 ms.

```text
plain cold 000 000 111 111 000 111 000 111 111 000 111 011 000 111 000 111 111 011 000 111 111 000 011 111 111 111 111 111 111 111
plain warm 111 000 000 000 111 111 111 000 000 111 111 000 000 111 111 011 000 000 111 111 000 000 000 000 111 111 011 000 001 000
pinned cold 111 111 000 111 111 111 000 011 111 111 000 111 000 000 011 111 000 000 111 000 000 001 111 111 111 111 000 011 111 000
pinned warm 000 111 111 111 000 000 111 000 111 111 111 000 111 000 000 000 000 111 000 111 111 000 000 000 000 111 000 000 000 111

SHA-256
interactive.zx     6c3337f6aab636024088686b1aacad62c64808057b229730e0fca3dfb732cd6d
plain.zx           6c214e9c475cc1ed2de96dac0da05594e409bdd547383de9f694795055f5f27a
pinned.zx          1d7b44893ef424b32ae3df80a33567dc2d50dfe8ae4ed3baf8c695bf72dd4b6e
plain.apk          fc8834975a1fb9f96e8ba5e94309f00c3598b564d29b50d99e18044a6bef30ef
pinned.apk         d6e75b1beb94109b8bcf3f835be0d5405993e7b5f30ba070ff627c14d3a4fab5
```

## Inner Breeze integration gates (2026-12-16 review)

The provider checks above establish digest-bound loading, identity validation
and bounded broker access for a portable guest. They do not establish the
end-to-end behavior of Inner Breeze's downloaded-guest flow. The current SDK
uses ZX04 images; the [distribution descriptor](../../docs/distribution.md)
travels with an image and records its distribution and optional capabilities.
These image checks do not authenticate a publisher's catalog or establish
application download, update or revocation policy.

Keep the integration milestone open until a report records all of these
checks against named current host and guest revisions:

- Authenticate the exact publisher catalog bytes, then verify image length,
  SHA-256 and application identity before exposing a guest or granting calls.
- Reject invalid signatures, altered or truncated images, reserved IDs and
  revoked guests. Record the broker operations allowed and declined.
- Interrupt a download without replacing the previously verified guest,
  reopen offline according to the host's policy and exercise revocation.
- Measure the first presented frame and an acknowledged input on the actual
  host, with clock definitions, raw observations and artifact hashes.
- Verify current package resolution and the production catalog separately
  from a development build. An earlier URL or image-format failure does not
  establish the current service or registry state.

No saved raw receipt accompanies the previously uncommitted Inner Breeze
timing draft. Its sequential 1–5 ms values, completion assertion and device
observations are not accepted as measurements here. The earlier provider
measurements above retain their stated limits; this review adds no timing,
installation, publication or production-service result.
