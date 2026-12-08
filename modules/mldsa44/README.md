# ML-DSA-44

This optional host module generates ML-DSA-44 keys, derives public keys, signs
UTF-8 messages and verifies signatures. Import `keys.ts` to bind the service.
Programs that do not import it acquire no signing provider or crypto library.
There is no account selection, storage, network activity or retained key store.

```ts
import {generate,sign,verify} from "../../modules/mldsa44/keys";

const result=generate();
if(result.ok) {
  const signed=sign(result.keys.privateKey,"message");
  if(signed.ok) {
    const checked=verify(result.keys.publicKey,"message",signed.signature);
    // checked.ok distinguishes a provider failure from checked.valid === false.
  }
}
```

Public keys, expanded private keys and signatures use hexadecimal encodings of
1,312, 2,560 and 2,420 bytes, respectively. Both hex cases are accepted. Messages
are bounded to 1 MiB of UTF-8, including embedded NUL characters. Signing uses
pure ML-DSA-44 with an empty context and fresh signing randomness. Failed requests
return an explicit error; no other algorithm or provider is substituted.

The native provider uses OpenSSL 3.5 or newer through `libcrypto` and pkg-config.
The browser provider uses the exact `@noble/post-quantum` version in the root
lockfile. Browser packaging bundles only providers selected by the linked ZX
image. It does not require an external script server or browser-native ML-DSA.
Android uses the same C provider with a cross-compiled static libcrypto. Prepare
the pinned OpenSSL dependency once from the Ziran checkout:

```sh
sh modules/mldsa44/prepare-android.sh
```

The script pins [OpenSSL 3.5.10 LTS](https://www.openssl-library.org/source/),
verifies the official archive digest and builds both supported ABIs
with the installed NDK. Source/build files remain under ignored
`build/dependencies/`; libraries and pkg-config metadata live under
`build/android-deps/<abi>/`. `ZIRAN_ANDROID_ABIS` selects ABIs, and
`ZIRAN_ANDROID_DEPS` changes the dependency root for preparation and packaging.
Android builds resolve only that root's cross-compiled metadata and fail if the
requested dependency is missing. Apps without a signing import do not need it.

The providers clear their own temporary secret byte buffers. Guest values,
serialized requests and JavaScript strings can retain copies; neither runtime
guarantees secure erasure or constant-time execution. Applications own key
persistence and access. Mesh account IDs and key-file serialization live in
`../mesh/keys.ts`, separately from this signing service.
