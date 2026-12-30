/* crypto, crypto.subtle and the keys they make. The work happens during the call and
 * its promise settles at once, so a page waits for the slow ones: making an RSA key and
 * PBKDF2 with many iterations. */
#include "dom_crypto_keys.h"

/* crypto.getRandomValues(view) and crypto.randomUUID() */
static ZxValue random_values(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  static const char *const type = "Crypto", *const method = "getRandomValues";
  (void)fn;
  need_arguments(r, type, method, count, 1);
  int kind = 0;
  size_t length = 0;
  void *bytes = (void *)zx_numeric_elements(args[0], &kind, &length);
  if (!bytes && !kind) {
    failed(r, "TypeError", type, method,
           "parameter 1 is not of type 'ArrayBufferView'.");
  }
  if (kind == ZX_TA_F16 || kind == ZX_TA_F32 || kind == ZX_TA_F64) {
    char why[128];
    snprintf(why, sizeof why,
             "The provided ArrayBufferView is of type '%s', which is not an integer "
             "array type.",
             kind == ZX_TA_F16   ? "Float16"
             : kind == ZX_TA_F32 ? "Float32"
                                 : "Float64");
    failed(r, "TypeMismatchError", type, method, why);
  }
  length *= zx_typed_bytes(kind);
  if (length > 65536) {
    char why[128];
    snprintf(why, sizeof why,
             "The ArrayBufferView's byte length (%zu) exceeds the number of bytes of "
             "entropy available via this API (65536).",
             length);
    failed(r, "QuotaExceededError", type, method, why);
  }
  random_bytes(bytes, length);
  return args[0];
}

static ZxValue random_uuid(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  char id[37];
  random_id(id);
  return zx_utf8(r, id);
}

static double crypto_number(ZxRuntime *r, ZxValue object, const char *name, double most,
                            int needed) {
  ZxValue value = field(r, object, name);
  if (value.type == ZX_VOID) {
    if (needed) {
      dom_exception(r, "TypeError", "A required member of the algorithm is undefined");
    }
    return -1;
  }
  double number = trunc(webidl_number(r, value).number);
  if (!(number >= 0 && number <= most)) {
    dom_exception(r, "TypeError", "A member of the algorithm is outside its range");
  }
  return number;
}

static ZxValue crypto_member(ZxRuntime *r, ZxValue object, const char *name,
                             int needed) {
  ZxValue value = field(r, object, name);
  if (value.type == ZX_VOID && !needed) {
    return value;
  }
  return crypto_source(r, value);
}

/* The index in crypto_names of what INPUT names, a text or an object with a name. */
static int crypto_algorithm(ZxRuntime *r, ZxValue input) {
  ZxValue name = webidl_object(input) ? field(r, input, "name") : input;
  if (webidl_object(input) && name.type == ZX_VOID) {
    dom_exception(r, "TypeError", "Algorithm: name: Missing or not a string");
  }
  char *text = zx_to_utf8(r, zx_text(r, name));
  int id = 0;
  while (id < CRYPTO_ALGORITHMS && strcasecmp(text, crypto_names[id])) {
    id++;
  }
  free(text);
  return id;
}

static _Noreturn void crypto_unsupported(ZxRuntime *r) {
  dom_exception(r, "NotSupportedError", "Unrecognized algorithm name");
}

static int crypto_hash(ZxRuntime *r, ZxValue input) {
  ZxValue value = field(r, input, "hash");
  if (value.type == ZX_VOID) {
    dom_exception(r, "TypeError", "HashAlgorithm: Missing or not an object");
  }
  int hash = crypto_algorithm(r, value);
  if (hash < CRYPTO_SHA1 || hash == CRYPTO_ALGORITHMS) {
    crypto_unsupported(r);
  }
  return hash;
}

static int crypto_curve(ZxRuntime *r, ZxValue input) {
  ZxValue value = field(r, input, "namedCurve");
  if (value.type == ZX_VOID) {
    dom_exception(r, "TypeError", "EcKeyParams: namedCurve: Missing or not a string");
  }
  value = zx_text(r, value);
  for (int i = 0; i < 3; i++) {
    if (zx_same_value(value, zx_utf8(r, crypto_curves[i].name))) {
      return i;
    }
  }
  dom_exception(r, "NotSupportedError", "Unrecognized namedCurve");
}

enum {
  OP_ENCRYPT,
  OP_DECRYPT,
  OP_SIGN,
  OP_VERIFY,
  OP_DIGEST,
  OP_GENERATE,
  OP_DERIVE,
  OP_IMPORT,
  OP_WRAP,
  OP_UNWRAP,
  OP_LENGTH
};

static int crypto_allows(int op, int id) {
  switch (op) {
  case OP_ENCRYPT:
  case OP_DECRYPT:
    return id <= CRYPTO_CTR || id == CRYPTO_OAEP;
  case OP_SIGN:
  case OP_VERIFY:
    return id == CRYPTO_HMAC || id == CRYPTO_PSS || id == CRYPTO_PKCS1 ||
           id == CRYPTO_ECDSA || id == CRYPTO_ED25519;
  case OP_DIGEST:
    return id >= CRYPTO_SHA1;
  case OP_GENERATE:
    return id < CRYPTO_SHA1 && id != CRYPTO_PBKDF2 && id != CRYPTO_HKDF;
  case OP_DERIVE:
    return id == CRYPTO_PBKDF2 || id == CRYPTO_HKDF || id == CRYPTO_ECDH ||
           id == CRYPTO_X25519;
  case OP_LENGTH:
    return id <= CRYPTO_HKDF;
  case OP_WRAP:
  case OP_UNWRAP:
    return id <= CRYPTO_KW || id == CRYPTO_OAEP;
  default:
    return id < CRYPTO_SHA1;
  }
}

/* Reads the members that operation OP needs of INPUT. The values in P stay rooted until
 * the caller sets r->roots back to P->roots.parent. */
static void crypto_read(ZxRuntime *r, CryptoParams *p, int op, ZxValue input) {
  *p = (CryptoParams){.id = crypto_algorithm(r, input),
                      .length = -1,
                      .tag = -1,
                      .iterations = -1,
                      .salt_length = -1,
                      .modulus = -1};
  for (int i = 0; i < CP_COUNT; i++) {
    p->values[i] = zx_void();
  }
  p->roots = (ZxRoots){r->roots, p->values, CP_COUNT};
  r->roots = &p->roots;
  int id = p->id;
  if (id == CRYPTO_ALGORITHMS || !crypto_allows(op, id)) {
    crypto_unsupported(r);
  }
  const double most = UINT32_MAX;
  if (op == OP_IMPORT || op == OP_GENERATE || op == OP_LENGTH) {
    if (id == CRYPTO_HMAC || crypto_rsa(id)) {
      p->hash = crypto_hash(r, input);
    }
    if (id == CRYPTO_HMAC) {
      p->length = crypto_number(r, input, "length", most, 0);
    } else if (crypto_aes(id) && op != OP_IMPORT) {
      p->length = crypto_number(r, input, "length", UINT16_MAX, 1);
    } else if (crypto_rsa(id) && op == OP_GENERATE) {
      p->modulus = crypto_number(r, input, "modulusLength", most, 1);
      ZxValue exponent = field(r, input, "publicExponent");
      int kind = 0;
      size_t size;
      if (!zx_numeric_elements(exponent, &kind, &size) || kind != ZX_TA_U8) {
        dom_exception(r, "TypeError",
                      "RsaKeyGenParams: publicExponent: Missing or not a "
                      "Uint8Array");
      }
      p->values[CP_EXPONENT] = crypto_source(r, exponent);
    } else if (crypto_ec(id)) {
      p->curve = crypto_curve(r, input);
    }
    return;
  }
  switch (id) {
  case CRYPTO_GCM:
    p->values[CP_AD] = crypto_member(r, input, "additionalData", 0);
    p->values[CP_IV] = crypto_member(r, input, "iv", 1);
    p->tag = crypto_number(r, input, "tagLength", 255, 0);
    break;
  case CRYPTO_CBC:
    p->values[CP_IV] = crypto_member(r, input, "iv", 1);
    break;
  case CRYPTO_CTR:
    p->values[CP_IV] = crypto_member(r, input, "counter", 1);
    p->length = crypto_number(r, input, "length", 255, 1);
    break;
  case CRYPTO_OAEP:
    p->values[CP_LABEL] = crypto_member(r, input, "label", 0);
    break;
  case CRYPTO_PSS:
    p->salt_length = crypto_number(r, input, "saltLength", most, 1);
    break;
  case CRYPTO_ECDSA:
    p->hash = crypto_hash(r, input);
    break;
  case CRYPTO_PBKDF2:
    p->hash = crypto_hash(r, input);
    p->iterations = crypto_number(r, input, "iterations", most, 1);
    p->values[CP_SALT] = crypto_member(r, input, "salt", 1);
    break;
  case CRYPTO_HKDF:
    p->hash = crypto_hash(r, input);
    p->values[CP_INFO] = crypto_member(r, input, "info", 1);
    p->values[CP_SALT] = crypto_member(r, input, "salt", 1);
    break;
  case CRYPTO_ECDH:
  case CRYPTO_X25519:
    p->values[CP_PUBLIC] = field(r, input, "public");
    webidl_state(r, p->values[CP_PUBLIC], HOST_CRYPTO_KEY_KEY);
    break;
  }
}

static const void *aes_cipher(const CryptoLibrary *c, const CryptoKey *key) {
  static const char *const modes[] = {"aes-%d-gcm", "aes-%d-cbc", "aes-%d-ctr",
                                      "id-aes%d-wrap"};
  char name[24];
  snprintf(name, sizeof name, modes[key->algorithm], (int)key->size * 8);
  return c->EVP_get_cipherbyname(name);
}

/* One pass of a cipher from IN to OUT, which has room for two more blocks. Returns the
 * size of the result, or -1. AD and TAG are for GCM only. */
static int aes_pass(const CryptoKey *key, const unsigned char *iv, size_t iv_size,
                    ZxValue ad, unsigned char *tag, int tag_size,
                    const unsigned char *in, size_t size, unsigned char *out,
                    int encrypt) {
  enum { SET_IV_LENGTH = 9, GET_TAG = 16, SET_TAG = 17, ALLOW_WRAP = 1 };

  const CryptoLibrary *c = key->library;
  void *context = c->EVP_CIPHER_CTX_new();
  int ok = context != NULL, part = 0, last = 0, gcm = key->algorithm == CRYPTO_GCM;
  if (ok && key->algorithm == CRYPTO_KW) {
    c->EVP_CIPHER_CTX_set_flags(context, ALLOW_WRAP);
  }
  ok = ok && c->EVP_CipherInit_ex(context, aes_cipher(c, key), NULL, NULL, NULL,
                                  encrypt) == 1;
  if (ok && gcm) {
    ok = c->EVP_CIPHER_CTX_ctrl(context, SET_IV_LENGTH, (int)iv_size, NULL) == 1 &&
         (encrypt || c->EVP_CIPHER_CTX_ctrl(context, SET_TAG, tag_size, tag) == 1);
  }
  ok = ok && c->EVP_CipherInit_ex(context, NULL, NULL, key->bytes, iv, encrypt) == 1;
  if (ok && ad.type == ZX_USERDATA) {
    size_t length;
    const unsigned char *bytes = bytes_of(ad, &length);
    ok = !length || c->EVP_CipherUpdate(context, NULL, &part, bytes, (int)length) == 1;
    part = 0;
  }
  ok = ok && (!size || c->EVP_CipherUpdate(context, out, &part, in, (int)size) == 1) &&
       c->EVP_CipherFinal_ex(context, out + part, &last) == 1;
  if (ok && gcm && encrypt) {
    ok = c->EVP_CIPHER_CTX_ctrl(context, GET_TAG, tag_size, tag) == 1;
  }
  c->EVP_CIPHER_CTX_free(context);
  return ok ? part + last : -1;
}

/* Only the last BITS bits of the counter count, and they start again at zero. */
static int aes_counter(const CryptoKey *key, const unsigned char *counter, int bits,
                       const unsigned char *in, size_t size, unsigned char *out) {
  uint64_t blocks = (size + 15) / 16, low = 0, left = UINT64_MAX;
  for (int i = 8; i < 16; i++) {
    low = low << 8 | counter[i];
  }
  if (bits < 64) {
    if (blocks > (uint64_t)1 << bits) {
      return -1;
    }
    left = ((uint64_t)1 << bits) - (low & (((uint64_t)1 << bits) - 1));
  } else if (low) {
    int full = 1;
    for (int bit = 64; bit < bits; bit++) {
      full &= counter[15 - bit / 8] >> (bit % 8) & 1;
    }
    left = full ? 0 - low : left;
  }
  size_t first = blocks > left ? (size_t)left * 16 : size;
  int done = aes_pass(key, counter, 16, zx_void(), NULL, 0, in, first, out, 1);
  if (done < 0 || first == size) {
    return done;
  }
  unsigned char again[16];
  memcpy(again, counter, 16);
  for (int bit = 0; bit < bits; bit++) {
    again[15 - bit / 8] &= (unsigned char)~(1u << bit % 8);
  }
  int rest = aes_pass(key, again, 16, zx_void(), NULL, 0, in + first, size - first,
                      out + first, 1);
  return rest < 0 ? -1 : done + rest;
}

static ZxValue oaep(ZxRuntime *r, const CryptoKey *key, const CryptoParams *p,
                    const unsigned char *in, size_t size, int encrypt) {
  const CryptoLibrary *c = key->library;
  ZxValue result = crypto_bytes(r, NULL, (size_t)c->EVP_PKEY_get_size(key->pkey));
  size_t length;
  unsigned char *out = bytes_of(result, &length);
  const void *md = crypto_digest(c, key->hash);
  void *context = c->EVP_PKEY_CTX_new(key->pkey, NULL);
  int ok =
      context &&
      (encrypt ? c->EVP_PKEY_encrypt_init : c->EVP_PKEY_decrypt_init)(context) == 1 &&
      c->EVP_PKEY_CTX_set_rsa_padding(context, 4) == 1 &&
      c->EVP_PKEY_CTX_set_rsa_oaep_md(context, md) == 1 &&
      c->EVP_PKEY_CTX_set_rsa_mgf1_md(context, md) == 1;
  if (ok && p->values[CP_LABEL].type == ZX_USERDATA) {
    size_t n;
    const unsigned char *bytes = bytes_of(p->values[CP_LABEL], &n);
    void *label = n ? c->CRYPTO_memdup(bytes, n, __FILE__, __LINE__) : NULL;
    ok = !n ||
         (label && c->EVP_PKEY_CTX_set0_rsa_oaep_label(context, label, (int)n) == 1);
    if (!ok) {
      c->CRYPTO_free(label, __FILE__, __LINE__);
    }
  }
  ok = ok && (encrypt ? c->EVP_PKEY_encrypt
                      : c->EVP_PKEY_decrypt)(context, out, &length, in, size) == 1;
  c->EVP_PKEY_CTX_free(context);
  if (!ok) {
    crypto_failed(r);
  }
  return length == (size_t)c->EVP_PKEY_get_size(key->pkey)
             ? result
             : crypto_bytes(r, out, length);
}

/* Encrypts or decrypts DATA, a Uint8Array, and returns another one. */
static ZxValue crypto_cipher(ZxRuntime *r, const CryptoKey *key, const CryptoParams *p,
                             ZxValue data, int encrypt) {
  size_t size, iv_size = 0;
  const unsigned char *in = bytes_of(data, &size), *iv = NULL;
  if (key->algorithm == CRYPTO_OAEP) {
    if (key->type != (encrypt ? KEY_PUBLIC : KEY_PRIVATE)) {
      dom_exception(r, "InvalidAccessError",
                    "The key has the wrong type for this "
                    "operation");
    }
    return oaep(r, key, p, in, size, encrypt);
  }
  if (key->algorithm != CRYPTO_KW) {
    iv = bytes_of(p->values[CP_IV], &iv_size);
  }
  int tag = p->tag < 0 ? 128 : (int)p->tag;
  if (key->algorithm == CRYPTO_GCM
          ? !iv_size || (tag != 32 && tag != 64 && (tag < 96 || tag > 128 || tag % 8))
      : key->algorithm == CRYPTO_KW ? size % 8 || size < (encrypt ? 16 : 24)
                                    : iv_size != 16) {
    crypto_failed(r);
  }
  tag = key->algorithm == CRYPTO_GCM ? tag / 8 : 0;
  if (!encrypt && size < (size_t)tag) {
    crypto_failed(r);
  }
  ZxValue result = crypto_bytes(r, NULL, size + 48);
  size_t room;
  unsigned char *out = bytes_of(result, &room);
  int length;
  if (key->algorithm == CRYPTO_CTR) {
    if (!(p->length >= 1 && p->length <= 128)) {
      crypto_failed(r);
    }
    length = aes_counter(key, iv, (int)p->length, in, size, out);
  } else {
    if (!encrypt) {
      size -= (size_t)tag;
    }
    unsigned char mark[16];
    if (!encrypt && tag) {
      memcpy(mark, in + size, (size_t)tag);
    }
    length =
        aes_pass(key, iv, iv_size, p->values[CP_AD], mark, tag, in, size, out, encrypt);
    if (length >= 0 && encrypt && tag) {
      memcpy(out + length, mark, (size_t)tag);
      length += tag;
    }
  }
  if (length < 0) {
    crypto_failed(r);
  }
  return crypto_bytes(r, out, (size_t)length);
}

/* Web Crypto writes an ECDSA signature as two numbers, OpenSSL as a DER sequence. */
static size_t ecdsa_numbers(const CryptoLibrary *c, const unsigned char *der,
                            size_t size, unsigned char *out, int width) {
  void *signature = c->d2i_ECDSA_SIG(NULL, &der, (long)size);
  const void *a = NULL, *b = NULL;
  if (!signature) {
    return 0;
  }
  c->ECDSA_SIG_get0(signature, &a, &b);
  int ok = c->BN_bn2binpad(a, out, width) == width &&
           c->BN_bn2binpad(b, out + width, width) == width;
  c->ECDSA_SIG_free(signature);
  return ok ? 2 * (size_t)width : 0;
}

static size_t ecdsa_sequence(const CryptoLibrary *c, const unsigned char *in, int width,
                             unsigned char out[160]) {
  void *signature = c->ECDSA_SIG_new(), *a = c->BN_bin2bn(in, width, NULL),
       *b = c->BN_bin2bn(in + width, width, NULL);
  if (!signature || !a || !b || c->ECDSA_SIG_set0(signature, a, b) != 1) {
    c->ECDSA_SIG_free(signature);
    c->BN_clear_free(a);
    c->BN_clear_free(b);
    return 0;
  }
  int size = c->i2d_ECDSA_SIG(signature, NULL);
  size = size > 0 && size <= 160 ? c->i2d_ECDSA_SIG(signature, &out) : 0;
  c->ECDSA_SIG_free(signature);
  return size > 0 ? (size_t)size : 0;
}

/* Signs DATA, or checks SIGNATURE when there is one. */
static ZxValue crypto_sign(ZxRuntime *r, const CryptoKey *key, const CryptoParams *p,
                           ZxValue data, ZxValue signature) {
  const CryptoLibrary *c = key->library;
  int verify = signature.type == ZX_USERDATA, id = key->algorithm;
  size_t size, given = 0;
  const unsigned char *in = bytes_of(data, &size), *mark = NULL;
  if (verify) {
    mark = bytes_of(signature, &given);
  }
  int hash = id == CRYPTO_ECDSA ? p->hash : key->hash;
  const void *md = hash ? crypto_digest(c, hash) : NULL;
  if (id == CRYPTO_HMAC) {
    unsigned char code[64];
    unsigned length = 0;
    if (!c->HMAC(md, key->bytes, (int)key->size, in, size, code, &length)) {
      crypto_failed(r);
    }
    return verify ? zx_boolean(given == length && !c->CRYPTO_memcmp(code, mark, length))
                  : crypto_buffer(r, crypto_bytes(r, code, length));
  }
  if (key->type != (verify ? KEY_PUBLIC : KEY_PRIVATE)) {
    dom_exception(r, "InvalidAccessError",
                  "The key has the wrong type for this "
                  "operation");
  }
  unsigned char sequence[160], *out = NULL;
  int width = id == CRYPTO_ECDSA ? crypto_curves[key->curve].size : 0;
  if (verify && width) {
    given = given == 2 * (size_t)width ? ecdsa_sequence(c, mark, width, sequence) : 0;
    if (!given) {
      return zx_boolean(0);
    }
    mark = sequence;
  }
  size_t length = (size_t)c->EVP_PKEY_get_size(key->pkey);
  ZxValue result = crypto_bytes(r, NULL, length);
  out = bytes_of(result, &length);
  void *context = c->EVP_MD_CTX_new(), *settings = NULL;
  int ok = context && (verify ? c->EVP_DigestVerifyInit : c->EVP_DigestSignInit)(
                          context, &settings, md, NULL, key->pkey) == 1;
  if (ok && id == CRYPTO_PSS) {
    ok = p->salt_length <= INT_MAX &&
         c->EVP_PKEY_CTX_set_rsa_padding(settings, 6) == 1 &&
         c->EVP_PKEY_CTX_set_rsa_pss_saltlen(settings, (int)p->salt_length) == 1;
  }
  int valid = 0;
  if (ok && verify) {
    valid = c->EVP_DigestVerify(context, mark, given, in, size) == 1;
  } else if (ok) {
    ok = c->EVP_DigestSign(context, out, &length, in, size) == 1;
  }
  c->EVP_MD_CTX_free(context);
  c->ERR_clear_error();
  if (ok && !verify && width) {
    memcpy(sequence, out, length < sizeof sequence ? length : 0);
    unsigned char numbers[2 * 66];
    length = length < sizeof sequence
                 ? ecdsa_numbers(c, sequence, length, numbers, width)
                 : 0;
    return length ? crypto_buffer(r, crypto_bytes(r, numbers, length))
                  : (crypto_failed(r), zx_void());
  }
  if (!ok) {
    crypto_failed(r);
  }
  return verify ? zx_boolean(valid) : crypto_buffer(r, crypto_bytes(r, out, length));
}

static int hkdf(const CryptoLibrary *c, const CryptoKey *key, const CryptoParams *p,
                unsigned char *out, size_t size) {
  const void *md = crypto_digest(c, p->hash);
  size_t salt_size, info_size, width = (size_t)crypto_digest_size(p->hash);
  const unsigned char *salt = bytes_of(p->values[CP_SALT], &salt_size),
                      *info = bytes_of(p->values[CP_INFO], &info_size);
  unsigned char secret[64], block[64], *text = malloc(width + info_size + 1);
  int ok = text && c->HMAC(md, salt_size ? salt : (const unsigned char *)"",
                           (int)salt_size, key->bytes, key->size, secret, NULL);
  for (size_t at = 0, n = 0; ok && at < size; at += width) {
    size_t before = n ? width : 0;
    memcpy(text, block, before);
    memcpy(text + before, info, info_size);
    text[before + info_size] = (unsigned char)++n;
    ok = c->HMAC(md, secret, (int)width, text, before + info_size + 1, block, NULL) !=
         NULL;
    memcpy(out + at, block, size - at < width ? size - at : width);
  }
  c->OPENSSL_cleanse(secret, sizeof secret);
  c->OPENSSL_cleanse(block, sizeof block);
  free(text);
  return ok;
}

/* The first BITS bits that KEY gives, or all of them when BITS is negative. */
static ZxValue crypto_derive(ZxRuntime *r, const CryptoKey *key, const CryptoParams *p,
                             double bits) {
  const CryptoLibrary *c = key->library;
  if (key->algorithm == CRYPTO_ECDH || key->algorithm == CRYPTO_X25519) {
    ZxValue *state =
        webidl_state(r, p->values[CP_PUBLIC], HOST_CRYPTO_KEY_KEY).heap->items;
    const CryptoKey *other = zx_userdata_data(state[CK_DATA], &crypto_key_class);
    if (key->type != KEY_PRIVATE || other->type != KEY_PUBLIC ||
        other->algorithm != key->algorithm || other->curve != key->curve) {
      dom_exception(r, "InvalidAccessError", "The keys do not belong together");
    }
    unsigned char secret[66];
    size_t size = sizeof secret;
    void *context = c->EVP_PKEY_CTX_new(key->pkey, NULL);
    int ok = context && c->EVP_PKEY_derive_init(context) == 1 &&
             c->EVP_PKEY_derive_set_peer(context, other->pkey) == 1 &&
             c->EVP_PKEY_derive(context, secret, &size) == 1;
    c->EVP_PKEY_CTX_free(context);
    if (!ok || bits > (double)size * 8) {
      crypto_failed(r);
    }
    if (bits >= 0) {
      size = ((size_t)bits + 7) / 8;
      if ((int)bits % 8) {
        secret[size - 1] &= (unsigned char)(0xff << (8 - (int)bits % 8));
      }
    }
    ZxValue result = crypto_bytes(r, secret, size);
    c->OPENSSL_cleanse(secret, sizeof secret);
    return result;
  }
  double most = key->algorithm == CRYPTO_HKDF ? 255.0 * 8 * crypto_digest_size(p->hash)
                                              : (double)INT_MAX;
  if (bits < 0 || fmod(bits, 8) != 0 || bits > most || p->iterations == 0 ||
      p->iterations > INT_MAX) {
    crypto_failed(r);
  }
  ZxValue result = crypto_bytes(r, NULL, (size_t)bits / 8);
  size_t size, salt_size;
  unsigned char *out = bytes_of(result, &size);
  const unsigned char *salt = bytes_of(p->values[CP_SALT], &salt_size);
  if (size &&
      !(key->algorithm == CRYPTO_HKDF
            ? hkdf(c, key, p, out, size)
            : c->PKCS5_PBKDF2_HMAC((const char *)key->bytes, (int)key->size, salt,
                                   (int)salt_size, (int)p->iterations,
                                   crypto_digest(c, p->hash), (int)size, out) == 1)) {
    crypto_failed(r);
  }
  return result;
}

/* How many bits a derived key of P has, or -1. */
static double derived_length(ZxRuntime *r, const CryptoParams *p) {
  if (crypto_aes(p->id) && p->length != 128 && p->length != 192 && p->length != 256) {
    crypto_failed(r);
  }
  if (p->id == CRYPTO_HMAC && p->length < 0) {
    return p->hash >= CRYPTO_SHA384 ? 1024 : 512;
  }
  if (p->id == CRYPTO_HMAC && !p->length) {
    dom_exception(r, "TypeError", "The length of a key cannot be zero");
  }
  return p->length;
}

static void *rsa_pair(const CryptoLibrary *c, const CryptoParams *p) {
  size_t size;
  const unsigned char *bytes = bytes_of(p->values[CP_EXPONENT], &size);
  void *e = c->BN_bin2bn(bytes, (int)size, NULL), *pkey = NULL,
       *context = c->EVP_PKEY_CTX_new_id(6, NULL);
  int ok = e && context && p->modulus <= 16384 &&
           c->EVP_PKEY_keygen_init(context) == 1 &&
           c->EVP_PKEY_CTX_set_rsa_keygen_bits(context, (int)p->modulus) == 1 &&
           c->EVP_PKEY_CTX_set1_rsa_keygen_pubexp(context, e) == 1 &&
           c->EVP_PKEY_keygen(context, &pkey) == 1;
  c->EVP_PKEY_CTX_free(context);
  c->BN_clear_free(e);
  return ok ? pkey : NULL;
}

static ZxValue generate_key(ZxRuntime *r, const CryptoLibrary *c, const CryptoParams *p,
                            int extractable, unsigned uses) {
  int id = p->id, secret = crypto_aes(id) || id == CRYPTO_HMAC;
  if (uses & ~(crypto_key_uses(id, KEY_SECRET) | crypto_key_uses(id, KEY_PRIVATE))) {
    check_key_uses(r, id, KEY_PRIVATE, uses);
  }
  CryptoKey *key, *other;
  ZxValue live[4] = {
      crypto_key_data(r, c, id, secret ? KEY_SECRET : KEY_PRIVATE, &key)};
  for (int i = 1; i < 4; i++) {
    live[i] = zx_void();
  }
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  key->hash = p->hash;
  key->curve = p->curve;
  if (secret) {
    double bits = p->length;
    if (id == CRYPTO_HMAC && !bits) {
      crypto_failed(r);
    }
    bits = derived_length(r, p);
    if (fmod(bits, 8) != 0 || bits > 1 << 30) {
      dom_exception(r, "NotSupportedError",
                    "The length of a key must be in whole bytes");
    }
    crypto_key_bytes(key, NULL, 0);
    unsigned char *bytes = realloc(key->bytes, (size_t)bits / 8);
    if (!bytes) {
      zx_error("out of memory");
    }
    key->bytes = bytes;
    key->size = (size_t)bits / 8;
    random_bytes(key->bytes, key->size);
    check_key_uses(r, id, KEY_SECRET, uses);
    live[1] = crypto_key_object(r, live[0], extractable, uses);
    r->roots = roots.parent;
    return live[1];
  }
  unsigned private = uses & crypto_key_uses(id, KEY_PRIVATE);
  check_key_uses(r, id, KEY_PRIVATE, private);
  if (crypto_rsa(id)) {
    key->pkey = rsa_pair(c, p);
  } else {
    key->pkey = crypto_ec(id) ? c->EVP_PKEY_Q_keygen(NULL, NULL, "EC",
                                                     crypto_curves[p->curve].name)
                              : c->EVP_PKEY_Q_keygen(NULL, NULL, crypto_names[id]);
  }
  if (!key->pkey) {
    crypto_failed(r);
  }
  live[1] = crypto_key_data(r, c, id, KEY_PUBLIC, &other);
  other->hash = p->hash;
  other->curve = p->curve;
  if (c->EVP_PKEY_up_ref(key->pkey) == 1) {
    other->pkey = key->pkey;
  }
  live[2] = crypto_key_object(r, live[1], 1, uses & crypto_key_uses(id, KEY_PUBLIC));
  live[3] = crypto_key_object(r, live[0], extractable, private);
  ZxValue pair = zx_object(r, NULL, NULL, 0);
  put(r, pair, "publicKey", live[2]);
  put(r, pair, "privateKey", live[3]);
  r->roots = roots.parent;
  return pair;
}

/* The state of ARGUMENT, a key made for the algorithm of P that may be used for USE. */
static ZxValue *usable_key(ZxRuntime *r, ZxValue argument, const CryptoParams *p,
                           unsigned use, CryptoKey **key) {
  ZxValue *state = webidl_state(r, argument, HOST_CRYPTO_KEY_KEY).heap->items;
  *key = zx_userdata_data(state[CK_DATA], &crypto_key_class);
  if (p && ((*key)->algorithm != p->id || !((unsigned)state[CK_USES].number & use))) {
    dom_exception(r, "InvalidAccessError",
                  (*key)->algorithm != p->id
                      ? "Key algorithm mismatch"
                      : "The requested operation is not valid for the provided key");
  }
  return state;
}

static void key_format(ZxRuntime *r, ZxValue value, char format[8]) {
  char *text = zx_to_utf8(r, zx_text(r, value));
  int known = strlen(text) < 8 && token_in("raw spki pkcs8 jwk", text);
  if (known) {
    strcpy(format, text);
  }
  free(text);
  if (!known) {
    dom_exception(r, "TypeError",
                  "The provided value is not a valid enum value of type "
                  "KeyFormat");
  }
}

/* The converted data of a key: the members of a JSON Web Key, or bytes. */
static ZxValue key_input(ZxRuntime *r, const char *format, ZxValue value) {
  if (strcmp(format, "jwk")) {
    return crypto_source(r, value);
  }
  ZxValue members = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &members, 1};
  r->roots = &roots;
  for (int i = 0; i < JWK_COUNT; i++) {
    push(r, members, zx_void());
  }
  read_web_key(r, value, members.heap->items);
  r->roots = roots.parent;
  return members;
}

static ZxValue key_output(ZxRuntime *r, ZxValue argument, const char *format) {
  CryptoKey *key;
  ZxValue *state = usable_key(r, argument, NULL, 0, &key);
  if (key->algorithm == CRYPTO_PBKDF2 || key->algorithm == CRYPTO_HKDF) {
    dom_exception(r, "NotSupportedError", "This key cannot be exported");
  }
  if (!zx_truth(state[CK_EXTRACTABLE])) {
    dom_exception(r, "InvalidAccessError", "key is not extractable");
  }
  return strcmp(format, "jwk") ? export_key_bytes(r, key, format)
                               : export_web_key(r, key, state);
}

static ZxValue subtle_wrap(ZxRuntime *r, const ZxValue *a, CryptoParams *p) {
  char format[8];
  key_format(r, a[0], format);
  crypto_read(r, p, OP_WRAP, a[3]);
  CryptoKey *key;
  usable_key(r, a[2], p, USE_WRAP, &key);
  ZxValue live = key_output(r, a[1], format);
  ZxRoots roots = {r->roots, &live, 1};
  r->roots = &roots;
  if (!strcmp(format, "jwk")) {
    ZiranJsonHostResult text = ziran_json_host_write(r, live);
    if (text.error) {
      dom_exception(r, "OperationError", text.error);
    }
    size_t size;
    char *bytes = zx_to_utf8_bytes(r, text.value, &size);
    live = crypto_bytes(r, bytes, size);
    free(bytes);
  }
  return crypto_buffer(r, crypto_cipher(r, key, p, live, 1));
}

static ZxValue subtle_unwrap(ZxRuntime *r, const CryptoLibrary *c, const ZxValue *a,
                             CryptoParams *p) {
  char format[8];
  key_format(r, a[0], format);
  ZxValue live[] = {crypto_source(r, a[1]), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  CryptoParams made;
  crypto_read(r, p, OP_UNWRAP, a[3]);
  crypto_read(r, &made, OP_IMPORT, a[4]);
  unsigned uses = crypto_uses(r, a[6]);
  CryptoKey *key;
  usable_key(r, a[2], p, USE_UNWRAP, &key);
  live[1] = crypto_cipher(r, key, p, live[0], 0);
  if (!strcmp(format, "jwk")) {
    size_t size;
    const unsigned char *bytes = bytes_of(live[1], &size);
    ZiranJsonHostResult parsed =
        ziran_json_host_read_binary64(r, zx_utf8_bytes(r, (const char *)bytes, size));
    if (parsed.error) {
      dom_exception(r, "DataError", "The wrapped key is not a JSON Web Key");
    }
    live[1] = parsed.value;
    live[1] = key_input(r, format, live[1]);
  }
  return import_key(r, c, &made, format, live[1], zx_truth(a[5]), uses);
}

static const struct {
  const char *name;
  int arity;
} subtle_methods[] = {{"encrypt", 3},   {"decrypt", 3},    {"sign", 3},
                      {"verify", 4},    {"digest", 2},     {"generateKey", 3},
                      {"deriveKey", 5}, {"deriveBits", 2}, {"importKey", 5},
                      {"exportKey", 2}, {"wrapKey", 4},    {"unwrapKey", 7}};

enum {
  SUBTLE_ENCRYPT,
  SUBTLE_DECRYPT,
  SUBTLE_SIGN,
  SUBTLE_VERIFY,
  SUBTLE_DIGEST,
  SUBTLE_GENERATE,
  SUBTLE_DERIVE_KEY,
  SUBTLE_DERIVE_BITS,
  SUBTLE_IMPORT,
  SUBTLE_EXPORT,
  SUBTLE_WRAP,
  SUBTLE_UNWRAP
};

/* The work of a method. What it throws rejects the promise. */
static ZxValue subtle_run(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  int method = (int)args[0].number;
  const ZxValue *a = args[1].heap->items;
  /* New keys belong to the window whose object makes them. */
  ZxValue prototype = webidl_state(r, a[0], HOST_SUBTLE_KEY);
  put(r, host_state(r).heap->items[HOST_CRYPTO_KEY_KEY], "prototype", prototype);
  need_arguments(r, "SubtleCrypto", subtle_methods[method].name,
                 args[1].heap->length - 1, (size_t)subtle_methods[method].arity);
  a++;
  const CryptoLibrary *c = crypto_library(r);
  CryptoParams p, target;
  CryptoKey *key;
  char format[8];
  ZxValue live[] = {zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue result = zx_void();
  switch (method) {
  case SUBTLE_ENCRYPT:
  case SUBTLE_DECRYPT:
    crypto_read(r, &p, method == SUBTLE_ENCRYPT ? OP_ENCRYPT : OP_DECRYPT, a[0]);
    webidl_state(r, a[1], HOST_CRYPTO_KEY_KEY);
    live[0] = crypto_source(r, a[2]);
    usable_key(r, a[1], &p, method == SUBTLE_ENCRYPT ? USE_ENCRYPT : USE_DECRYPT, &key);
    result =
        crypto_buffer(r, crypto_cipher(r, key, &p, live[0], method == SUBTLE_ENCRYPT));
    break;
  case SUBTLE_SIGN:
  case SUBTLE_VERIFY: {
    int verify = method == SUBTLE_VERIFY;
    crypto_read(r, &p, verify ? OP_VERIFY : OP_SIGN, a[0]);
    webidl_state(r, a[1], HOST_CRYPTO_KEY_KEY);
    if (verify) {
      live[1] = crypto_source(r, a[2]);
    }
    live[0] = crypto_source(r, a[verify ? 3 : 2]);
    usable_key(r, a[1], &p, verify ? USE_VERIFY : USE_SIGN, &key);
    result = crypto_sign(r, key, &p, live[0], live[1]);
    break;
  }
  case SUBTLE_DIGEST: {
    crypto_read(r, &p, OP_DIGEST, a[0]);
    live[0] = crypto_source(r, a[1]);
    size_t size;
    unsigned length = 0;
    unsigned char code[64];
    const unsigned char *bytes = bytes_of(live[0], &size);
    if (c->EVP_Digest(bytes, size, code, &length, crypto_digest(c, p.id), NULL) != 1) {
      crypto_failed(r);
    }
    result = crypto_buffer(r, crypto_bytes(r, code, length));
    break;
  }
  case SUBTLE_GENERATE:
    crypto_read(r, &p, OP_GENERATE, a[0]);
    result = generate_key(r, c, &p, zx_truth(a[1]), crypto_uses(r, a[2]));
    break;
  case SUBTLE_DERIVE_BITS: {
    crypto_read(r, &p, OP_DERIVE, a[0]);
    ZxValue bits = args[1].heap->length > 3 ? a[2] : zx_void();
    double length =
        bits.type == ZX_VOID || bits.type == ZX_NULL ? -1.0 : webidl_uint32(r, bits);
    usable_key(r, a[1], &p, USE_DERIVE_BITS, &key);
    result = crypto_buffer(r, crypto_derive(r, key, &p, length));
    break;
  }
  case SUBTLE_DERIVE_KEY: {
    crypto_read(r, &p, OP_DERIVE, a[0]);
    crypto_read(r, &target, OP_LENGTH, a[2]);
    unsigned uses = crypto_uses(r, a[4]);
    usable_key(r, a[1], &p, USE_DERIVE_KEY, &key);
    live[0] = crypto_derive(r, key, &p, derived_length(r, &target));
    result = import_key(r, c, &target, "raw", live[0], zx_truth(a[3]), uses);
    break;
  }
  case SUBTLE_IMPORT: {
    key_format(r, a[0], format);
    live[0] = key_input(r, format, a[1]);
    crypto_read(r, &p, OP_IMPORT, a[2]);
    unsigned uses = crypto_uses(r, a[4]);
    result = import_key(r, c, &p, format, live[0], zx_truth(a[3]), uses);
    break;
  }
  case SUBTLE_EXPORT:
    key_format(r, a[0], format);
    result = key_output(r, a[1], format);
    if (strcmp(format, "jwk")) {
      result = crypto_buffer(r, result);
    }
    break;
  case SUBTLE_WRAP:
    result = subtle_wrap(r, a, &p);
    break;
  case SUBTLE_UNWRAP:
    result = subtle_unwrap(r, c, a, &p);
    break;
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue subtle_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  ZxValue live[] = {zx_promise_new(r), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  int ok = zx_protected_call(r, zx_native_closure(r, subtle_run, NULL, 0), args, count,
                             &live[1]);
  ZxValue result = (ok ? zx_promise_resolve : zx_promise_reject)(r, live[0], live[1]);
  r->roots = roots.parent;
  return result;
}

static ZxValue key_member(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  return webidl_state(r, args[1].heap->items[0], HOST_CRYPTO_KEY_KEY)
      .heap->items[(int)args[0].number];
}

enum { CRYPTO_SUBTLE, CRYPTO_VALUES, CRYPTO_UUID };

static ZxValue crypto_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)count;
  ZxValue *a = args[1].heap->items;
  ZxValue subtle = webidl_state(r, a[0], HOST_CRYPTO_KEY);
  switch ((int)args[0].number) {
  case CRYPTO_SUBTLE:
    return subtle;
  case CRYPTO_VALUES:
    return random_values(r, fn, a + 1, args[1].heap->length - 1);
  default:
    return random_uuid(r, fn, a, 0);
  }
}

/* Makes the three classes in SCOPE and returns its crypto object. */
static ZxValue window_crypto(ZxRuntime *r, ZxValue scope) {
  ZxValue crypto = webidl_interface(r, scope, "Crypto"),
          subtle = webidl_interface(r, scope, "SubtleCrypto"),
          key = webidl_interface(r, scope, "CryptoKey");
  webidl_getter(r, crypto, "subtle", crypto_method, CRYPTO_SUBTLE);
  om_method(r, crypto, "getRandomValues", crypto_method, zx_number(CRYPTO_VALUES), 1);
  om_method(r, crypto, "randomUUID", crypto_method, zx_number(CRYPTO_UUID), 0);
  for (int i = SUBTLE_ENCRYPT; i <= SUBTLE_UNWRAP; i++) {
    om_method(r, subtle, subtle_methods[i].name, subtle_method, zx_number(i),
              subtle_methods[i].arity);
  }
  const char *const members[] = {"type", "extractable", "algorithm", "usages"};
  for (int i = 0; i < 4; i++) {
    webidl_getter(r, key, members[i], key_member, CK_TYPE + i);
  }
  ZxValue object = webidl_instance(r, HOST_SUBTLE_KEY, "SubtleCrypto", key, subtle);
  return webidl_instance(r, HOST_CRYPTO_KEY, "Crypto", object, crypto);
}

/* decrypt(key, counter, data): what AES makes of data in counter mode. */
static ZxValue decrypt_media(ZxRuntime *r, const ZxValue *args) {
  size_t key_size, counter_size, size;
  CryptoKey key = {.library = crypto_library(r), .algorithm = CRYPTO_CTR};
  key.bytes = codec_bytes(r, args[0], &key_size);
  key.size = key_size;
  const unsigned char *counter = codec_bytes(r, args[1], &counter_size);
  const unsigned char *data = codec_bytes(r, args[2], &size);
  unsigned char *out = malloc(size + 32);
  if (!out) {
    zx_error("out of memory");
  }
  int length = aes_counter(&key, counter, 64, data, size, out);
  ZxValue result = zx_numeric_array(r, ZX_TA_U8, out, length < 0 ? 0 : (size_t)length);
  free(out);
  return result;
}
