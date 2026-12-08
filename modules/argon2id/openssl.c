#include "../host/services.h"
#include "zx/json.h"
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <pthread.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  pthread_t thread;
  pthread_mutex_t lock;
  int active, done, cancelled, ok, id, next;
  uint32_t memory, passes, lanes, length;
  size_t password_n, salt_n;
  unsigned char password[511], salt[64], output[64];
} Derivation;

static ZxValue field(ZxRuntime *r, ZxValue object, const char *name) {
  return object.type == ZX_OBJECT ? zx_get(r, object, zx_utf8(r, name)) : zx_void();
}

static int equal(ZxValue v, const char *text) {
  size_t n = strlen(text);
  if (v.type != ZX_STRING || v.heap->length != n) {
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    if (v.heap->text[i] != (unsigned char)text[i]) {
      return 0;
    }
  }
  return 1;
}

static int integer(ZxValue v, double min, double max) {
  return v.type == ZX_NUMBER && v.number >= min && v.number <= max &&
         floor(v.number) == v.number;
}

static int decode(ZxValue v, unsigned char *bytes, size_t min, size_t max,
                  size_t *length) {
  if (v.type != ZX_STRING || v.heap->length % 2 || v.heap->length / 2 < min ||
      v.heap->length / 2 > max) {
    return 0;
  }
  *length = v.heap->length / 2;
  for (size_t i = 0; i < *length; i++) {
    unsigned byte = 0;
    for (size_t j = 0; j < 2; j++) {
      unsigned c = v.heap->text[i * 2 + j];
      if (c >= '0' && c <= '9') {
        c -= '0';
      } else if (c >= 'a' && c <= 'f') {
        c = c - 'a' + 10;
      } else if (c >= 'A' && c <= 'F') {
        c = c - 'A' + 10;
      } else {
        return 0;
      }
      byte = byte * 16 + c;
    }
    bytes[i] = (unsigned char)byte;
  }
  return 1;
}

static ZxValue error(ZxRuntime *r, const char *text) {
  ZxValue names[] = {zx_utf8(r, "state"), zx_utf8(r, "error")};
  ZxValue values[] = {zx_utf8(r, "error"), zx_utf8(r, text)};
  return zx_json_stringify(r, zx_object(r, names, values, 2));
}

static void *derive(void *state) {
  Derivation *d = state;
  uint32_t version = 0x13, threads = 1, clean = 1;
  OSSL_PARAM params[] = {
      OSSL_PARAM_octet_string(OSSL_KDF_PARAM_PASSWORD, d->password, d->password_n),
      OSSL_PARAM_octet_string(OSSL_KDF_PARAM_SALT, d->salt, d->salt_n),
      OSSL_PARAM_uint32(OSSL_KDF_PARAM_ARGON2_MEMCOST, &d->memory),
      OSSL_PARAM_uint32(OSSL_KDF_PARAM_ITER, &d->passes),
      OSSL_PARAM_uint32(OSSL_KDF_PARAM_ARGON2_LANES, &d->lanes),
      OSSL_PARAM_uint32(OSSL_KDF_PARAM_THREADS, &threads),
      OSSL_PARAM_uint32(OSSL_KDF_PARAM_ARGON2_VERSION, &version),
      OSSL_PARAM_uint32(OSSL_KDF_PARAM_EARLY_CLEAN, &clean),
      OSSL_PARAM_END};
  EVP_KDF *kdf = EVP_KDF_fetch(NULL, "ARGON2ID", NULL);
  EVP_KDF_CTX *ctx = kdf ? EVP_KDF_CTX_new(kdf) : NULL;
  int ok = ctx && EVP_KDF_derive(ctx, d->output, d->length, params) == 1;
  EVP_KDF_CTX_free(ctx);
  EVP_KDF_free(kdf);
  OPENSSL_cleanse(d->password, sizeof d->password);
  pthread_mutex_lock(&d->lock);
  d->ok = ok;
  d->done = 1;
  if (d->cancelled) {
    OPENSSL_cleanse(d->output, sizeof d->output);
  }
  pthread_mutex_unlock(&d->lock);
  return NULL;
}

// Called only on the runtime thread, after observing done under the mutex.
static void clear(Derivation *d) {
  pthread_join(d->thread, NULL);
  OPENSSL_cleanse(d->password, sizeof d->password);
  OPENSSL_cleanse(d->output, sizeof d->output);
  d->active = d->done = d->cancelled = 0;
}

static ZxValue call(ZxRuntime *r, void *state, ZxValue input) {
  Derivation *d = state;
  if (input.type != ZX_STRING || input.heap->length > 2048) {
    return error(r, "request");
  }
  ZxValue parsed = zx_json_parse(r, input, 1);
  if (!zx_truth(field(r, parsed, "ok"))) {
    return error(r, "request");
  }
  ZxValue q = field(r, parsed, "value"), op = field(r, q, "op");
  if (equal(op, "start")) {
    ZxValue m = field(r, q, "memoryKiB"), t = field(r, q, "passes"),
            p = field(r, q, "lanes"), n = field(r, q, "length");
    if (!integer(p, 1, 4) || !integer(m, 8 * p.number, 65536) || !integer(t, 1, 10) ||
        m.number * t.number > 196608 || !integer(n, 16, 64)) {
      return error(r, "request");
    }
    pthread_mutex_lock(&d->lock);
    int reclaim = d->active && d->cancelled && d->done;
    pthread_mutex_unlock(&d->lock);
    if (reclaim) {
      clear(d);
    }
    if (d->active || d->next == 2147483647) {
      return error(r, "busy");
    }
    if (!decode(field(r, q, "password"), d->password, 0, sizeof d->password,
                &d->password_n) ||
        !decode(field(r, q, "salt"), d->salt, 8, sizeof d->salt, &d->salt_n)) {
      OPENSSL_cleanse(d->password, sizeof d->password);
      return error(r, "request");
    }
    d->memory = (uint32_t)m.number;
    d->passes = (uint32_t)t.number;
    d->lanes = (uint32_t)p.number;
    d->length = (uint32_t)n.number;
    d->id = ++d->next;
    d->active = 1;
    if (pthread_create(&d->thread, NULL, derive, d)) {
      d->active = 0;
      OPENSSL_cleanse(d->password, sizeof d->password);
      return error(r, "crypto");
    }
    ZxValue names[] = {zx_utf8(r, "state"), zx_utf8(r, "id")},
            values[] = {zx_utf8(r, "started"), zx_number(d->id)};
    return zx_json_stringify(r, zx_object(r, names, values, 2));
  }
  ZxValue id = field(r, q, "id");
  if ((!equal(op, "poll") && !equal(op, "cancel")) || !integer(id, 1, 2147483647)) {
    return error(r, "request");
  }
  pthread_mutex_lock(&d->lock);
  if (!d->active || d->cancelled || d->id != (int)id.number) {
    pthread_mutex_unlock(&d->lock);
    return error(r, "unknown");
  }
  if (equal(op, "cancel")) {
    d->cancelled = 1;
    if (d->done) {
      OPENSSL_cleanse(d->output, sizeof d->output);
    }
    pthread_mutex_unlock(&d->lock);
    return zx_utf8(r, "{\"state\":\"cancelled\"}");
  }
  int done = d->done, ok = d->ok;
  pthread_mutex_unlock(&d->lock);
  if (!done) {
    return zx_utf8(r, "{\"state\":\"pending\"}");
  }
  ZxValue result = error(r, "crypto");
  if (ok) {
    static const char digits[] = "0123456789abcdef";
    char text[128];
    for (uint32_t i = 0; i < d->length; i++) {
      text[i * 2] = digits[d->output[i] >> 4];
      text[i * 2 + 1] = digits[d->output[i] & 15];
    }
    ZxValue names[] = {zx_utf8(r, "state"), zx_utf8(r, "hex")},
            values[] = {zx_utf8(r, "done"), zx_utf8_bytes(r, text, d->length * 2)};
    result = zx_json_stringify(r, zx_object(r, names, values, 2));
    OPENSSL_cleanse(text, sizeof text);
  }
  clear(d);
  return result;
}

static void dispose(void *state) {
  Derivation *d = state;
  if (d->active) {
    clear(d);
  }
  pthread_mutex_destroy(&d->lock);
  OPENSSL_cleanse(d, sizeof *d);
  free(d);
}

void zx_argon2id_prepare(ZxRuntime *r, void *platform) {
  (void)platform;
  Derivation *d = calloc(1, sizeof *d);
  if (!d || pthread_mutex_init(&d->lock, NULL)) {
    zx_error("cannot initialize Argon2id");
  }
  zx_register_service(r, "argon2id", call, d, dispose);
}
