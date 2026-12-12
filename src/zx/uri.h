/* ECMAScript URI codecs operate on Unicode scalar values when encoding.
 * A decoded reserved byte in decodeURI retains the original escape spelling. */
static void malformed_uri(ZxRuntime *r) {
  ZxValue message = zx_utf8(r, "URI malformed");
  zx_throw(r, error_new(r, ZX_BUILTIN_URI_ERROR, &message, 1));
}

static int uri_reserved(unsigned c) {
  return c && c < 128 && strchr(";/?:@&=+$,#", c) != NULL;
}

static int uri_safe(unsigned c, int component) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
         (c && c < 128 && strchr("-_.!~*'()", c)) || (!component && uri_reserved(c));
}

static ZxValue uri_encode(ZxRuntime *r, ZxValue text, int component) {
  if (!zx_truth(well_formed(r, text, 0))) {
    malformed_uri(r);
  }
  size_t size = 0, length = 0;
  unsigned char *bytes = (unsigned char *)zx_to_utf8_bytes(r, text, &size);
  for (size_t i = 0; i < size; i++) {
    length += uri_safe(bytes[i], component) ? 1 : 3;
    if (length > ZX_STRING_LIMIT) {
      free(bytes);
      zx_error("encoded URI is too long");
    }
  }
  ZxValue result = allocate_heap(r, ZX_STRING, length, true);
  uint16_t *out = result.heap->text;
  const char *hex = "0123456789ABCDEF";
  for (size_t i = 0; i < size; i++) {
    unsigned c = bytes[i];
    if (uri_safe(c, component)) {
      *out++ = c;
    } else {
      *out++ = '%';
      *out++ = hex[c >> 4];
      *out++ = hex[c & 15];
    }
  }
  free(bytes);
  return result;
}

static unsigned uri_byte(ZxRuntime *r, const uint16_t *p, size_t n) {
  if (n < 3 || *p != '%') {
    malformed_uri(r);
  }
  unsigned octet = 0;
  for (unsigned i = 1; i <= 2; i++) {
    unsigned c = p[i];
    if (c >= '0' && c <= '9') {
      c -= '0';
    } else if (c >= 'A' && c <= 'F') {
      c = c - 'A' + 10;
    } else if (c >= 'a' && c <= 'f') {
      c = c - 'a' + 10;
    } else {
      malformed_uri(r);
    }
    octet = (octet << 4) | c;
  }
  return octet;
}

static ZxValue uri_decode(ZxRuntime *r, ZxValue text, int component) {
  size_t n = text.heap->length, used = 0;
  const uint16_t *p = text.heap->text;
  ZxValue result = allocate_heap(r, ZX_STRING, n, true);
  uint16_t *out = result.heap->text;
  for (size_t i = 0; i < n;) {
    if (p[i] != '%') {
      out[used++] = p[i++];
      continue;
    }
    unsigned c = uri_byte(r, p + i, n - i);
    if (!component && uri_reserved(c)) {
      memcpy(out + used, p + i, 3 * sizeof *p);
      used += 3;
      i += 3;
      continue;
    }
    i += 3;
    if (c < 128) {
      out[used++] = c;
      continue;
    }
    if (c < 0xc2 || c > 0xf4) {
      malformed_uri(r);
    }
    unsigned count = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
    c &= 0x3f >> count;
    for (unsigned j = 0; j < count; j++) {
      unsigned byte = uri_byte(r, p + i, n - i);
      i += 3;
      if ((byte & 0xc0) != 0x80) {
        malformed_uri(r);
      }
      c = (c << 6) | (byte & 63);
    }
    if ((count == 2 && c < 0x800) || (count == 3 && c < 0x10000) ||
        (c >= 0xd800 && c <= 0xdfff) || c > 0x10ffff) {
      malformed_uri(r);
    }
    if (c > 0xffff) {
      c -= 0x10000;
      out[used++] = 0xd800 + (c >> 10);
      c = 0xdc00 + (c & 1023);
    }
    out[used++] = c;
  }
  out[used] = 0;
  result.heap->length = used;
  return result;
}

static ZxValue uri_builtin(ZxRuntime *r, int id, ZxValue input) {
  if (zx_is_symbol(input)) {
    property_error(r, "cannot convert a symbol to a string");
  }
  ZxValue text = zx_text(r, input);
  if (id == ZX_BUILTIN_ENCODE_URI || id == ZX_BUILTIN_ENCODE_COMPONENT) {
    return uri_encode(r, text, id == ZX_BUILTIN_ENCODE_COMPONENT);
  }
  return uri_decode(r, text, id == ZX_BUILTIN_DECODE_COMPONENT);
}
