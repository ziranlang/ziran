#ifndef ZIRAN_ZX_CAPABILITIES_H
#define ZIRAN_ZX_CAPABILITIES_H

/* Current portable import declarations. Pure C99; no provider implementation,
 * runtime value, execution opcode or frontend dependency. Text and signature
 * views borrow validated wire-pool slices; the returned import index is owned. */
#include "wire.h"
#include <stdlib.h>

static const char *const zx01_interfaces[] = {"zx.native", "zx.service",
                                              "zx.value-service"};
static const char *const zx01_android_interfaces[] = {NULL, "zx.android-service",
                                                      "zx.android-value-service"};

typedef struct {
  const unsigned char *data;
  uint32_t length;
} ZxWireText;

typedef struct {
  uint32_t provider, name, signature;
  int android;
} ZxCapability;

typedef struct {
  const unsigned char *data;
  size_t length, at;
  uint32_t count;
  ZxCapability *imports;
  const char *error;
} ZxCapabilities;

static inline uint32_t zx_capabilities_word(ZxCapabilities *c) {
  if (c->error) {
    return 0;
  }
  if (c->at > c->length || c->length - c->at < 4) {
    c->error = "truncated import";
    return 0;
  }
  uint32_t value = zx_image_word(c->data + c->at);
  c->at += 4;
  return value;
}

static inline int zx_wire_text_ascii(ZxWireText text, const char *ascii) {
  if (text.length != strlen(ascii)) {
    return 0;
  }
  for (uint32_t i = 0; i < text.length; i++) {
    if (text.data[2 * (size_t)i] != (unsigned char)ascii[i] ||
        text.data[2 * (size_t)i + 1]) {
      return 0;
    }
  }
  return 1;
}

static inline int zx_capability_reference(uint32_t id, uint32_t count,
                                          uint32_t operands, uint32_t result) {
  return operands == 1 && result == ZX01_FN && id < count;
}

static inline void zx_capabilities_dispose(ZxCapabilities *c) {
  free(c->imports);
  c->imports = NULL;
  c->count = 0;
}

/* Signature offsets point at their arity word. The current host ABI is
 * convention 1, (dyn pack) -> dyn. Scope does not distinguish duplicate
 * operations within the same provider family. Names compare exact UTF-16LE
 * units even when distinct text IDs carry the same spelling. */
static inline int zx_capabilities_read(ZxCapabilities *c, const unsigned char *data,
                                       size_t length, size_t at,
                                       const ZxWireText *texts, uint32_t text_count,
                                       const size_t *signatures,
                                       uint32_t signature_count) {
  memset(c, 0, sizeof *c);
  c->data = data;
  c->length = length;
  c->at = at;
  uint32_t *names = NULL;
  if (at > length || length > UINT32_MAX) {
    c->error = "invalid import offset";
    return 0;
  }
  uint32_t count = zx_capabilities_word(c);
  if (c->error) {
    return 0;
  }
  if (count > (length - c->at) / 16 ||
      sizeof *c->imports > SIZE_MAX / (count ? count : 1)) {
    c->error = "invalid import count";
    return 0;
  }
  if (count) {
    c->imports = calloc(count, sizeof *c->imports);
    names = calloc(count, 2 * sizeof *names);
    if (!c->imports || !names) {
      c->error = "out of memory";
      goto done;
    }
  }
  for (uint32_t i = 0; i < count; i++) {
    uint32_t interface = zx_capabilities_word(c), name = zx_capabilities_word(c);
    uint32_t abi = zx_capabilities_word(c), signature = zx_capabilities_word(c);
    if (c->error) {
      break;
    }
    if (interface >= text_count || name >= text_count || abi >= text_count ||
        signature >= signature_count) {
      c->error = "invalid import index";
      break;
    }
    uint32_t provider = 0;
    int android = 0;
    while (provider < 3 &&
           !zx_wire_text_ascii(texts[interface], zx01_interfaces[provider])) {
      if (provider &&
          zx_wire_text_ascii(texts[interface], zx01_android_interfaces[provider])) {
        android = 1;
        break;
      }
      provider++;
    }
    size_t s = signatures[signature];
    if (provider == 3 || !zx_wire_text_ascii(texts[abi], "1") || s > length ||
        length - s < 16 || zx_image_word(data + s) != 1 ||
        zx_image_word(data + s + 4) != ZX01_DYN ||
        zx_image_word(data + s + 8) != ZX01_DYN || zx_image_word(data + s + 12) != 1) {
      c->error = "unsupported host ABI";
      break;
    }
    ZxWireText key = texts[name];
    if (!key.length) {
      c->error = "empty import name";
      break;
    }
    uint32_t hash = provider;
    for (uint32_t j = 0; j < key.length; j++) {
      uint32_t unit = key.data[2 * (size_t)j] | (uint32_t)key.data[2 * (size_t)j + 1]
                                                    << 8;
      if (!unit) {
        c->error = "NUL in import name";
        break;
      }
      hash = (hash ^ unit) * 16777619u;
    }
    if (c->error) {
      break;
    }
    size_t slot = hash % ((size_t)count * 2);
    while (names[slot]) {
      ZxCapability other = c->imports[names[slot] - 1];
      ZxWireText text = texts[other.name];
      if (other.provider == provider && key.length == text.length &&
          !memcmp(key.data, text.data, (size_t)key.length * 2)) {
        c->error = "duplicate import";
        break;
      }
      slot = (slot + 1) % ((size_t)count * 2);
    }
    if (c->error) {
      break;
    }
    c->imports[i] = (ZxCapability){provider, name, signature, android};
    names[slot] = i + 1;
    c->count++;
  }
done:
  free(names);
  return !c->error;
}

#endif
