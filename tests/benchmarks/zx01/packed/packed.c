/* Benchmark-only codec between ordinary ZX01 instruction words and the short-header
   compact form measured by ../storage.py. Portable C99 with no host dependencies. */
#include "packed.h"

const char *zxp_status_name(ZxpStatus status) {
  switch (status) {
  case ZXP_OK:
    return "ok";
  case ZXP_TRUNCATED_HEADER:
    return "truncated-header";
  case ZXP_TRUNCATED_ESCAPE:
    return "truncated-escape";
  case ZXP_TRUNCATED_COUNT:
    return "truncated-count";
  case ZXP_TRUNCATED_OPERANDS:
    return "truncated-operands";
  case ZXP_ESCAPE_BAD_WIDTH:
    return "escape-bad-width";
  case ZXP_ESCAPE_RESERVED_BITS:
    return "escape-reserved-bits";
  case ZXP_ESCAPE_NONCANONICAL:
    return "escape-noncanonical";
  case ZXP_NONCANONICAL_COUNT:
    return "noncanonical-count";
  case ZXP_COUNT_OVERFLOW:
    return "count-overflow";
  case ZXP_NONCANONICAL_WIDTH:
    return "noncanonical-width";
  case ZXP_TRUNCATED_WORDS:
    return "truncated-words";
  case ZXP_NONCANONICAL_EXTENDED:
    return "noncanonical-extended";
  case ZXP_OUTPUT_FULL:
    return "output-full";
  }
  return "unknown";
}

static uint32_t load32(const unsigned char *p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
         (uint32_t)p[3] << 24;
}

static size_t leb_size(uint32_t value) {
  size_t size = 1;
  while (value > 127) {
    value >>= 7;
    size++;
  }
  return size;
}

size_t zxp_packed_bound(size_t ordinary_bytes) {
  if (ordinary_bytes > (size_t)-1 / 2) {
    return 0;
  }
  return ordinary_bytes * 2;
}

ZxpStatus zxp_encode_one(const uint32_t *words, size_t word_count, size_t *words_used,
                         unsigned char *out, size_t capacity, size_t *written) {
  uint32_t header, opcode, type, count, largest = 0;
  unsigned width, count_code, short_header;
  size_t pos = 1, need, i;
  int escape;

  *words_used = 0;
  *written = 0;
  if (word_count < 1) {
    return ZXP_TRUNCATED_WORDS;
  }
  header = words[0];
  opcode = header & 255;
  type = (header >> 8) & 255;
  count = header >> 16;
  if (count == ZXP_EXTENDED_COUNT) {
    if (word_count < 2) {
      return ZXP_TRUNCATED_WORDS;
    }
    count = words[1];
    pos = 2;
    if (count < ZXP_EXTENDED_COUNT) {
      return ZXP_NONCANONICAL_EXTENDED;
    }
  }
  if (count > word_count - pos) {
    return ZXP_TRUNCATED_WORDS;
  }
  for (i = 0; i < count; i++) {
    largest |= words[pos + i];
  }
  width = largest < 256 ? 0 : largest < 65536 ? 1 : 2;
  escape = opcode >= 128 || type >= 32;
  count_code = count < 3 ? (unsigned)count : 3;
  need = 2 + (escape ? 2 : 0) + (count >= 3 ? leb_size(count) : 0) +
         ((size_t)count << width);
  if (need > capacity) {
    return ZXP_OUTPUT_FULL;
  }
  if (escape) {
    short_header = ZXP_ESCAPE_WIDTH << 12 | width | count_code << 14;
  } else {
    short_header =
        (unsigned)opcode | (unsigned)type << 7 | width << 12 | count_code << 14;
  }
  out[0] = (unsigned char)(short_header & 255);
  out[1] = (unsigned char)(short_header >> 8);
  need = 2;
  if (escape) {
    out[2] = (unsigned char)opcode;
    out[3] = (unsigned char)type;
    need = 4;
  }
  if (count >= 3) {
    uint32_t value = count;
    while (value > 127) {
      out[need++] = (unsigned char)(128 | (value & 127));
      value >>= 7;
    }
    out[need++] = (unsigned char)value;
  }
  for (i = 0; i < count; i++) {
    uint32_t value = words[pos + i];
    out[need++] = (unsigned char)(value & 255);
    if (width > 0) {
      out[need++] = (unsigned char)((value >> 8) & 255);
    }
    if (width > 1) {
      out[need++] = (unsigned char)((value >> 16) & 255);
      out[need++] = (unsigned char)(value >> 24);
    }
  }
  *words_used = pos + count;
  *written = need;
  return ZXP_OK;
}

ZxpStatus zxp_encode_block(const uint32_t *words, size_t word_count, uint32_t count,
                           size_t *words_used, unsigned char *out, size_t capacity,
                           size_t *written) {
  size_t used = 0, bytes = 0, step_words, step_bytes;
  uint32_t i;
  ZxpStatus status;

  for (i = 0; i < count; i++) {
    status = zxp_encode_one(words + used, word_count - used, &step_words, out + bytes,
                            capacity - bytes, &step_bytes);
    if (status != ZXP_OK) {
      *words_used = used;
      *written = bytes;
      return status;
    }
    used += step_words;
    bytes += step_bytes;
  }
  *words_used = used;
  *written = bytes;
  return ZXP_OK;
}

ZxpStatus zxp_decode_block(const unsigned char *in, size_t length, uint32_t count,
                           size_t *consumed, uint32_t *out, size_t capacity,
                           size_t *written) {
  size_t pos = 0, words = 0;
  uint32_t index;
  ZxpStatus status = ZXP_OK;

  for (index = 0; index < count; index++) {
    const unsigned char *p = in + pos;
    size_t rest = length - pos, at = 2, extra;
    unsigned short_header, opcode, type, width;
    uint32_t n, any = 0, i;
    uint32_t *dst;

    if (rest < 2) {
      status = ZXP_TRUNCATED_HEADER;
      goto stop;
    }
    short_header = (unsigned)p[0] | (unsigned)p[1] << 8;
    opcode = short_header & 127;
    type = (short_header >> 7) & 31;
    width = (short_header >> 12) & 3;
    n = short_header >> 14;
    if (width == ZXP_ESCAPE_WIDTH) {
      if (short_header & 0x0ffcu) {
        status = ZXP_ESCAPE_RESERVED_BITS;
        goto stop;
      }
      width = short_header & 3;
      if (width == ZXP_ESCAPE_WIDTH) {
        status = ZXP_ESCAPE_BAD_WIDTH;
        goto stop;
      }
      if (rest < 4) {
        status = ZXP_TRUNCATED_ESCAPE;
        goto stop;
      }
      opcode = p[2];
      type = p[3];
      at = 4;
      if (opcode < 128 && type < 32) {
        status = ZXP_ESCAPE_NONCANONICAL;
        goto stop;
      }
    }
    if (n == 3) {
      unsigned shift = 0, byte;
      n = 0;
      for (;;) {
        if (at >= rest) {
          status = ZXP_TRUNCATED_COUNT;
          goto stop;
        }
        byte = p[at++];
        if (shift == 28 && byte > 15) {
          status = ZXP_COUNT_OVERFLOW;
          goto stop;
        }
        n |= (uint32_t)(byte & 127) << shift;
        if (byte < 128) {
          break;
        }
        shift += 7;
      }
      if (n < 3 || (p[at - 1] == 0 && shift > 0)) {
        status = ZXP_NONCANONICAL_COUNT;
        goto stop;
      }
    }
    if (n > (rest - at) >> width) {
      status = ZXP_TRUNCATED_OPERANDS;
      goto stop;
    }
    extra = n >= ZXP_EXTENDED_COUNT ? 2 : 1;
    if (capacity - words < extra || n > capacity - words - extra) {
      status = ZXP_OUTPUT_FULL;
      goto stop;
    }
    dst = out + words;
    dst[0] = (uint32_t)opcode | (uint32_t)type << 8 |
             (n >= ZXP_EXTENDED_COUNT ? ZXP_EXTENDED_COUNT : n) << 16;
    if (extra == 2) {
      dst[1] = n;
    }
    dst += extra;
    p += at;
    switch (width) {
    case 0:
      for (i = 0; i < n; i++) {
        dst[i] = p[i];
      }
      break;
    case 1:
      for (i = 0; i < n; i++) {
        dst[i] = (uint32_t)p[2 * i] | (uint32_t)p[2 * i + 1] << 8;
        any |= dst[i];
      }
      if (any < 256) {
        status = ZXP_NONCANONICAL_WIDTH;
        goto stop;
      }
      break;
    default:
      for (i = 0; i < n; i++) {
        dst[i] = load32(p + 4 * (size_t)i);
        any |= dst[i];
      }
      if (any < 65536) {
        status = ZXP_NONCANONICAL_WIDTH;
        goto stop;
      }
      break;
    }
    pos += at + ((size_t)n << width);
    words += extra + n;
  }
stop:
  *consumed = pos;
  *written = words;
  return status;
}

/* A single instruction is a block of one, so `decode` keeps one inlined caller. */
ZxpStatus zxp_decode_one(const unsigned char *in, size_t length, size_t *consumed,
                         uint32_t *out, size_t capacity, size_t *written) {
  return zxp_decode_block(in, length, 1, consumed, out, capacity, written);
}

/* One ordinary instruction at `in`: header, optional canonical extended count,
   operand span. Returns the operand count and the offset of the first operand. */
static ZxpStatus ordinary(const unsigned char *in, size_t length, uint32_t *count,
                          size_t *operands) {
  uint32_t n;
  size_t at = 4;

  if (length < 4) {
    return ZXP_TRUNCATED_WORDS;
  }
  n = load32(in) >> 16;
  if (n == ZXP_EXTENDED_COUNT) {
    if (length < 8) {
      return ZXP_TRUNCATED_WORDS;
    }
    n = load32(in + 4);
    at = 8;
    if (n < ZXP_EXTENDED_COUNT) {
      return ZXP_NONCANONICAL_EXTENDED;
    }
  }
  if (n > (length - at) >> 2) {
    return ZXP_TRUNCATED_WORDS;
  }
  *count = n;
  *operands = at;
  return ZXP_OK;
}

ZxpStatus zxp_walk_block(const unsigned char *in, size_t length, uint32_t count,
                         size_t *consumed) {
  size_t pos = 0, at;
  uint32_t i, n;
  ZxpStatus status;

  for (i = 0; i < count; i++) {
    status = ordinary(in + pos, length - pos, &n, &at);
    if (status != ZXP_OK) {
      *consumed = pos;
      return status;
    }
    pos += at + 4 * (size_t)n;
  }
  *consumed = pos;
  return ZXP_OK;
}

ZxpStatus zxp_load_block(const unsigned char *in, size_t length, uint32_t count,
                         size_t *consumed, uint32_t *out, size_t capacity,
                         size_t *written) {
  size_t pos = 0, words = 0, at, total = 0, j;
  uint32_t i, n;
  ZxpStatus status;

  for (i = 0; i < count; i++) {
    status = ordinary(in + pos, length - pos, &n, &at);
    if (status == ZXP_OK) {
      total = at / 4 + n;
      if (total > capacity - words) {
        status = ZXP_OUTPUT_FULL;
      }
    }
    if (status != ZXP_OK) {
      *consumed = pos;
      *written = words;
      return status;
    }
    for (j = 0; j < total; j++) {
      out[words + j] = load32(in + pos + 4 * j);
    }
    pos += 4 * total;
    words += total;
  }
  *consumed = pos;
  *written = words;
  return ZXP_OK;
}
