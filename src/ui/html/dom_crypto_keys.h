#include "dom_crypto_library.h"

/* The algorithms of Web Crypto, in the order of crypto_names. */
enum {
  CRYPTO_GCM,
  CRYPTO_CBC,
  CRYPTO_CTR,
  CRYPTO_KW,
  CRYPTO_HMAC,
  CRYPTO_PBKDF2,
  CRYPTO_HKDF,
  CRYPTO_PSS,
  CRYPTO_OAEP,
  CRYPTO_PKCS1,
  CRYPTO_ECDSA,
  CRYPTO_ECDH,
  CRYPTO_ED25519,
  CRYPTO_X25519,
  CRYPTO_SHA1,
  CRYPTO_SHA256,
  CRYPTO_SHA384,
  CRYPTO_SHA512,
  CRYPTO_ALGORITHMS
};

static const char *const crypto_names[] = {
    "AES-GCM", "AES-CBC",  "AES-CTR",           "AES-KW", "HMAC", "PBKDF2",  "HKDF",
    "RSA-PSS", "RSA-OAEP", "RSASSA-PKCS1-v1_5", "ECDSA",  "ECDH", "Ed25519", "X25519",
    "SHA-1",   "SHA-256",  "SHA-384",           "SHA-512"};

/* What a key may be used for, in the order in which CryptoKey.usages lists it. */
enum {
  USE_ENCRYPT = 1,
  USE_DECRYPT = 2,
  USE_SIGN = 4,
  USE_VERIFY = 8,
  USE_DERIVE_KEY = 16,
  USE_DERIVE_BITS = 32,
  USE_WRAP = 64,
  USE_UNWRAP = 128
};

static const char *const crypto_usages[] = {"encrypt", "decrypt",   "sign",
                                            "verify",  "deriveKey", "deriveBits",
                                            "wrapKey", "unwrapKey"};

enum { KEY_SECRET, KEY_PUBLIC, KEY_PRIVATE };

static const struct {
  const char *name, *group, *hash;
  int size;
} crypto_curves[] = {{"P-256", "prime256v1", "ES256", 32},
                     {"P-384", "secp384r1", "ES384", 48},
                     {"P-521", "secp521r1", "ES512", 66}};

/* The key material never leaves this record except through exportKey. */
typedef struct {
  int algorithm, type, hash, curve;
  size_t size;
  unsigned char *bytes;
  void *pkey;
  const CryptoLibrary *library;
} CryptoKey;

static void crypto_key_free(void *data) {
  CryptoKey *key = data;
  if (key->library) {
    if (key->bytes) {
      key->library->OPENSSL_cleanse(key->bytes, key->size);
    }
    key->library->EVP_PKEY_free(key->pkey);
  }
  free(key->bytes);
  free(key);
}

static const ZxClass crypto_key_class = {"CryptoKeyData", crypto_key_free, NULL};

/* The state of a CryptoKey object. */
enum { CK_DATA, CK_TYPE, CK_EXTRACTABLE, CK_ALGORITHM, CK_USAGES, CK_USES, CK_COUNT };

/* An algorithm after its members were converted. */
enum { CP_IV, CP_AD, CP_LABEL, CP_SALT, CP_INFO, CP_EXPONENT, CP_PUBLIC, CP_COUNT };

typedef struct {
  int id, hash, curve;
  double length, tag, iterations, salt_length, modulus; /* -1 when they are absent */
  ZxValue values[CP_COUNT];
  ZxRoots roots;
} CryptoParams;

static int crypto_aes(int id) {
  return id <= CRYPTO_KW;
}

static int crypto_rsa(int id) {
  return id >= CRYPTO_PSS && id <= CRYPTO_PKCS1;
}

static int crypto_ec(int id) {
  return id == CRYPTO_ECDSA || id == CRYPTO_ECDH;
}

static int crypto_okp(int id) {
  return id == CRYPTO_ED25519 || id == CRYPTO_X25519;
}

static const void *crypto_digest(const CryptoLibrary *c, int hash) {
  static const char *const names[] = {"SHA1", "SHA256", "SHA384", "SHA512"};
  return c->EVP_get_digestbyname(names[hash - CRYPTO_SHA1]);
}

static int crypto_digest_size(int hash) {
  static const int sizes[] = {20, 32, 48, 64};
  return sizes[hash - CRYPTO_SHA1];
}

static _Noreturn void crypto_failed(ZxRuntime *r) {
  dom_exception(r, "OperationError",
                "The operation failed for an algorithm-specific "
                "reason");
}

static ZxValue crypto_bytes(ZxRuntime *r, const void *bytes, size_t size) {
  void *zeros = bytes ? NULL : calloc(size ? size : 1, 1);
  if (!bytes && !zeros) {
    zx_error("out of memory");
  }
  ZxValue result = zx_numeric_array(r, ZX_TA_U8, bytes ? bytes : zeros, size);
  free(zeros);
  return result;
}

static unsigned char *bytes_of(ZxValue view, size_t *size) {
  int kind;
  *size = 0;
  return (unsigned char *)zx_numeric_elements(view, &kind, size);
}

static ZxValue crypto_buffer(ZxRuntime *r, ZxValue view) {
  return field(r, view, "buffer");
}

/* A copy of the bytes of a BufferSource, so that a program can change its own. */
static ZxValue crypto_source(ZxRuntime *r, ZxValue value) {
  if (value.type != ZX_USERDATA ||
      !token_in("ArrayBuffer TypedArray DataView", value.heap->userdata_class->name)) {
    dom_exception(r, "TypeError",
                  "The provided value is not of type '(ArrayBuffer or "
                  "ArrayBufferView)'");
  }
  int view = strcmp(value.heap->userdata_class->name, "ArrayBuffer") != 0;
  ZxValue params[] = {zx_number(ZX_TA_U8), zx_number(ZX_TA_NEW),
                      view ? field(r, value, "buffer") : value,
                      view ? field(r, value, "byteOffset") : zx_number(0),
                      field(r, value, "byteLength")};
  size_t size;
  const void *bytes =
      bytes_of(zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), params, 5), &size);
  if (size > INT_MAX) {
    crypto_failed(r);
  }
  return crypto_bytes(r, bytes, size);
}

static ZxValue base64url_text(ZxRuntime *r, const unsigned char *bytes, size_t size) {
  static const char digits[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  char *text = malloc(size * 4 / 3 + 4), *end = text;
  if (!text) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < size; i += 3) {
    uint32_t bits = (uint32_t)bytes[i] << 16 |
                    (i + 1 < size ? (uint32_t)bytes[i + 1] << 8 : 0) |
                    (i + 2 < size ? bytes[i + 2] : 0);
    for (int k = 0; k < 4 && (k < 2 || i + (size_t)k <= size); k++) {
      *end++ = digits[bits >> (18 - 6 * k) & 63];
    }
  }
  ZxValue result = zx_utf8_bytes(r, text, (size_t)(end - text));
  free(text);
  return result;
}

static ZxValue base64url_bytes(ZxRuntime *r, ZxValue text) {
  size_t length = text.heap->length, size = 0;
  ZxValue result = crypto_bytes(r, NULL, length * 3 / 4);
  unsigned char *bytes = bytes_of(result, &size);
  uint32_t bits = 0;
  size_t at = 0;
  for (size_t i = 0; i < length; i++) {
    unsigned c = text.heap->text[i];
    int digit = c >= 'A' && c <= 'Z'   ? (int)c - 'A'
                : c >= 'a' && c <= 'z' ? (int)c - 'a' + 26
                : c >= '0' && c <= '9' ? (int)c - '0' + 52
                : c == '-'             ? 62
                : c == '_'             ? 63
                                       : -1;
    if (digit < 0 || (length % 4 == 1)) {
      dom_exception(r, "DataError", "Invalid base64url text in the JSON Web Key");
    }
    bits = bits << 6 | (uint32_t)digit;
    if (i % 4 && at < size) {
      bytes[at++] = (unsigned char)(bits >> (6 - 2 * (i % 4)));
    }
  }
  return result;
}

/* Makes the record of a key. It owns what BYTES and PKEY get, also when a later step
 * throws. */
static ZxValue crypto_key_data(ZxRuntime *r, const CryptoLibrary *c, int algorithm,
                               int type, CryptoKey **out) {
  CryptoKey *key = calloc(1, sizeof *key);
  if (!key) {
    zx_error("out of memory");
  }
  key->algorithm = algorithm;
  key->type = type;
  key->library = c;
  *out = key;
  return zx_userdata(r, &crypto_key_class, key, zx_void());
}

static void crypto_key_bytes(CryptoKey *key, const void *bytes, size_t size) {
  key->bytes = malloc(size ? size : 1);
  if (!key->bytes) {
    zx_error("out of memory");
  }
  if (size) {
    memcpy(key->bytes, bytes, size);
  }
  key->size = size;
}

/* The CryptoKey object of DATA; what its algorithm says comes from the key itself. */
static ZxValue crypto_key_object(ZxRuntime *r, ZxValue data, int extractable,
                                 unsigned uses) {
  static const char *const types[] = {"secret", "public", "private"};
  CryptoKey *key = zx_userdata_data(data, &crypto_key_class);
  const CryptoLibrary *c = key->library;
  ZxValue live[] = {data, zx_object(r, NULL, NULL, 0), zx_array(r, NULL, 0)};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  put(r, live[1], "name", zx_utf8(r, crypto_names[key->algorithm]));
  if (crypto_aes(key->algorithm) || key->algorithm == CRYPTO_HMAC) {
    put(r, live[1], "length", zx_number((double)key->size * 8));
  } else if (crypto_rsa(key->algorithm)) {
    put(r, live[1], "modulusLength", zx_number(c->EVP_PKEY_get_bits(key->pkey)));
    void *e = NULL;
    unsigned char bytes[64];
    if (!c->EVP_PKEY_get_bn_param(key->pkey, "e", &e)) {
      crypto_failed(r);
    }
    int size = (c->BN_num_bits(e) + 7) / 8;
    int fits = size <= (int)sizeof bytes && c->BN_bn2binpad(e, bytes, size) >= 0;
    c->BN_clear_free(e);
    if (!fits) {
      crypto_failed(r);
    }
    put(r, live[1], "publicExponent", crypto_bytes(r, bytes, (size_t)size));
  } else if (crypto_ec(key->algorithm)) {
    put(r, live[1], "namedCurve", zx_utf8(r, crypto_curves[key->curve].name));
  }
  if (key->hash) {
    ZxValue hash = zx_object(r, NULL, NULL, 0);
    put(r, hash, "name", zx_utf8(r, crypto_names[key->hash]));
    put(r, live[1], "hash", hash);
  }
  for (int i = 0; i < 8; i++) {
    if (uses & 1u << i) {
      push(r, live[2], zx_utf8(r, crypto_usages[i]));
    }
  }
  ZxValue state[CK_COUNT] = {data,
                             zx_utf8(r, types[key->type]),
                             zx_boolean(extractable),
                             live[1],
                             live[2],
                             zx_number(uses)};
  ZxValue result = webidl_instance(
      r, HOST_CRYPTO_KEY_KEY, "CryptoKey", zx_array(r, state, CK_COUNT),
      field(r, host_state(r).heap->items[HOST_CRYPTO_KEY_KEY], "prototype"));
  r->roots = roots.parent;
  return result;
}

/* What a key of an algorithm may be used for. */
static unsigned crypto_key_uses(int algorithm, int type) {
  static const unsigned encrypt[] = {USE_ENCRYPT | USE_DECRYPT | USE_WRAP | USE_UNWRAP,
                                     USE_ENCRYPT | USE_WRAP, USE_DECRYPT | USE_UNWRAP};
  static const unsigned sign[] = {USE_SIGN | USE_VERIFY, USE_VERIFY, USE_SIGN};
  switch (algorithm) {
  case CRYPTO_GCM:
  case CRYPTO_CBC:
  case CRYPTO_CTR:
  case CRYPTO_OAEP:
    return encrypt[type];
  case CRYPTO_KW:
    return USE_WRAP | USE_UNWRAP;
  case CRYPTO_ECDH:
  case CRYPTO_X25519:
  case CRYPTO_PBKDF2:
  case CRYPTO_HKDF:
    return type == KEY_PUBLIC ? 0 : USE_DERIVE_KEY | USE_DERIVE_BITS;
  default:
    return sign[type];
  }
}

static void check_key_uses(ZxRuntime *r, int algorithm, int type, unsigned uses) {
  if (uses & ~crypto_key_uses(algorithm, type)) {
    throw_dom_exception(r, "SyntaxError", "Unsupported key usage for this key");
  }
  if (!uses && type != KEY_PUBLIC) {
    throw_dom_exception(r, "SyntaxError", "Usages cannot be empty when creating a key");
  }
}

/* The members of a JSON Web Key in the order in which they are converted. */
enum {
  JWK_ALG,
  JWK_CRV,
  JWK_D,
  JWK_DP,
  JWK_DQ,
  JWK_E,
  JWK_EXT,
  JWK_K,
  JWK_OPS,
  JWK_KTY,
  JWK_N,
  JWK_OTH,
  JWK_P,
  JWK_Q,
  JWK_QI,
  JWK_USE,
  JWK_X,
  JWK_Y,
  JWK_COUNT
};

static const char *const jwk_names[] = {"alg", "crv", "d",       "dp",  "dq", "e",
                                        "ext", "k",   "key_ops", "kty", "n",  "oth",
                                        "p",   "q",   "qi",      "use", "x",  "y"};

static ZxValue crypto_sequence(ZxRuntime *r, ZxValue value) {
  if (!webidl_object(value) ||
      (value.type != ZX_ARRAY &&
       zx_get(r, value, well_known(r, "iterator")).type != ZX_FUNCTION)) {
    dom_exception(r, "TypeError",
                  "The provided value cannot be converted to a sequence");
  }
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &value, 1);
}

static unsigned crypto_uses(ZxRuntime *r, ZxValue value) {
  ZxValue live[] = {crypto_sequence(r, value), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  unsigned uses = 0;
  for (size_t i = 0; i < live[0].heap->length; i++) {
    live[1] = zx_text(r, live[0].heap->items[i]);
    int found = 0;
    for (int k = 0; k < 8; k++) {
      if (zx_same_value(live[1], zx_utf8(r, crypto_usages[k]))) {
        uses |= 1u << k;
        found = 1;
      }
    }
    if (!found) {
      dom_exception(r, "TypeError",
                    "The provided value is not a valid enum value of type "
                    "KeyUsage");
    }
  }
  r->roots = roots.parent;
  return uses;
}

static void read_web_key(ZxRuntime *r, ZxValue value, ZxValue jwk[JWK_COUNT]) {
  if (!webidl_object(value)) {
    dom_exception(r, "TypeError", "The provided value is not of type 'JsonWebKey'");
  }
  for (int i = 0; i < JWK_COUNT; i++) {
    ZxValue member = jwk[i] = field(r, value, jwk_names[i]);
    if (member.type == ZX_VOID) {
      continue;
    }
    if (i == JWK_EXT) {
      jwk[i] = zx_boolean(zx_truth(member));
      continue;
    }
    if (i != JWK_OPS && i != JWK_OTH) {
      jwk[i] = zx_text(r, member);
      continue;
    }
    jwk[i] = crypto_sequence(r, member);
    for (size_t k = 0; k < jwk[i].heap->length; k++) {
      ZxValue item = jwk[i].heap->items[k];
      if (i == JWK_OPS) {
        jwk[i].heap->items[k] = zx_text(r, item);
        continue;
      }
      if (item.type != ZX_VOID && item.type != ZX_NULL && !webidl_object(item)) {
        dom_exception(r, "TypeError",
                      "The provided value is not of type "
                      "'RsaOtherPrimesInfo'");
      }
      const char *const parts[] = {"d", "r", "t"};
      for (int n = 0; n < 3 && webidl_object(item); n++) {
        ZxValue part = field(r, item, parts[n]);
        if (part.type != ZX_VOID) {
          zx_text(r, part);
        }
      }
    }
  }
}

static int jwk_is(ZxRuntime *r, ZxValue member, const char *text) {
  return member.type == ZX_STRING && zx_same_value(member, zx_utf8(r, text));
}

static ZxValue jwk_bytes(ZxRuntime *r, ZxValue member) {
  if (member.type != ZX_STRING) {
    dom_exception(r, "DataError", "The JSON Web Key lacks a member");
  }
  return base64url_bytes(r, member);
}

/* The name that a JSON Web Key has for an algorithm. */
static void jwk_algorithm(const CryptoKey *key, char text[24]) {
  static const char *const aes[] = {"GCM", "CBC", "CTR", "KW"};
  static const char *const bits[] = {"1", "256", "384", "512"};
  const char *hash = key->hash ? bits[key->hash - CRYPTO_SHA1] : "";
  if (crypto_aes(key->algorithm)) {
    snprintf(text, 24, "A%zu%s", key->size * 8, aes[key->algorithm]);
  } else if (key->algorithm == CRYPTO_OAEP) {
    snprintf(text, 24, "RSA-OAEP%s%s", key->hash == CRYPTO_SHA1 ? "" : "-",
             key->hash == CRYPTO_SHA1 ? "" : hash);
  } else if (key->algorithm == CRYPTO_ECDSA) {
    snprintf(text, 24, "%s", crypto_curves[key->curve].hash);
  } else {
    snprintf(text, 24, "%s%s",
             key->algorithm == CRYPTO_HMAC  ? "HS"
             : key->algorithm == CRYPTO_PSS ? "PS"
                                            : "RS",
             hash);
  }
}

/* Checks what every kind of JSON Web Key says about its use. */
static void check_web_key(ZxRuntime *r, const CryptoKey *key, ZxValue *jwk,
                          int extractable, unsigned uses) {
  int sign = crypto_key_uses(key->algorithm, KEY_PRIVATE) & USE_SIGN;
  if (uses && jwk[JWK_USE].type == ZX_STRING &&
      !jwk_is(r, jwk[JWK_USE], sign ? "sig" : "enc")) {
    dom_exception(r, "DataError", "Invalid JWK \"use\" Parameter");
  }
  if (jwk[JWK_OPS].type == ZX_ARRAY) {
    unsigned listed = 0;
    for (size_t i = 0; i < jwk[JWK_OPS].heap->length; i++) {
      for (int k = 0; k < 8; k++) {
        if (jwk_is(r, jwk[JWK_OPS].heap->items[i], crypto_usages[k])) {
          if (listed & 1u << k) {
            dom_exception(r, "DataError", "Duplicate key operation");
          }
          listed |= 1u << k;
        }
      }
    }
    if (uses & ~listed) {
      dom_exception(r, "DataError", "Key operations and usage mismatch");
    }
  }
  if (extractable && jwk[JWK_EXT].type == ZX_BOOLEAN && !zx_truth(jwk[JWK_EXT])) {
    dom_exception(r, "DataError", "JWK \"ext\" Parameter and extractable mismatch");
  }
  char expected[24];
  if (jwk[JWK_ALG].type == ZX_STRING && key->algorithm != CRYPTO_ECDH &&
      !crypto_okp(key->algorithm)) {
    jwk_algorithm(key, expected);
    if (!jwk_is(r, jwk[JWK_ALG], expected)) {
      dom_exception(r, "DataError",
                    "JWK \"alg\" does not match the requested algorithm");
    }
  }
}

/* Makes the public or private key of ID that BUILD describes, and frees BUILD. */
static void *key_from_parameters(const CryptoLibrary *c, const char *id, void *build,
                                 int private) {
  void *params = c->OSSL_PARAM_BLD_to_param(build), *pkey = NULL;
  void *context = c->EVP_PKEY_CTX_new_from_name(NULL, id, NULL);
  if (params && context && c->EVP_PKEY_fromdata_init(context) == 1 &&
      c->EVP_PKEY_fromdata(context, &pkey, private ? 0x87 : 0x86, params) != 1) {
    pkey = NULL;
  }
  c->EVP_PKEY_CTX_free(context);
  c->OSSL_PARAM_free(params);
  c->OSSL_PARAM_BLD_free(build);
  return pkey;
}

static void check_key(ZxRuntime *r, const CryptoLibrary *c, const CryptoKey *key) {
  void *context = key->pkey ? c->EVP_PKEY_CTX_new(key->pkey, NULL) : NULL;
  int valid = context && c->EVP_PKEY_public_check(context) == 1 &&
              (key->type != KEY_PRIVATE || c->EVP_PKEY_pairwise_check(context) == 1);
  c->EVP_PKEY_CTX_free(context);
  if (!valid) {
    dom_exception(r, "DataError", "Invalid key data");
  }
}

/* PARTS hold N numbers named NAMES. The OpenSSL objects that they become are freed. */
static void *key_from_numbers(const CryptoLibrary *c, const char *id, const char *group,
                              ZxValue point, const ZxValue *parts,
                              const char *const *names, int n, int private) {
  void *build = c->OSSL_PARAM_BLD_new(), *numbers[8] = {0};
  size_t size;
  const unsigned char *bytes;
  if (!build) {
    return NULL;
  }
  int ok = !group || c->OSSL_PARAM_BLD_push_utf8_string(build, "group", group, 0) == 1;
  if (point.type == ZX_USERDATA) {
    bytes = bytes_of(point, &size);
    ok &= c->OSSL_PARAM_BLD_push_octet_string(build, "pub", bytes, size) == 1;
  }
  for (int i = 0; i < n; i++) {
    bytes = bytes_of(parts[i], &size);
    numbers[i] = c->BN_bin2bn(bytes, (int)size, NULL);
    ok &= numbers[i] && c->OSSL_PARAM_BLD_push_BN(build, names[i], numbers[i]) == 1;
  }
  void *pkey = NULL;
  if (ok) {
    pkey = key_from_parameters(c, id, build, private);
  } else {
    c->OSSL_PARAM_BLD_free(build);
  }
  for (int i = 0; i < n; i++) {
    c->BN_clear_free(numbers[i]);
  }
  return pkey;
}

static const char *const rsa_numbers[] = {"n",
                                          "e",
                                          "d",
                                          "rsa-factor1",
                                          "rsa-factor2",
                                          "rsa-exponent1",
                                          "rsa-exponent2",
                                          "rsa-coefficient1"};
static const int rsa_members[] = {JWK_N, JWK_E,  JWK_D,  JWK_P,
                                  JWK_Q, JWK_DP, JWK_DQ, JWK_QI};

/* The curve point of X and Y as one text of bytes. */
static ZxValue curve_point(ZxRuntime *r, int curve, ZxValue x, ZxValue y) {
  size_t nx, ny, size = (size_t)crypto_curves[curve].size;
  const unsigned char *px = bytes_of(x, &nx), *py = bytes_of(y, &ny);
  if (nx != size || ny != size) {
    dom_exception(r, "DataError", "Invalid key data");
  }
  unsigned char point[1 + 2 * 66] = {4};
  memcpy(point + 1, px, size);
  memcpy(point + 1 + size, py, size);
  return crypto_bytes(r, point, 1 + 2 * size);
}

static ZxValue import_web_key(ZxRuntime *r, const CryptoLibrary *c, CryptoParams *p,
                              ZxValue *jwk, int extractable, unsigned uses) {
  int id = p->id, secret = crypto_aes(id) || id == CRYPTO_HMAC;
  int private = !secret && jwk[JWK_D].type != ZX_VOID;
  int type = secret ? KEY_SECRET : private ? KEY_PRIVATE : KEY_PUBLIC;
  if (!secret && uses & ~crypto_key_uses(id, type)) {
    check_key_uses(r, id, type, uses);
  }
  const char *kty = secret           ? "oct"
                    : crypto_rsa(id) ? "RSA"
                    : crypto_ec(id)  ? "EC"
                                     : "OKP";
  if (!jwk_is(r, jwk[JWK_KTY], kty)) {
    dom_exception(r, "DataError", "Invalid JWK \"kty\" Parameter");
  }
  CryptoKey *key;
  ZxValue live[10] = {crypto_key_data(r, c, id, type, &key)};
  for (int i = 1; i < 10; i++) {
    live[i] = zx_void();
  }
  ZxRoots roots = {r->roots, live, 10};
  r->roots = &roots;
  key->hash = p->hash;
  key->curve = p->curve;
  size_t size;
  if (secret) {
    live[1] = jwk_bytes(r, jwk[JWK_K]);
    const unsigned char *bytes = bytes_of(live[1], &size);
    crypto_key_bytes(key, bytes, size);
    if (crypto_aes(id) && size != 16 && size != 24 && size != 32) {
      dom_exception(r, "DataError", "Invalid key length");
    }
  } else if (crypto_rsa(id)) {
    if (jwk[JWK_OTH].type != ZX_VOID) {
      dom_exception(r, "NotSupportedError",
                    "Keys with more than two primes are not "
                    "supported");
    }
    int n = private ? 8 : 2;
    for (int i = 0; i < n; i++) {
      live[i + 1] = jwk_bytes(r, jwk[rsa_members[i]]);
    }
    key->pkey =
        key_from_numbers(c, "RSA", NULL, zx_void(), live + 1, rsa_numbers, n, private);
  } else if (crypto_ec(id)) {
    if (!jwk_is(r, jwk[JWK_CRV], crypto_curves[p->curve].name)) {
      dom_exception(r, "DataError",
                    "JWK \"crv\" does not match the requested algorithm");
    }
    live[1] = jwk_bytes(r, jwk[JWK_X]);
    live[2] = jwk_bytes(r, jwk[JWK_Y]);
    live[3] = curve_point(r, p->curve, live[1], live[2]);
    if (private) {
      live[4] = jwk_bytes(r, jwk[JWK_D]);
      bytes_of(live[4], &size);
      if (size != (size_t)crypto_curves[p->curve].size) {
        dom_exception(r, "DataError", "Invalid key data");
      }
    }
    const char *const names[] = {"priv"};
    key->pkey = key_from_numbers(c, "EC", crypto_curves[p->curve].group, live[3],
                                 live + 4, names, private, private);
  } else {
    if (!jwk_is(r, jwk[JWK_CRV], crypto_names[id])) {
      dom_exception(r, "DataError",
                    "JWK \"crv\" does not match the requested algorithm");
    }
    live[1] = jwk_bytes(r, jwk[JWK_X]);
    size_t width;
    const unsigned char *x = bytes_of(live[1], &width);
    int code = id == CRYPTO_ED25519 ? 1087 : 1034;
    if (private) {
      live[2] = jwk_bytes(r, jwk[JWK_D]);
      const unsigned char *d = bytes_of(live[2], &size);
      key->pkey = c->EVP_PKEY_new_raw_private_key(code, NULL, d, size);
      unsigned char own[32];
      size_t length = sizeof own;
      if (!key->pkey || c->EVP_PKEY_get_raw_public_key(key->pkey, own, &length) != 1 ||
          width != length || memcmp(own, x, length)) {
        dom_exception(r, "DataError", "Invalid key data");
      }
    } else {
      key->pkey = c->EVP_PKEY_new_raw_public_key(code, NULL, x, width);
    }
  }
  if (!secret && (!crypto_okp(id) || !key->pkey)) {
    check_key(r, c, key);
  }
  check_web_key(r, key, jwk, extractable, uses);
  r->roots = roots.parent;
  return live[0];
}

/* Whether PKEY is a key of the algorithm and curve that P asks for. */
static int key_matches(const CryptoLibrary *c, const CryptoParams *p,
                       const void *pkey) {
  if (!crypto_ec(p->id)) {
    return c->EVP_PKEY_is_a(pkey, crypto_rsa(p->id)         ? "RSA"
                                  : p->id == CRYPTO_ED25519 ? "ED25519"
                                                            : "X25519");
  }
  char group[64];
  size_t length;
  return c->EVP_PKEY_is_a(pkey, "EC") &&
         c->EVP_PKEY_get_utf8_string_param(pkey, "group", group, sizeof group,
                                           &length) == 1 &&
         !strcmp(group, crypto_curves[p->curve].group);
}

/* FORMAT is "raw", "spki" or "pkcs8". */
static ZxValue import_key_bytes(ZxRuntime *r, const CryptoLibrary *c, CryptoParams *p,
                                const char *format, ZxValue data, unsigned uses) {
  size_t size;
  const unsigned char *bytes = bytes_of(data, &size), *at = bytes;
  int id = p->id, raw = !strcmp(format, "raw");
  int secret = crypto_aes(id) || (id >= CRYPTO_HMAC && id <= CRYPTO_HKDF);
  if (secret ? !raw : raw && crypto_rsa(id)) {
    dom_exception(r, "NotSupportedError",
                  "Unable to import a key of this algorithm in "
                  "this format");
  }
  int type = secret ? KEY_SECRET : !strcmp(format, "pkcs8") ? KEY_PRIVATE : KEY_PUBLIC;
  if (uses & ~crypto_key_uses(id, type)) {
    check_key_uses(r, id, type, uses);
  }
  CryptoKey *key;
  ZxValue result = crypto_key_data(r, c, id, type, &key);
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  key->hash = p->hash;
  key->curve = p->curve;
  if (secret) {
    if (crypto_aes(id) ? size != 16 && size != 24 && size != 32
                       : id == CRYPTO_HMAC && !size) {
      dom_exception(r, "DataError", "Invalid key length");
    }
    crypto_key_bytes(key, bytes, size);
    r->roots = roots.parent;
    return result;
  }
  if (type == KEY_PRIVATE) {
    void *info = c->d2i_PKCS8_PRIV_KEY_INFO(NULL, &at, (long)size);
    key->pkey = info && at == bytes + size ? c->EVP_PKCS82PKEY(info) : NULL;
    c->PKCS8_PRIV_KEY_INFO_free(info);
  } else if (!raw) {
    key->pkey = c->d2i_PUBKEY(NULL, &at, (long)size);
    if (at != bytes + size) {
      dom_exception(r, "DataError", "Invalid key data");
    }
  } else if (crypto_ec(id)) {
    key->pkey = key_from_numbers(c, "EC", crypto_curves[p->curve].group, data, NULL,
                                 NULL, 0, 0);
  } else {
    key->pkey = c->EVP_PKEY_new_raw_public_key(id == CRYPTO_ED25519 ? 1087 : 1034, NULL,
                                               bytes, size);
  }
  if (!key->pkey || !key_matches(c, p, key->pkey)) {
    dom_exception(r, "DataError", "Invalid key data");
  }
  if (!crypto_okp(id)) {
    check_key(r, c, key);
  }
  r->roots = roots.parent;
  return result;
}

/* A length that HMAC keys are imported with drops at most seven bits. */
static void trim_key(ZxRuntime *r, CryptoKey *key, double length) {
  if (key->algorithm != CRYPTO_HMAC || length < 0) {
    return;
  }
  double bits = (double)key->size * 8;
  if (length > bits || length <= bits - 8) {
    dom_exception(r, "DataError", "Invalid key length");
  }
  if (length < bits) {
    dom_exception(r, "NotSupportedError", "The length of a key must be in whole bytes");
  }
}

static ZxValue import_key(ZxRuntime *r, const CryptoLibrary *c, CryptoParams *p,
                          const char *format, ZxValue data, int extractable,
                          unsigned uses) {
  int web = !strcmp(format, "jwk");
  if ((p->id == CRYPTO_PBKDF2 || p->id == CRYPTO_HKDF) && extractable) {
    throw_dom_exception(r, "SyntaxError", "This key cannot be extractable");
  }
  if (web && (p->id == CRYPTO_PBKDF2 || p->id == CRYPTO_HKDF)) {
    dom_exception(r, "NotSupportedError",
                  "Unable to import a key of this algorithm in "
                  "this format");
  }
  ZxValue made = web ? import_web_key(r, c, p, data.heap->items, extractable, uses)
                     : import_key_bytes(r, c, p, format, data, uses);
  ZxRoots roots = {r->roots, &made, 1};
  r->roots = &roots;
  CryptoKey *key = zx_userdata_data(made, &crypto_key_class);
  trim_key(r, key, p->length);
  check_key_uses(r, p->id, key->type, uses);
  ZxValue result =
      crypto_key_object(r, made, extractable || key->type == KEY_PUBLIC, uses);
  r->roots = roots.parent;
  return result;
}

static void put_number(ZxRuntime *r, const CryptoKey *key, ZxValue jwk,
                       const char *member, const char *name, int size) {
  const CryptoLibrary *c = key->library;
  void *number = NULL;
  unsigned char bytes[2048];
  if (c->EVP_PKEY_get_bn_param(key->pkey, name, &number) != 1) {
    crypto_failed(r);
  }
  int length = size ? size : (c->BN_num_bits(number) + 7) / 8;
  int ok = length <= (int)sizeof bytes && c->BN_bn2binpad(number, bytes, length) >= 0;
  c->BN_clear_free(number);
  if (!ok) {
    crypto_failed(r);
  }
  put(r, jwk, member, base64url_text(r, bytes, (size_t)length));
  c->OPENSSL_cleanse(bytes, sizeof bytes);
}

static ZxValue export_web_key(ZxRuntime *r, const CryptoKey *key, ZxValue *state) {
  const CryptoLibrary *c = key->library;
  ZxValue jwk = zx_object(r, NULL, NULL, 0);
  ZxRoots roots = {r->roots, &jwk, 1};
  r->roots = &roots;
  put(r, jwk, "key_ops",
      zx_array(r, state[CK_USAGES].heap->items, state[CK_USAGES].heap->length));
  put(r, jwk, "ext", state[CK_EXTRACTABLE]);
  if (key->algorithm != CRYPTO_ECDH && !crypto_okp(key->algorithm)) {
    char name[24];
    jwk_algorithm(key, name);
    put(r, jwk, "alg", zx_utf8(r, name));
  }
  int private = key->type == KEY_PRIVATE;
  if (key->type == KEY_SECRET) {
    put(r, jwk, "kty", zx_utf8(r, "oct"));
    put(r, jwk, "k", base64url_text(r, key->bytes, key->size));
  } else if (crypto_rsa(key->algorithm)) {
    put(r, jwk, "kty", zx_utf8(r, "RSA"));
    for (int i = 0; i < (private ? 8 : 2); i++) {
      put_number(r, key, jwk, jwk_names[rsa_members[i]], rsa_numbers[i], 0);
    }
  } else if (crypto_ec(key->algorithm)) {
    int size = crypto_curves[key->curve].size;
    put(r, jwk, "kty", zx_utf8(r, "EC"));
    put_number(r, key, jwk, "x", "qx", size);
    put_number(r, key, jwk, "y", "qy", size);
    put(r, jwk, "crv", zx_utf8(r, crypto_curves[key->curve].name));
    if (private) {
      put_number(r, key, jwk, "d", "priv", size);
    }
  } else {
    unsigned char bytes[32];
    size_t size = sizeof bytes;
    put(r, jwk, "crv", zx_utf8(r, crypto_names[key->algorithm]));
    if (c->EVP_PKEY_get_raw_public_key(key->pkey, bytes, &size) != 1) {
      crypto_failed(r);
    }
    put(r, jwk, "x", base64url_text(r, bytes, size));
    if (private) {
      if (c->EVP_PKEY_get_raw_private_key(key->pkey, bytes, &size) != 1) {
        crypto_failed(r);
      }
      put(r, jwk, "d", base64url_text(r, bytes, size));
      c->OPENSSL_cleanse(bytes, sizeof bytes);
    }
    put(r, jwk, "kty", zx_utf8(r, "OKP"));
  }
  r->roots = roots.parent;
  return jwk;
}

/* The bytes of a key as a Uint8Array. */
static ZxValue export_key_bytes(ZxRuntime *r, const CryptoKey *key,
                                const char *format) {
  const CryptoLibrary *c = key->library;
  int raw = !strcmp(format, "raw"), pkcs8 = !strcmp(format, "pkcs8");
  if (key->type == KEY_SECRET ? !raw : raw && crypto_rsa(key->algorithm)) {
    dom_exception(r, "NotSupportedError",
                  "Unable to export a key of this algorithm in "
                  "this format");
  }
  if (key->type == KEY_SECRET) {
    return crypto_bytes(r, key->bytes, key->size);
  }
  if (key->type != (pkcs8 ? KEY_PRIVATE : KEY_PUBLIC)) {
    dom_exception(r, "InvalidAccessError",
                  "Unable to export this type of key in this "
                  "format");
  }
  if (raw) {
    unsigned char bytes[1 + 2 * 66];
    size_t size = sizeof bytes;
    if ((crypto_ec(key->algorithm)
             ? c->EVP_PKEY_get_octet_string_param(key->pkey, "pub", bytes, sizeof bytes,
                                                  &size)
             : c->EVP_PKEY_get_raw_public_key(key->pkey, bytes, &size)) != 1) {
      crypto_failed(r);
    }
    return crypto_bytes(r, bytes, size);
  }
  void *info = pkcs8 ? c->EVP_PKEY2PKCS8(key->pkey) : NULL;
  int size = !pkcs8 ? c->i2d_PUBKEY(key->pkey, NULL)
             : info ? c->i2d_PKCS8_PRIV_KEY_INFO(info, NULL)
                    : 0;
  if (size <= 0) {
    c->PKCS8_PRIV_KEY_INFO_free(info);
    crypto_failed(r);
  }
  size_t length;
  ZxValue result = crypto_bytes(r, NULL, (size_t)size);
  unsigned char *out = bytes_of(result, &length);
  if (pkcs8) {
    c->i2d_PKCS8_PRIV_KEY_INFO(info, &out);
    c->PKCS8_PRIV_KEY_INFO_free(info);
  } else {
    c->i2d_PUBKEY(key->pkey, &out);
  }
  return result;
}
