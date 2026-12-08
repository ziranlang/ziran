#include "../host/services.h"
#include "zx/json.h"
#include <oqs/oqs.h>
#include <stdlib.h>
#include <string.h>

// ML-DSA-44 (FIPS 204) and ML-KEM-768 (FIPS 203) sizes in bytes, plus the
// binary message and random-byte limits. Requests are JSON strings with
// hex-encoded fields; 1 MiB of bytes becomes 2 MiB of hex, so the request cap
// covers a full-size message next to a secret key.
enum {
  DSA_PUBLIC_BYTES = 1312,
  DSA_SECRET_BYTES = 2560,
  DSA_SIGNATURE_BYTES = 2420,
  KEM_PUBLIC_BYTES = 1184,
  KEM_SECRET_BYTES = 2400,
  KEM_CIPHERTEXT_BYTES = 1088,
  KEM_SHARED_BYTES = 32,
  BYTE_LIMIT = 1048576,
  REQUEST_UNITS = 2200000
};

static ZxValue field(ZxRuntime *r, ZxValue object, const char *name) {
  if (object.type == ZX_OBJECT) {
    return zx_get(r, object, zx_utf8(r, name));
  }
  return zx_void();
}

static int equal(ZxValue value, const char *text) {
  size_t n = strlen(text);
  if (value.type != ZX_STRING || value.heap->length != n) {
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    if (value.heap->text[i] != (unsigned char)text[i]) {
      return 0;
    }
  }
  return 1;
}

static int digit(unsigned c) {
  if (c >= '0' && c <= '9') {
    return (int)c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return (int)c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return (int)c - 'A' + 10;
  }
  return -1;
}

// Decodes an even-length hex string of at most max bytes; empty input yields
// an empty buffer so empty messages stay signable. The caller frees the
// result, cleansing it first whenever it holds secrets.
static unsigned char *decode(ZxValue value, size_t max, size_t *out_n) {
  if (value.type != ZX_STRING || value.heap->length % 2 ||
      value.heap->length / 2 > max) {
    return NULL;
  }
  size_t n = value.heap->length / 2;
  unsigned char *bytes = malloc(n ? n : 1);
  if (!bytes) {
    return NULL;
  }
  for (size_t i = 0; i < n; i++) {
    int a = digit(value.heap->text[i * 2]);
    int b = digit(value.heap->text[i * 2 + 1]);
    if (a < 0 || b < 0) {
      free(bytes);
      return NULL;
    }
    bytes[i] = (unsigned char)(a * 16 + b);
  }
  *out_n = n;
  return bytes;
}

static ZxValue hex(ZxRuntime *r, const unsigned char *bytes, size_t n) {
  static const char digits[] = "0123456789abcdef";
  char *text = malloc(n * 2);
  if (!text) {
    return zx_void();
  }
  for (size_t i = 0; i < n; i++) {
    text[i * 2] = digits[bytes[i] >> 4];
    text[i * 2 + 1] = digits[bytes[i] & 15];
  }
  ZxValue value = zx_utf8_bytes(r, text, n * 2);
  OQS_MEM_cleanse(text, n * 2);
  free(text);
  return value;
}

static ZxValue failure(ZxRuntime *r, const char *error) {
  ZxValue keys[] = {zx_utf8(r, "ok"), zx_utf8(r, "error")};
  ZxValue values[] = {zx_boolean(0), zx_utf8(r, error)};
  return zx_json_stringify(r, zx_object(r, keys, values, 2));
}

static ZxValue one(ZxRuntime *r, const char *name, ZxValue value) {
  ZxValue keys[] = {zx_utf8(r, "ok"), zx_utf8(r, name)};
  ZxValue values[] = {zx_boolean(1), value};
  return zx_json_stringify(r, zx_object(r, keys, values, 2));
}

static ZxValue keypair(ZxRuntime *r, ZxValue public_hex, ZxValue secret_hex) {
  ZxValue keys[] = {zx_utf8(r, "ok"), zx_utf8(r, "public_key"),
                    zx_utf8(r, "secret_key")};
  ZxValue values[] = {zx_boolean(1), public_hex, secret_hex};
  return zx_json_stringify(r, zx_object(r, keys, values, 3));
}

static ZxValue encapsulation(ZxRuntime *r, ZxValue ciphertext_hex, ZxValue shared_hex) {
  ZxValue keys[] = {zx_utf8(r, "ok"), zx_utf8(r, "ciphertext"),
                    zx_utf8(r, "shared_secret")};
  ZxValue values[] = {zx_boolean(1), ciphertext_hex, shared_hex};
  return zx_json_stringify(r, zx_object(r, keys, values, 3));
}

static ZxValue dsa_keypair(ZxRuntime *r) {
  unsigned char pk[DSA_PUBLIC_BYTES];
  unsigned char sk[DSA_SECRET_BYTES];
  OQS_SIG *sig = OQS_SIG_ml_dsa_44_new();
  ZxValue result = zx_void();
  if (sig && OQS_SIG_keypair(sig, pk, sk) == OQS_SUCCESS) {
    result = keypair(r, hex(r, pk, sizeof pk), hex(r, sk, sizeof sk));
  }
  if (sig) {
    OQS_SIG_free(sig);
  }
  OQS_MEM_cleanse(sk, sizeof sk);
  if (result.type == ZX_VOID) {
    return failure(r, "crypto");
  }
  return result;
}

static ZxValue dsa_sign(ZxRuntime *r, ZxValue request) {
  size_t sk_n = 0;
  size_t message_n = 0;
  size_t signature_n = 0;
  unsigned char *sk = decode(field(r, request, "secret_key"), DSA_SECRET_BYTES, &sk_n);
  unsigned char *message = NULL;
  if (sk && sk_n == DSA_SECRET_BYTES) {
    message = decode(field(r, request, "message"), BYTE_LIMIT, &message_n);
  }
  unsigned char *signature = NULL;
  OQS_SIG *sig = NULL;
  const char *error = "request";
  ZxValue result = zx_void();
  if (message) {
    signature = malloc(DSA_SIGNATURE_BYTES);
    sig = signature ? OQS_SIG_ml_dsa_44_new() : NULL;
    error = "crypto";
    if (sig &&
        OQS_SIG_sign(sig, signature, &signature_n, message, message_n, sk) ==
            OQS_SUCCESS &&
        signature_n == DSA_SIGNATURE_BYTES) {
      result = one(r, "signature", hex(r, signature, signature_n));
    }
  }
  if (sig) {
    OQS_SIG_free(sig);
  }
  if (signature) {
    OQS_MEM_cleanse(signature, DSA_SIGNATURE_BYTES);
    free(signature);
  }
  if (message) {
    OQS_MEM_cleanse(message, message_n);
    free(message);
  }
  if (sk) {
    OQS_MEM_cleanse(sk, sk_n);
    free(sk);
  }
  if (result.type == ZX_VOID) {
    return failure(r, error);
  }
  return result;
}

static ZxValue dsa_verify(ZxRuntime *r, ZxValue request) {
  size_t pk_n = 0;
  size_t message_n = 0;
  size_t signature_n = 0;
  unsigned char *pk = decode(field(r, request, "public_key"), DSA_PUBLIC_BYTES, &pk_n);
  unsigned char *message = decode(field(r, request, "message"), BYTE_LIMIT, &message_n);
  unsigned char *signature =
      decode(field(r, request, "signature"), DSA_SIGNATURE_BYTES, &signature_n);
  OQS_SIG *sig = NULL;
  const char *error = "request";
  ZxValue result = zx_void();
  if (pk && pk_n == DSA_PUBLIC_BYTES && message && signature) {
    sig = OQS_SIG_ml_dsa_44_new();
    error = "crypto";
    // liboqs reports unexpected signature lengths as errors; that is an
    // invalid signature, not a broken request.
    if (sig) {
      int valid = signature_n == DSA_SIGNATURE_BYTES &&
                  OQS_SIG_verify(sig, message, message_n, signature, signature_n, pk) ==
                      OQS_SUCCESS;
      result = one(r, "valid", zx_boolean(valid));
    }
  }
  if (sig) {
    OQS_SIG_free(sig);
  }
  free(pk);
  free(signature);
  if (message) {
    OQS_MEM_cleanse(message, message_n);
    free(message);
  }
  if (result.type == ZX_VOID) {
    return failure(r, error);
  }
  return result;
}

static ZxValue kem_keypair(ZxRuntime *r) {
  unsigned char pk[KEM_PUBLIC_BYTES];
  unsigned char sk[KEM_SECRET_BYTES];
  OQS_KEM *kem = OQS_KEM_ml_kem_768_new();
  ZxValue result = zx_void();
  if (kem && OQS_KEM_keypair(kem, pk, sk) == OQS_SUCCESS) {
    result = keypair(r, hex(r, pk, sizeof pk), hex(r, sk, sizeof sk));
  }
  if (kem) {
    OQS_KEM_free(kem);
  }
  OQS_MEM_cleanse(sk, sizeof sk);
  if (result.type == ZX_VOID) {
    return failure(r, "crypto");
  }
  return result;
}

static ZxValue kem_encapsulate(ZxRuntime *r, ZxValue request) {
  size_t pk_n = 0;
  unsigned char *pk = decode(field(r, request, "public_key"), KEM_PUBLIC_BYTES, &pk_n);
  unsigned char ciphertext[KEM_CIPHERTEXT_BYTES];
  unsigned char shared[KEM_SHARED_BYTES];
  OQS_KEM *kem = NULL;
  const char *error = "request";
  ZxValue result = zx_void();
  if (pk && pk_n == KEM_PUBLIC_BYTES) {
    kem = OQS_KEM_ml_kem_768_new();
    error = "crypto";
    if (kem && OQS_KEM_encaps(kem, ciphertext, shared, pk) == OQS_SUCCESS) {
      result = encapsulation(r, hex(r, ciphertext, sizeof ciphertext),
                             hex(r, shared, sizeof shared));
    }
  }
  if (kem) {
    OQS_KEM_free(kem);
  }
  OQS_MEM_cleanse(shared, sizeof shared);
  free(pk);
  if (result.type == ZX_VOID) {
    return failure(r, error);
  }
  return result;
}

static ZxValue kem_decapsulate(ZxRuntime *r, ZxValue request) {
  size_t ciphertext_n = 0;
  size_t sk_n = 0;
  unsigned char *ciphertext =
      decode(field(r, request, "ciphertext"), KEM_CIPHERTEXT_BYTES, &ciphertext_n);
  unsigned char *sk = NULL;
  if (ciphertext && ciphertext_n == KEM_CIPHERTEXT_BYTES) {
    sk = decode(field(r, request, "secret_key"), KEM_SECRET_BYTES, &sk_n);
  }
  unsigned char shared[KEM_SHARED_BYTES];
  OQS_KEM *kem = NULL;
  const char *error = "request";
  ZxValue result = zx_void();
  if (sk && sk_n == KEM_SECRET_BYTES) {
    kem = OQS_KEM_ml_kem_768_new();
    error = "crypto";
    // An altered ciphertext decapsulates successfully into a different
    // secret; FIPS 203 rejects implicitly and the caller authenticates by
    // other means.
    if (kem && OQS_KEM_decaps(kem, shared, ciphertext, sk) == OQS_SUCCESS) {
      result = one(r, "shared_secret", hex(r, shared, sizeof shared));
    }
  }
  if (kem) {
    OQS_KEM_free(kem);
  }
  OQS_MEM_cleanse(shared, sizeof shared);
  free(ciphertext);
  if (sk) {
    OQS_MEM_cleanse(sk, sk_n);
    free(sk);
  }
  if (result.type == ZX_VOID) {
    return failure(r, error);
  }
  return result;
}

static ZxValue random_op(ZxRuntime *r, ZxValue request) {
  ZxValue count = field(r, request, "count");
  if (count.type != ZX_NUMBER || count.number < 1 || count.number > BYTE_LIMIT ||
      count.number != (double)(size_t)count.number) {
    return failure(r, "request");
  }
  size_t n = (size_t)count.number;
  unsigned char *bytes = malloc(n);
  if (!bytes) {
    return failure(r, "crypto");
  }
  OQS_randombytes(bytes, n);
  ZxValue value = hex(r, bytes, n);
  OQS_MEM_cleanse(bytes, n);
  free(bytes);
  if (value.type == ZX_VOID) {
    return failure(r, "crypto");
  }
  return one(r, "bytes", value);
}

static ZxValue call(ZxRuntime *r, void *state, ZxValue input) {
  (void)state;
  if (input.type != ZX_STRING || input.heap->length > REQUEST_UNITS) {
    return failure(r, "request");
  }
  ZxValue parsed = zx_json_parse(r, input, 1);
  if (!zx_truth(field(r, parsed, "ok"))) {
    return failure(r, "request");
  }
  ZxValue request = field(r, parsed, "value");
  ZxValue op = field(r, request, "op");
  if (equal(op, "ml_dsa_44_keypair")) {
    return dsa_keypair(r);
  }
  if (equal(op, "ml_dsa_44_sign")) {
    return dsa_sign(r, request);
  }
  if (equal(op, "ml_dsa_44_verify")) {
    return dsa_verify(r, request);
  }
  if (equal(op, "ml_kem_768_keypair")) {
    return kem_keypair(r);
  }
  if (equal(op, "ml_kem_768_encapsulate")) {
    return kem_encapsulate(r, request);
  }
  if (equal(op, "ml_kem_768_decapsulate")) {
    return kem_decapsulate(r, request);
  }
  if (equal(op, "random")) {
    return random_op(r, request);
  }
  return failure(r, "request");
}

void zx_oqs_prepare(ZxRuntime *r, void *platform) {
  (void)platform;
  OQS_init();
  zx_register_service(r, "oqs", call, NULL, NULL);
}
