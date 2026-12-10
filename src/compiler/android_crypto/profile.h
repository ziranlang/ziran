#ifndef ZIRAN_ANDROID_CRYPTO_PROFILE_H
#define ZIRAN_ANDROID_CRYPTO_PROFILE_H

#include <stdio.h>

enum {
  CRYPTO_ED25519 = 1,
  CRYPTO_MLDSA = 2,
  CRYPTO_ARGON2 = 4,
  CRYPTO_SHA256 = 8,
  CRYPTO_AEAD = 16,
  CRYPTO_X25519 = 32,
  CRYPTO_RANDOM = 64,
  CRYPTO_TLS = 128
};

unsigned crypto_profile(const char *sources, const char *packages);
void crypto_requirements(FILE *output, unsigned features);
void crypto_fail(const char *format, ...);
char *crypto_read(const char *path);

#endif
