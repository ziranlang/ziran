/* Uses each algorithm that Ziran's modules request from Android's reduced OpenSSL,
 * through the calls they make. A missing one would otherwise only show in an app. */
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition)                                                               \
  do {                                                                                 \
    if (!(condition)) {                                                                \
      fprintf(stderr, "crypto profile: line %d: %s\n", __LINE__, #condition);          \
      return 0;                                                                        \
    }                                                                                  \
  } while (0)

static void unhex(const char *text, unsigned char *out) {
  for (unsigned byte; sscanf(text, "%2x", &byte) == 1; text += 2) {
    *out++ = (unsigned char)byte;
  }
}

/* RFC 7748, section 6.1. */
static int x25519(void) {
  unsigned char alice[32], bob[32], want[32], got[32];
  unhex("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a", alice);
  unhex("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f", bob);
  unhex("4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742", want);
  EVP_PKEY *key = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, NULL, alice, 32);
  EVP_PKEY *peer = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, NULL, bob, 32);
  EVP_PKEY_CTX *context = key ? EVP_PKEY_CTX_new(key, NULL) : NULL;
  size_t length = sizeof got;
  CHECK(peer && context && EVP_PKEY_derive_init(context) == 1);
  CHECK(EVP_PKEY_derive_set_peer(context, peer) == 1);
  CHECK(EVP_PKEY_derive(context, got, &length) == 1 && length == 32);
  CHECK(!memcmp(got, want, sizeof want));
  EVP_PKEY *made = EVP_PKEY_Q_keygen(NULL, NULL, "X25519");
  CHECK(made && EVP_PKEY_get_raw_private_key(made, got, &length) == 1);
  EVP_PKEY_CTX_free(context);
  EVP_PKEY_free(made);
  EVP_PKEY_free(peer);
  EVP_PKEY_free(key);
  return 1;
}

/* RFC 8032, section 7.1, test 1. */
static int ed25519(void) {
  unsigned char secret[32], want[64], got[64], pub[32];
  unhex("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", secret);
  unhex("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
        "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b",
        want);
  EVP_PKEY *key = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, secret, 32);
  size_t length = sizeof got, size = sizeof pub;
  EVP_MD_CTX *sign = EVP_MD_CTX_new(), *verify = EVP_MD_CTX_new();
  CHECK(key && EVP_DigestSignInit(sign, NULL, NULL, NULL, key) == 1);
  CHECK(EVP_DigestSign(sign, got, &length, (const unsigned char *)"", 0) == 1);
  CHECK(length == 64 && !memcmp(got, want, sizeof want));
  CHECK(EVP_PKEY_get_raw_public_key(key, pub, &size) == 1);
  EVP_PKEY *peer = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, pub, 32);
  CHECK(peer && EVP_DigestVerifyInit(verify, NULL, NULL, NULL, peer) == 1);
  CHECK(EVP_DigestVerify(verify, got, 64, (const unsigned char *)"", 0) == 1);
  EVP_PKEY *made = EVP_PKEY_Q_keygen(NULL, NULL, "ED25519");
  CHECK(made);
  EVP_MD_CTX_free(sign);
  EVP_MD_CTX_free(verify);
  EVP_PKEY_free(made);
  EVP_PKEY_free(peer);
  EVP_PKEY_free(key);
  return 1;
}

static int mldsa(void) {
  static unsigned char signature[2420];
  const unsigned char message[] = "ziran";
  size_t length = sizeof signature;
  EVP_PKEY *key = EVP_PKEY_Q_keygen(NULL, NULL, "ML-DSA-44");
  EVP_SIGNATURE *scheme = EVP_SIGNATURE_fetch(NULL, "ML-DSA-44", NULL);
  EVP_PKEY_CTX *context = key ? EVP_PKEY_CTX_new_from_pkey(NULL, key, NULL) : NULL;
  CHECK(scheme && context);
  CHECK(EVP_PKEY_sign_message_init(context, scheme, NULL) == 1);
  CHECK(EVP_PKEY_sign(context, signature, &length, message, sizeof message) == 1);
  CHECK(length == sizeof signature);
  CHECK(EVP_PKEY_verify_message_init(context, scheme, NULL) == 1);
  CHECK(EVP_PKEY_verify(context, signature, length, message, sizeof message) == 1);
  signature[7] ^= 1;
  CHECK(EVP_PKEY_verify_message_init(context, scheme, NULL) == 1);
  CHECK(EVP_PKEY_verify(context, signature, length, message, sizeof message) != 1);
  EVP_PKEY_CTX_free(context);
  EVP_SIGNATURE_free(scheme);
  EVP_PKEY_free(key);
  return 1;
}

/* RFC 9106, section 5.3. */
static int argon2id(void) {
  unsigned char password[32], salt[16], secret[8], data[12], want[32], got[32];
  memset(password, 1, sizeof password);
  memset(salt, 2, sizeof salt);
  memset(secret, 3, sizeof secret);
  memset(data, 4, sizeof data);
  unhex("0d640df58d78766c08c037a34a8b53c9d01ef0452d75b65eb52520e96b01e659", want);
  uint32_t passes = 3, memory = 32, lanes = 4, threads = 1;
  OSSL_PARAM params[] = {
      OSSL_PARAM_octet_string(OSSL_KDF_PARAM_PASSWORD, password, sizeof password),
      OSSL_PARAM_octet_string(OSSL_KDF_PARAM_SALT, salt, sizeof salt),
      OSSL_PARAM_octet_string(OSSL_KDF_PARAM_SECRET, secret, sizeof secret),
      OSSL_PARAM_octet_string(OSSL_KDF_PARAM_ARGON2_AD, data, sizeof data),
      OSSL_PARAM_uint32(OSSL_KDF_PARAM_ITER, &passes),
      OSSL_PARAM_uint32(OSSL_KDF_PARAM_ARGON2_MEMCOST, &memory),
      OSSL_PARAM_uint32(OSSL_KDF_PARAM_ARGON2_LANES, &lanes),
      OSSL_PARAM_uint32(OSSL_KDF_PARAM_THREADS, &threads),
      OSSL_PARAM_END};
  EVP_KDF *kdf = EVP_KDF_fetch(NULL, "ARGON2ID", NULL);
  EVP_KDF_CTX *context = kdf ? EVP_KDF_CTX_new(kdf) : NULL;
  CHECK(context && EVP_KDF_derive(context, got, sizeof got, params) == 1);
  CHECK(!memcmp(got, want, sizeof want));
  EVP_KDF_CTX_free(context);
  EVP_KDF_free(kdf);
  return 1;
}

static int sha256(void) {
  unsigned char want[32], got[32];
  unsigned length = 0;
  unhex("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", want);
  CHECK(EVP_Digest("abc", 3, got, &length, EVP_sha256(), NULL) == 1 && length == 32);
  CHECK(!memcmp(got, want, sizeof want));
  return 1;
}

/* Decrypts as graphics/sealed.c does; a changed tag must fail. */
static int sealed(void) {
  unsigned char key[32] = {1}, nonce[12] = {2}, text[] = "a sealed picture";
  unsigned char closed[sizeof text], open[sizeof text], tag[16];
  int length = 0;
  EVP_CIPHER_CTX *context = EVP_CIPHER_CTX_new();
  CHECK(EVP_EncryptInit_ex(context, EVP_chacha20_poly1305(), NULL, key, nonce) == 1);
  CHECK(EVP_EncryptUpdate(context, closed, &length, text, sizeof text) == 1);
  CHECK(EVP_EncryptFinal_ex(context, closed + length, &length) == 1);
  CHECK(EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_AEAD_GET_TAG, 16, tag) == 1);
  for (int changed = 0; changed < 2; changed++) {
    tag[0] ^= (unsigned char)changed;
    CHECK(EVP_DecryptInit_ex(context, EVP_chacha20_poly1305(), NULL, key, nonce) == 1);
    CHECK(EVP_DecryptUpdate(context, open, &length, closed, sizeof closed) == 1);
    CHECK(EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_AEAD_SET_TAG, 16, tag) == 1);
    CHECK((EVP_DecryptFinal_ex(context, open + length, &length) == 1) == !changed);
  }
  CHECK(!memcmp(open, text, sizeof text));
  EVP_CIPHER_CTX_free(context);
  return 1;
}

static int randomness(void) {
  unsigned char first[32] = {0}, second[32] = {0};
  CHECK(RAND_bytes(first, sizeof first) == 1 && RAND_bytes(second, sizeof second) == 1);
  CHECK(CRYPTO_memcmp(first, second, sizeof first));
  return 1;
}

int main(void) {
  int ok = x25519() & ed25519() & mldsa() & argon2id() & sha256() & sealed() &
           randomness();
  puts(ok ? "PASS" : "FAIL");
  return !ok;
}
