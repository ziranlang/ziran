# Android guest LLVM development dependencies

This bundle is for explicit ZX01 adaptive execution experiments on Android
`armeabi-v7a` and `arm64-v8a`. The host needs Python 3.11+, curl, gpgv, dpkg-deb with zstd
support and GNU binutils (readelf and nm). Prepare it outside the checkout, in a new directory.

```sh
python3 scripts/guest-llvm-android.py /tmp/guest-llvm-android
python3 scripts/guest-llvm-android.py /tmp/guest-llvm-android --abi arm64-v8a
export ZIRAN_ANDROID_GUEST_LLVM=/tmp/guest-llvm-android
```

Run only the command for the architecture being tested or both for a dual-ABI
APK. The default is `armeabi-v7a`. Set `ZIRAN_ANDROID_ABIS` to the prepared
ABI list. Each selected architecture uses its own Android API 28 compiler,
LLVM target headers and libraries. The build fails if a bundle is missing.

Each ABI directory contains `include` for the LLVM C API, `lib` for the
seven shared objects, and `licenses` for package versions
and notices. Keep the notices together with the libraries. No Termux app,
package installation, device executable or platform LLVM is required.

## Reproducibility

The script pins the Termux automatic build key by SHA-256. Its fingerprint is
`CC72CF8BA7DBFA0182877D045A897D96E57CF20C`. It verifies the signed
[Termux main release](https://packages.termux.dev/apt/termux-main/dists/stable/InRelease),
the requested architecture’s package index and the SHA-256 of each archive.
The package pins come from the 2026-12-16 indexes. Preserve `ROOT/cache` outside Git to retain
the signed snapshot and archives. Pass `--cache /path/to/cache` with a fresh
output root to reproduce the bundle offline. A changed package or key fails
verification. If the rolling repository drops a pin, use the saved snapshot
or review updated pins and repeat device validation before adopting them.

Only the ELF dependency closure of `libLLVM.so` is staged. The script changes
Termux runpaths to `$ORIGIN` and updates the SONAME and references for three
versioned libraries so each APK entry has a distinct `lib*.so` name. These
edits are confined to the ELF dynamic string table. The only external libraries
are the public Android `libc.so`, `libdl.so` and `libm.so`.

## Components and notices

| Package | Staged library | Notice |
| --- | --- | --- |
| libllvm 21.1.8-3 | libLLVM.so | LLVM Apache 2.0 with LLVM exceptions and bundled third-party notices |
| libc++ 30 | libc++_shared.so | Termux NCSA notice and upstream libc++ license text |
| libffi 3.8.3 | libffi.so | MIT-style package copyright |
| libiconv 1.19.1 | libiconv.so | GNU LGPL 2.1 library, package also includes a GPL 3 notice |
| libxml2 2.15.4-1 | libzxxml2.so | MIT-style package copyright |
| zlib 1.4 | libzxz.so | zlib license |
| zstd 1.6.0 | libzxzstd.so | Upstream BSD license and Termux GPL 2 notice |

The `termux-licenses` 2.2 package resolves the copyright links in the archives.
The additional [Zstandard](https://github.com/facebook/zstd/blob/v1.6.0/LICENSE)
and [libc++](https://github.com/llvm/llvm-project/blob/llvmorg-21.1.8/libcxx/LICENSE.TXT)
texts are also hash-pinned. The [Termux recipes](https://github.com/termux/termux-packages/tree/master/packages)
document package sources and changes. The bundle is for local development.
Before redistribution, review the exact binaries, patches and applicable
source and relinking obligations, especially for [GNU libiconv](https://www.gnu.org/software/libiconv/).
The license directory alone does not supply corresponding source.
