#include "../host/services.h"
#include "zx/json.h"
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/params.h>
#include <stdlib.h>
#include <string.h>

enum {
  PUBLIC_BYTES = 1312,
  PRIVATE_BYTES = 2560,
  SIGNATURE_BYTES = 2420,
  MESSAGE_BYTES = 1048576,
  REQUEST_UNITS = 6320000
};

static ZxValue field(ZxRuntime *r, ZxValue object, const char *name) {
  return object.type == ZX_OBJECT ? zx_get(r, object, zx_utf8(r, name)) : zx_void();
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

static int decode(ZxValue value, unsigned char *bytes, size_t n) {
  if (value.type != ZX_STRING || value.heap->length != n * 2) {
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    int a = digit(value.heap->text[i * 2]), b = digit(value.heap->text[i * 2 + 1]);
    if (a < 0 || b < 0) {
      return 0;
    }
    bytes[i] = (unsigned char)(a * 16 + b);
  }
  return 1;
}

static ZxValue hex(ZxRuntime *r, const unsigned char *bytes, size_t n) {
  static const char digits[] = "0123456789abcdef";
  char text[PRIVATE_BYTES * 2];
  for (size_t i = 0; i < n; i++) {
    text[i * 2] = digits[bytes[i] >> 4];
    text[i * 2 + 1] = digits[bytes[i] & 15];
  }
  ZxValue value = zx_utf8_bytes(r, text, n * 2);
  OPENSSL_cleanse(text, n * 2);
  return value;
}

static ZxValue failure(ZxRuntime *r, const char *error) {
  ZxValue keys[] = {zx_utf8(r, "ok"), zx_utf8(r, "error")};
  ZxValue values[] = {zx_boolean(0), zx_utf8(r, error)};
  return zx_json_stringify(r, zx_object(r, keys, values, 2));
}

static ZxValue success(ZxRuntime *r, const char *name, ZxValue value) {
  ZxValue keys[] = {zx_utf8(r, "ok"), zx_utf8(r, name)};
  ZxValue values[] = {zx_boolean(1), value};
  return zx_json_stringify(r, zx_object(r, keys, values, 2));
}

static EVP_PKEY *load(const unsigned char *bytes, size_t n, int private_key) {
  EVP_PKEY *key = NULL;
  EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new_from_name(NULL, "ML-DSA-44", NULL);
  OSSL_PARAM params[] = {OSSL_PARAM_octet_string(private_key ? OSSL_PKEY_PARAM_PRIV_KEY
                                                             : OSSL_PKEY_PARAM_PUB_KEY,
                                                 (void *)bytes, n),
                         OSSL_PARAM_END};
  if (!ctx || EVP_PKEY_fromdata_init(ctx) <= 0 ||
      EVP_PKEY_fromdata(ctx, &key, private_key ? EVP_PKEY_KEYPAIR : EVP_PKEY_PUBLIC_KEY,
                        params) <= 0) {
    EVP_PKEY_free(key);
    key = NULL;
  }
  EVP_PKEY_CTX_free(ctx);
  return key;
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
  ZxValue request = field(r, parsed, "value"), op = field(r, request, "op");
  unsigned char priv[PRIVATE_BYTES] = {0}, pub[PUBLIC_BYTES], sig[SIGNATURE_BYTES];
  size_t pub_n = sizeof pub, priv_n = sizeof priv, sig_n = sizeof sig, message_n = 0;
  EVP_PKEY *key = NULL;
  EVP_PKEY_CTX *ctx = NULL;
  EVP_SIGNATURE *algorithm = NULL;
  char *message = NULL;
  const char *error = "crypto";
  ZxValue result = zx_void();
  if (equal(op, "generate")) {
    key = EVP_PKEY_Q_keygen(NULL, NULL, "ML-DSA-44");
    if (!key ||
        EVP_PKEY_get_octet_string_param(key, OSSL_PKEY_PARAM_PUB_KEY, pub, sizeof pub,
                                        &pub_n) <= 0 ||
        pub_n != sizeof pub ||
        EVP_PKEY_get_octet_string_param(key, OSSL_PKEY_PARAM_PRIV_KEY, priv,
                                        sizeof priv, &priv_n) <= 0 ||
        priv_n != sizeof priv) {
      goto done;
    }
    ZxValue names[] = {zx_utf8(r, "ok"), zx_utf8(r, "publicKey"),
                       zx_utf8(r, "privateKey")};
    ZxValue values[] = {zx_boolean(1), hex(r, pub, sizeof pub),
                        hex(r, priv, sizeof priv)};
    result = zx_json_stringify(r, zx_object(r, names, values, 3));
    goto done;
  }
  int derive = equal(op, "public"), sign = equal(op, "sign"),
      verify = equal(op, "verify");
  error = "request";
  if (!derive && !sign && !verify) {
    goto done;
  }
  if (verify) {
    if (!decode(field(r, request, "publicKey"), pub, sizeof pub) ||
        !decode(field(r, request, "signature"), sig, sizeof sig)) {
      goto done;
    }
    key = load(pub, sizeof pub, 0);
  } else {
    if (!decode(field(r, request, "privateKey"), priv, sizeof priv)) {
      goto done;
    }
    key = load(priv, sizeof priv, 1);
  }
  error = "key";
  if (!key) {
    goto done;
  }
  error = "crypto";
  if (derive) {
    if (EVP_PKEY_get_octet_string_param(key, OSSL_PKEY_PARAM_PUB_KEY, pub, sizeof pub,
                                        &pub_n) > 0 &&
        pub_n == sizeof pub) {
      result = success(r, "publicKey", hex(r, pub, sizeof pub));
    }
    goto done;
  }
  ZxValue text = field(r, request, "message");
  error = "request";
  if (text.type != ZX_STRING || text.heap->length > MESSAGE_BYTES) {
    goto done;
  }
  message = zx_to_utf8_bytes(r, text, &message_n);
  if (message_n > MESSAGE_BYTES) {
    goto done;
  }
  error = "crypto";
  ctx = EVP_PKEY_CTX_new_from_pkey(NULL, key, NULL);
  algorithm = EVP_SIGNATURE_fetch(NULL, "ML-DSA-44", NULL);
  if (!ctx || !algorithm) {
    goto done;
  }
  if (sign) {
    if (EVP_PKEY_sign_message_init(ctx, algorithm, NULL) > 0 &&
        EVP_PKEY_sign(ctx, sig, &sig_n, (unsigned char *)message, message_n) > 0 &&
        sig_n == sizeof sig) {
      result = success(r, "signature", hex(r, sig, sizeof sig));
    }
  } else if (EVP_PKEY_verify_message_init(ctx, algorithm, NULL) > 0) {
    int valid =
        EVP_PKEY_verify(ctx, sig, sizeof sig, (unsigned char *)message, message_n);
    if (valid >= 0) {
      result = success(r, "valid", zx_boolean(valid == 1));
    }
  }
done:
  EVP_SIGNATURE_free(algorithm);
  EVP_PKEY_CTX_free(ctx);
  EVP_PKEY_free(key);
  if (message) {
    OPENSSL_cleanse(message, message_n);
    free(message);
  }
  OPENSSL_cleanse(priv, sizeof priv);
  OPENSSL_cleanse(sig, sizeof sig);
  return result.type == ZX_VOID ? failure(r, error) : result;
}

void zx_mldsa44_prepare(ZxRuntime *r, void *platform) {
  (void)platform;
  zx_register_service(r, "mldsa44", call, NULL, NULL);
}
