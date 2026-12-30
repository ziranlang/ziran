/* Web Crypto runs on OpenSSL 3, which loads when a program first uses it. Its types
 * stay opaque here, so that a build needs none of its headers. */
#define CRYPTO_LIBRARY(X)                                                              \
  X(int, EVP_Digest,                                                                   \
    (const void *, size_t, unsigned char *, unsigned *, const void *, void *))         \
  X(const void *, EVP_get_digestbyname, (const char *))                                \
  X(const void *, EVP_get_cipherbyname, (const char *))                                \
  X(void *, EVP_CIPHER_CTX_new, (void))                                                \
  X(void, EVP_CIPHER_CTX_free, (void *))                                               \
  X(void, EVP_CIPHER_CTX_set_flags, (void *, int))                                     \
  X(int, EVP_CIPHER_CTX_ctrl, (void *, int, int, void *))                              \
  X(int, EVP_CipherInit_ex,                                                            \
    (void *, const void *, void *, const unsigned char *, const unsigned char *, int)) \
  X(int, EVP_CipherUpdate,                                                             \
    (void *, unsigned char *, int *, const unsigned char *, int))                      \
  X(int, EVP_CipherFinal_ex, (void *, unsigned char *, int *))                         \
  X(unsigned char *, HMAC,                                                             \
    (const void *, const void *, int, const unsigned char *, size_t, unsigned char *,  \
     unsigned *))                                                                      \
  X(int, PKCS5_PBKDF2_HMAC,                                                            \
    (const char *, int, const unsigned char *, int, int, const void *, int,            \
     unsigned char *))                                                                 \
  X(int, CRYPTO_memcmp, (const void *, const void *, size_t))                          \
  X(void, OPENSSL_cleanse, (void *, size_t))                                           \
  X(void *, CRYPTO_memdup, (const void *, size_t, const char *, int))                  \
  X(void, CRYPTO_free, (void *, const char *, int))                                    \
  X(void, ERR_clear_error, (void))                                                     \
  X(void *, BN_new, (void))                                                            \
  X(void *, BN_bin2bn, (const unsigned char *, int, void *))                           \
  X(int, BN_bn2binpad, (const void *, unsigned char *, int))                           \
  X(int, BN_num_bits, (const void *))                                                  \
  X(void, BN_clear_free, (void *))                                                     \
  X(void *, EVP_PKEY_Q_keygen, (void *, const char *, const char *, ...))              \
  X(void, EVP_PKEY_free, (void *))                                                     \
  X(int, EVP_PKEY_up_ref, (void *))                                                    \
  X(int, EVP_PKEY_is_a, (const void *, const char *))                                  \
  X(int, EVP_PKEY_get_bits, (const void *))                                            \
  X(int, EVP_PKEY_get_size, (const void *))                                            \
  X(int, EVP_PKEY_get_bn_param, (const void *, const char *, void **))                 \
  X(int, EVP_PKEY_get_utf8_string_param,                                               \
    (const void *, const char *, char *, size_t, size_t *))                            \
  X(int, EVP_PKEY_get_octet_string_param,                                              \
    (const void *, const char *, unsigned char *, size_t, size_t *))                   \
  X(void *, EVP_PKEY_CTX_new_id, (int, void *))                                        \
  X(void *, EVP_PKEY_CTX_new, (void *, void *))                                        \
  X(void *, EVP_PKEY_CTX_new_from_name, (void *, const char *, const char *))          \
  X(void, EVP_PKEY_CTX_free, (void *))                                                 \
  X(int, EVP_PKEY_keygen_init, (void *))                                               \
  X(int, EVP_PKEY_keygen, (void *, void **))                                           \
  X(int, EVP_PKEY_CTX_set_rsa_keygen_bits, (void *, int))                              \
  X(int, EVP_PKEY_CTX_set1_rsa_keygen_pubexp, (void *, void *))                        \
  X(int, EVP_PKEY_CTX_set_rsa_padding, (void *, int))                                  \
  X(int, EVP_PKEY_CTX_set_rsa_pss_saltlen, (void *, int))                              \
  X(int, EVP_PKEY_CTX_set_rsa_oaep_md, (void *, const void *))                         \
  X(int, EVP_PKEY_CTX_set_rsa_mgf1_md, (void *, const void *))                         \
  X(int, EVP_PKEY_CTX_set0_rsa_oaep_label, (void *, void *, int))                      \
  X(int, EVP_PKEY_encrypt_init, (void *))                                              \
  X(int, EVP_PKEY_encrypt,                                                             \
    (void *, unsigned char *, size_t *, const unsigned char *, size_t))                \
  X(int, EVP_PKEY_decrypt_init, (void *))                                              \
  X(int, EVP_PKEY_decrypt,                                                             \
    (void *, unsigned char *, size_t *, const unsigned char *, size_t))                \
  X(int, EVP_PKEY_derive_init, (void *))                                               \
  X(int, EVP_PKEY_derive_set_peer, (void *, void *))                                   \
  X(int, EVP_PKEY_derive, (void *, unsigned char *, size_t *))                         \
  X(int, EVP_PKEY_fromdata_init, (void *))                                             \
  X(int, EVP_PKEY_fromdata, (void *, void **, int, void *))                            \
  X(int, EVP_PKEY_public_check, (void *))                                              \
  X(int, EVP_PKEY_pairwise_check, (void *))                                            \
  X(void *, EVP_PKEY_new_raw_public_key, (int, void *, const unsigned char *, size_t)) \
  X(void *, EVP_PKEY_new_raw_private_key,                                              \
    (int, void *, const unsigned char *, size_t))                                      \
  X(int, EVP_PKEY_get_raw_public_key, (const void *, unsigned char *, size_t *))       \
  X(int, EVP_PKEY_get_raw_private_key, (const void *, unsigned char *, size_t *))      \
  X(void *, OSSL_PARAM_BLD_new, (void))                                                \
  X(void, OSSL_PARAM_BLD_free, (void *))                                               \
  X(int, OSSL_PARAM_BLD_push_BN, (void *, const char *, const void *))                 \
  X(int, OSSL_PARAM_BLD_push_utf8_string,                                              \
    (void *, const char *, const char *, size_t))                                      \
  X(int, OSSL_PARAM_BLD_push_octet_string,                                             \
    (void *, const char *, const void *, size_t))                                      \
  X(void *, OSSL_PARAM_BLD_to_param, (void *))                                         \
  X(void, OSSL_PARAM_free, (void *))                                                   \
  X(void *, EVP_MD_CTX_new, (void))                                                    \
  X(void, EVP_MD_CTX_free, (void *))                                                   \
  X(int, EVP_DigestSignInit, (void *, void **, const void *, void *, void *))          \
  X(int, EVP_DigestSign,                                                               \
    (void *, unsigned char *, size_t *, const unsigned char *, size_t))                \
  X(int, EVP_DigestVerifyInit, (void *, void **, const void *, void *, void *))        \
  X(int, EVP_DigestVerify,                                                             \
    (void *, const unsigned char *, size_t, const unsigned char *, size_t))            \
  X(void *, ECDSA_SIG_new, (void))                                                     \
  X(void, ECDSA_SIG_free, (void *))                                                    \
  X(void, ECDSA_SIG_get0, (const void *, const void **, const void **))                \
  X(int, ECDSA_SIG_set0, (void *, void *, void *))                                     \
  X(void *, d2i_ECDSA_SIG, (void **, const unsigned char **, long))                    \
  X(int, i2d_ECDSA_SIG, (const void *, unsigned char **))                              \
  X(void *, d2i_PUBKEY, (void **, const unsigned char **, long))                       \
  X(int, i2d_PUBKEY, (const void *, unsigned char **))                                 \
  X(void *, d2i_PKCS8_PRIV_KEY_INFO, (void **, const unsigned char **, long))          \
  X(int, i2d_PKCS8_PRIV_KEY_INFO, (const void *, unsigned char **))                    \
  X(void, PKCS8_PRIV_KEY_INFO_free, (void *))                                          \
  X(void *, EVP_PKCS82PKEY, (const void *))                                            \
  X(void *, EVP_PKEY2PKCS8, (const void *))

typedef struct {
#define X(result, name, arguments) result(*name) arguments;
  CRYPTO_LIBRARY(X)
#undef X
} CryptoLibrary;

static const CryptoLibrary *crypto_library(ZxRuntime *r) {
  static _Thread_local CryptoLibrary library;
  static _Thread_local int ready;
  if (!ready) {
    void *lib = dlopen("libcrypto.so.3", RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
      dom_exception(r, "NotSupportedError", "Web Crypto requires OpenSSL 3");
    }
#define X(result, name, arguments)                                                     \
  library.name = (result(*) arguments)dlsym(lib, #name);                               \
  if (!library.name) {                                                                 \
    dom_exception(r, "NotSupportedError", "OpenSSL has no " #name);                    \
  }
    CRYPTO_LIBRARY(X)
#undef X
    ready = 1;
  }
  library.ERR_clear_error();
  return &library;
}
