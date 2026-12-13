/* Uint8Array codecs work on a view's byte range. Decoding into a short
 * destination commits only complete chunks and reports the consumed prefix. */
static const char base64_digits[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static const char url_digits[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static const char hex_digits[] = "0123456789abcdef";

static ZxValue codec_option(ZxRuntime *r, ZxValue options, const char *name) {
  if (options.type == ZX_VOID) {
    return options;
  }
  if (options.type != ZX_OBJECT) {
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "expected a byte encoding options object");
  }
  return zx_get(r, options, zx_utf8(r, name));
}

static const char *alphabet(ZxRuntime *r, ZxValue options) {
  ZxValue value = codec_option(r, options, "alphabet");
  if (value.type == ZX_VOID || named(value, "base64")) {
    return base64_digits;
  }
  if (named(value, "base64url")) {
    return url_digits;
  }
  zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "invalid base64 alphabet");
}

static ZxValue encode_bytes(ZxRuntime *r, NumericView *view, bool hex,
                            ZxValue options) {
  const char *digits = hex ? hex_digits : alphabet(r, options);
  int omit = !hex && zx_truth(codec_option(r, options, "omitPadding"));
  size_t count = view->length;
  if (count > (SIZE_MAX - 4) / 4) {
    zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "encoded value too long");
  }
  size_t length = hex ? 2 * count : 4 * ((count + 2) / 3);
  if (omit && count % 3) {
    length -= 3 - count % 3;
  }
  ZxValue result = heap(r, ZX_STRING, length);
  uint16_t *out = result.heap->text;
  unsigned bits = 0, buffer = 0, width = hex ? 4 : 6;
  size_t at = 0;
  for (size_t i = 0; i < count; i++) {
    buffer = (buffer << 8) | view_bytes(view)[i];
    bits += 8;
    while (bits >= width) {
      bits -= width;
      out[at++] = digits[(buffer >> bits) & ((1u << width) - 1)];
    }
  }
  if (bits) {
    out[at++] = digits[(buffer << (width - bits)) & 63];
  }
  while (at < length) {
    out[at++] = '=';
  }
  return result;
}

static unsigned codec_digit(ZxRuntime *r, unsigned c, const char *digits) {
  if (digits == hex_digits && c >= 'A' && c <= 'F') {
    c += 'a' - 'A';
  }
  const char *p = c > 0 && c < 128 ? strchr(digits, (int)c) : NULL;
  if (!p) {
    zx_throw_error(r, ZX_BUILTIN_SYNTAX_ERROR, "invalid character in encoded bytes");
  }
  return (unsigned)(p - digits);
}

typedef struct {
  size_t read, written;
} ByteProgress;

static size_t skip_space16(const uint16_t *p, size_t length, size_t i) {
  while (i < length &&
         (p[i] == ' ' || p[i] == 9 || p[i] == 10 || p[i] == 12 || p[i] == 13)) {
    i++;
  }
  return i;
}

static ByteProgress decode_bytes(ZxRuntime *r, ZxValue input, unsigned char *out,
                                 size_t capacity, const char *digits, bool strict,
                                 bool partial) {
  const uint16_t *p = input.heap->text;
  size_t n = input.heap->length;
  ByteProgress done = {0};
  if (digits == hex_digits) {
    if (n % 2) {
      zx_throw_error(r, ZX_BUILTIN_SYNTAX_ERROR, "hex input must contain whole bytes");
    }
    while (done.read < n && done.written < capacity) {
      unsigned byte = codec_digit(r, p[done.read], digits) * 16 +
                      codec_digit(r, p[done.read + 1], digits);
      if (out) {
        out[done.written] = (unsigned char)byte;
      }
      done.written++;
      done.read += 2;
    }
    return done;
  }
  size_t i = 0;
  while (done.written < capacity) {
    unsigned group = 0, used = 0;
    while (used < 4) {
      i = skip_space16(p, n, i);
      if (i == n || p[i] == '=') {
        break;
      }
      if (used >= 2 && capacity - done.written < used) {
        return done;
      }
      group = (group << 6) | codec_digit(r, p[i++], digits);
      used++;
    }
    if (used < 4) {
      if (i == n) {
        if (!used) {
          done.read = n;
          return done;
        }
        if (partial) {
          return done;
        }
        if (strict || used < 2) {
          zx_throw_error(r, ZX_BUILTIN_SYNTAX_ERROR, "incomplete base64 chunk");
        }
      } else {
        if (used < 2) {
          zx_throw_error(r, ZX_BUILTIN_SYNTAX_ERROR, "invalid base64 padding");
        }
        i = skip_space16(p, n, i + 1);
        if (used == 2) {
          if (partial && i == n) {
            return done;
          }
          if (i == n || p[i] != '=') {
            zx_throw_error(r, ZX_BUILTIN_SYNTAX_ERROR, "missing base64 padding");
          }
          i = skip_space16(p, n, i + 1);
        }
        if (i != n || (strict && (group & (used == 2 ? 15u : 3u)))) {
          zx_throw_error(r, ZX_BUILTIN_SYNTAX_ERROR, "invalid final base64 chunk");
        }
      }
    }
    group <<= 6 * (4 - used);
    for (unsigned j = 0; j < used - 1; j++) {
      if (out) {
        out[done.written] = (unsigned char)(group >> (16 - 8 * j));
      }
      done.written++;
    }
    done.read = i;
  }
  return done;
}

static ZxValue decode_view(ZxRuntime *r, NumericView *dest, bool hex,
                           const ZxValue *args, size_t count) {
  if (!count || count > (hex ? 1u : 2u) || args[0].type != ZX_STRING) {
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "expected an encoded string");
  }
  ZxValue options = count == 2 ? args[1] : zx_void();
  const char *digits = hex ? hex_digits : alphabet(r, options);
  ZxValue mode = codec_option(r, options, "lastChunkHandling");
  bool strict = named(mode, "strict"), partial = named(mode, "stop-before-partial");
  if (!partial && !strict && mode.type != ZX_VOID && !named(mode, "loose")) {
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "invalid last chunk handling");
  }
  ByteProgress done =
      decode_bytes(r, args[0], dest ? view_bytes(dest) : NULL,
                   dest ? dest->length : SIZE_MAX, digits, strict, partial);
  if (!dest) {
    ZxValue result = allocate_view(r, ZX_TA_U8, done.written);
    decode_bytes(r, args[0], view_bytes(as_view(result)), done.written, digits, strict,
                 partial);
    return result;
  }
  ZxValue keys[] = {zx_utf8(r, "read"), zx_utf8(r, "written")};
  ZxValue values[] = {zx_number((double)done.read), zx_number((double)done.written)};
  return zx_object(r, keys, values, 2);
}
