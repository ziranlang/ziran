#ifndef ZIRAN_ZX_AOT_PROFILE_H
#define ZIRAN_ZX_AOT_PROFILE_H
#include "native_abi.h"
#include "sha256.h"

#define ZX_AOT_PROFILE_HEADER "# ziran-zx03-aot-entries-v1"

/* Include the binder revision as well as the full native layout. */
static inline void zx_profile_abi(char digest[65]) {
  ZxSha256 hash = zx_sha256_begin();
  zx_sha256_update(&hash, "zx_bind_aot_v2", sizeof "zx_bind_aot_v2");
  zx_sha256_update(&hash, zx_native_layout, sizeof zx_native_layout);
  zx_sha256_finish(hash, digest);
}
#endif
