# Immutable distribution capabilities

Build an application with `ZIRAN_DISTRIBUTION=direct`, `fdroid`, `gplay`, or
`unknown`. Missing identity becomes `unknown`; invalid identities fail the build.
`ZIRAN_WALT_PAY=1` enables the local `waltPay` capability only for `direct`.
Its default is `0`. Neither F-Droid nor Play accepts that capability, even when
the build environment requests it. Android maps `standard` to `direct` and
checks that supplied images match the package identity and capability.

Every application built for an edition (`direct`, `fdroid`, `gplay`) carries one
resource with MIME `application/vnd.ziran.distribution+json`. Builds without an
edition carry none and read as `unknown`. Libraries do not choose distribution.
The portable native service `service("distribution")("state")` returns:

```json
{"version":1,"edition":"direct","waltPay":false}
```

The service reads the loaded image, never the runtime environment or issuer.
Old images report `unknown` with no capability; duplicate descriptors return
undefined. Other operations return undefined. Linux, Android and Windows use
the Host provider; the WebZX C host uses the same C99 descriptor reader.

## Package omission

Keep a connector and all its resources/imports behind a separate package entry:

```json
{
  "entries": {
    "wallet-funding": {
      "source": "profile/walt-funding.tsx",
      "capability": "waltPay",
      "excludedSource": "profile/wallet-funding-disabled.tsx"
    },
    "wallet-funding-disabled": {
      "source": "profile/wallet-funding-disabled.tsx"
    }
  }
}
```

Both entries must expose the same interface. The excluded component is inert
and imports no connector code, provider, branding, handoff or assets. Consumers
import the named package entry, never its enabled source path. Resolution chooses
the excluded entry **before loading** module code. This is deliberate package
omission, independent of runtime UI gates. Publication requires the disabled
source to have its own public entry and writes `excludedFile` referencing that
entry's image. Source and binary lock records retain the capability fields.
Missing excluded fields fail resolution. An unknown capability is unavailable.

This policy does not attest arbitrary third-party HTTP clients. Applications
must also validate an authenticated issuer capability before fetching provider
capabilities, creating an order or opening a handoff. Merchant credentials,
approved product/payer and actual service eligibility remain independent server
activation requirements. Do not enable a merchant based on build identity.

## Validation

`python3 tools/packages/tests/distribution.py` builds real ZX applications,
inspects decoded graphs and executes the native service for unknown, F-Droid,
Play, direct-off and direct-on builds. It changes runtime environment variables
to prove identity remains unchanged, rejects invalid build flags, and checks
installed source, binary and self-package entry omission. It also stages real
public entry images and checks that publication and binary lock metadata retain
the exclusion. `ZIRAN_DISTRIBUTION_TEST_WEB=1` additionally builds a WebZX host
for browser verification. It does not publish, test payment, activate a merchant,
or verify a released APK or device installation.
