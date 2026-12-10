#define _POSIX_C_SOURCE 200809L
#include "profile.h"
#include <stdlib.h>
#include <string.h>

/* These are provider source modules, including the installed package spelling.
   A new direct OpenSSL consumer must declare its requirements here before it
   can use a reduced Android profile. */
static unsigned module_features(const char *path) {
  static const struct {
    const char *name;
    const char *file;
    unsigned features;
  } modules[] = {{"ed25519", "openssl.c", CRYPTO_ED25519},
                 {"mldsa44", "openssl.c", CRYPTO_MLDSA},
                 {"argon2id", "openssl.c", CRYPTO_ARGON2},
                 {"storage", "client.c", CRYPTO_SHA256},
                 {"storage", "posix.c", CRYPTO_SHA256},
                 {"graphics", "sealed.c", CRYPTO_SHA256 | CRYPTO_AEAD},
                 {"dew-host", "native.c", CRYPTO_SHA256 | CRYPTO_MLDSA},
                 {"x25519", "openssl.c", CRYPTO_X25519},
                 {"device-secret", "secret.c", CRYPTO_RANDOM}};

  const char *file = strrchr(path, '/');
  if (!file) {
    return 0;
  }
  file++;
  for (size_t i = 0; i < sizeof modules / sizeof *modules; i++) {
    char plain[96], installed[96];
    snprintf(plain, sizeof plain, "/%s/", modules[i].name);
    snprintf(installed, sizeof installed, "/%s-module/", modules[i].name);
    if (!strcmp(file, modules[i].file) &&
        (strstr(path, plain) || strstr(path, installed))) {
      return modules[i].features;
    }
  }
  return 0;
}

unsigned crypto_profile(const char *sources, const char *packages) {
  char *manifest = crypto_read(packages);
  int requested = strstr(manifest, "libcrypto") || strstr(manifest, "openssl");
  unsigned features = 0;
  /* libcurl's selected Android transport and explicit libssl consumers need
     the TLS provider set, rather than the crypto-only profile. */
  if (strstr(manifest, "libssl") || strstr(manifest, "openssl") ||
      strstr(manifest, "libcurl")) {
    features |= CRYPTO_TLS;
    requested = 1;
  }
  free(manifest);
  FILE *in = fopen(sources, "r");
  if (!in) {
    crypto_fail("cannot read linked sources: %s", sources);
  }
  char *line = NULL;
  size_t capacity = 0;
  while (getline(&line, &capacity, in) >= 0) {
    line[strcspn(line, "\r\n")] = 0;
    if (!*line) {
      continue;
    }
    unsigned required = module_features(line);
    char *source = crypto_read(line);
    if (strstr(source, "openssl/") && !required) {
      crypto_fail("OpenSSL requirements are undeclared for linked source %s; "
                  "extend the Android crypto feature map",
                  line);
    }
    free(source);
    features |= required;
  }
  if (ferror(in) || fclose(in)) {
    crypto_fail("cannot finish linked source list: %s", sources);
  }
  free(line);
  if (requested && !features) {
    crypto_fail("linked libcrypto consumer has no declared Android algorithms");
  }
  if (requested &&
      (features & (CRYPTO_AEAD | CRYPTO_X25519 | CRYPTO_RANDOM | CRYPTO_TLS))) {
    fprintf(stderr,
            "Android OpenSSL: using the existing full provider set for linked feature "
            "mask %u; extended reduced profiles await fixture verification\n",
            features);
    return 0;
  }
  return requested ? features : 0;
}

static void require(FILE *out, const char *macro, const char *consumer) {
  fprintf(out, "#ifdef OPENSSL_NO_%s\n#error \"Android OpenSSL lacks %s\"\n#endif\n",
          macro, consumer);
}

void crypto_requirements(FILE *out, unsigned features) {
  fputs("#include <openssl/configuration.h>\n", out);
  if (features & (CRYPTO_ED25519 | CRYPTO_X25519)) {
    require(out, "EC", "EC primitives required by Ed25519/X25519");
  }
  if (features & CRYPTO_MLDSA) {
    require(out, "ML_DSA", "ML-DSA required by the linked consumer");
  }
  if (features & CRYPTO_ARGON2) {
    require(out, "ARGON2", "Argon2 required by argon2id");
  }
  if (features & CRYPTO_AEAD) {
    require(out, "CHACHA", "ChaCha20 required by graphics sealed images");
    require(out, "POLY1305", "Poly1305 required by graphics sealed images");
  }
  if (features & CRYPTO_RANDOM) {
    require(out, "AES", "AES random generator required by device-secret");
  }
  if (features & CRYPTO_TLS) {
    require(out, "TLS", "TLS required by the linked transport");
  }
}
