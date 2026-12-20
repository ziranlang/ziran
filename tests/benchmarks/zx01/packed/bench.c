/* Driver for the benchmark-only packed codec.
     bench selftest   boundary, truncation, malformed and fixed-seed fuzz checks
     bench pack       one image record on stdin, packed stream on stdout
     bench time RUNS [PER_SAMPLE]
                      image records on stdin; counts and decode timings as JSON
                      on stdout. RUNS 0 reports only the counts.
   An image record is: u32 byte count, the image bytes, u32 function count, then
   (u32 offset, u32 size) per function from `ziran-compile inspect --details`,
   all little-endian. packed.py verifies every image digest before sending it.
   Nothing here opens, runs or writes a .zx file. */
#define _POSIX_C_SOURCE 200112L
#include "packed.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void fail(const char *format, ...) {
  va_list args;
  va_start(args, format);
  fputs("bench: ", stderr);
  vfprintf(stderr, format, args);
  fputc('\n', stderr);
  va_end(args);
  exit(1);
}

#define CHECK(condition)                                                               \
  do {                                                                                 \
    if (!(condition)) {                                                                \
      fail("check failed at line %d: %s", __LINE__, #condition);                       \
    }                                                                                  \
  } while (0)

static void *allocate(size_t size) {
  void *memory = malloc(size ? size : 1);
  if (!memory) {
    fail("out of memory for %lu bytes", (unsigned long)size);
  }
  return memory;
}

static uint32_t load32(const unsigned char *p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
         (uint32_t)p[3] << 24;
}

static void store32(unsigned char *p, uint32_t value) {
  p[0] = (unsigned char)(value & 255);
  p[1] = (unsigned char)((value >> 8) & 255);
  p[2] = (unsigned char)((value >> 16) & 255);
  p[3] = (unsigned char)(value >> 24);
}

static size_t aligned(size_t size) {
  return (size + 3) & ~(size_t)3;
}

/* ---------------------------------------------------------------- self-test */

static uint64_t seed_state;
static unsigned long long checks;
static unsigned long long status_seen[ZXP_OUTPUT_FULL + 1];

static uint64_t next64(void) {
  uint64_t z = (seed_state += UINT64_C(0x9e3779b97f4a7c15));
  z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
  z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
  return z ^ (z >> 31);
}

static uint32_t below(uint32_t bound) {
  return (uint32_t)(next64() % bound);
}

static uint32_t random_bits(unsigned bits) {
  return bits == 0 ? 0 : (uint32_t)(next64() >> (64 - bits));
}

static size_t leb_size(uint32_t value) {
  size_t size = 1;
  while (value > 127) {
    value >>= 7;
    size++;
  }
  return size;
}

static int is_truncation(ZxpStatus status) {
  return status == ZXP_TRUNCATED_HEADER || status == ZXP_TRUNCATED_ESCAPE ||
         status == ZXP_TRUNCATED_COUNT || status == ZXP_TRUNCATED_OPERANDS;
}

/* Expected packed size from the header comment in packed.h. */
static size_t expected_size(const uint32_t *words) {
  uint32_t opcode = words[0] & 255, type = (words[0] >> 8) & 255;
  uint32_t count = words[0] >> 16, largest = 0, i;
  const uint32_t *args = words + 1;
  size_t width;
  if (count == ZXP_EXTENDED_COUNT) {
    count = words[1];
    args = words + 2;
  }
  for (i = 0; i < count; i++) {
    largest = args[i] > largest ? args[i] : largest;
  }
  width = largest < 256 ? 1 : largest < 65536 ? 2 : 4;
  return 2 + (opcode >= 128 || type >= 32 ? 2 : 0) +
         (count >= 3 ? leb_size(count) : 0) + count * width;
}

static size_t make_instruction(uint32_t *words, uint32_t opcode, uint32_t type,
                               uint32_t count) {
  size_t at = 1;
  words[0] = opcode | type << 8 |
             (count >= ZXP_EXTENDED_COUNT ? ZXP_EXTENDED_COUNT : count) << 16;
  if (count >= ZXP_EXTENDED_COUNT) {
    words[1] = count;
    at = 2;
  }
  return at;
}

/* Decode a prefix placed at the very end of an exact allocation, so that any read
   past `length` leaves the allocation (caught under AddressSanitizer). */
static ZxpStatus decode_exact(const unsigned char *bytes, size_t length,
                              unsigned char *arena, size_t arena_size, size_t *consumed,
                              uint32_t *out, size_t capacity, size_t *written) {
  unsigned char *start = arena + arena_size - length;
  if (length) {
    memcpy(start, bytes, length);
  }
  return zxp_decode_one(start, length, consumed, out, capacity, written);
}

static unsigned char *scratch_packed, *scratch_ordinary, *scratch_arena;
static uint32_t *scratch_words;
static size_t scratch_bytes, scratch_word_capacity;

static void reserve_scratch(size_t words) {
  if (words <= scratch_word_capacity) {
    return;
  }
  free(scratch_packed);
  free(scratch_ordinary);
  free(scratch_arena);
  free(scratch_words);
  scratch_word_capacity = words;
  scratch_bytes = 8 * words + 16;
  scratch_packed = allocate(scratch_bytes);
  scratch_ordinary = allocate(scratch_bytes);
  scratch_arena = allocate(scratch_bytes);
  scratch_words = allocate(scratch_word_capacity * sizeof(uint32_t));
}

/* Encode, decode and truncate one ordinary instruction of `total` words. Returns
   the packed size. */
static size_t round_trip(const uint32_t *words, size_t total) {
  size_t used, written, consumed, decoded, cut, i, near = 64;
  ZxpStatus status;
  unsigned char *packed, *ordinary;
  uint32_t *back;

  reserve_scratch(total + 2);
  packed = scratch_packed;
  ordinary = scratch_ordinary;
  back = scratch_words;

  status = zxp_encode_one(words, total, &used, packed, scratch_bytes, &written);
  CHECK(status == ZXP_OK && used == total);
  CHECK(written == expected_size(words));
  CHECK(written <= zxp_packed_bound(4 * total));
  CHECK(zxp_encode_one(words, total, &used, packed + written, written - 1, &cut) ==
            ZXP_OUTPUT_FULL &&
        used == 0 && cut == 0);
  for (cut = 0; cut < total; cut += cut < 4 ? 1 : total / 8 + 1) {
    CHECK(zxp_encode_one(words, cut, &used, packed + written, scratch_bytes - written,
                         &i) == ZXP_TRUNCATED_WORDS);
  }

  /* Exact length, an over-long input and an exact allocation all stop at the end. */
  status = decode_exact(packed, written, scratch_arena, scratch_bytes, &consumed, back,
                        total, &decoded);
  CHECK(status == ZXP_OK && consumed == written && decoded == total);
  CHECK(memcmp(back, words, total * sizeof(uint32_t)) == 0);
  packed[written] = 0xa5;
  status = zxp_decode_one(packed, written + 1, &consumed, back, total + 2, &decoded);
  CHECK(status == ZXP_OK && consumed == written && decoded == total);
  CHECK(zxp_decode_one(packed, written, &consumed, back, total - 1, &decoded) ==
            ZXP_OUTPUT_FULL &&
        consumed == 0 && decoded == 0);

  /* Every truncation point fails as truncation and reports nothing consumed. */
  for (cut = 0; cut < written; cut++) {
    if (cut < near || written - cut <= near || written <= 256) {
      status = decode_exact(packed, cut, scratch_arena, scratch_bytes, &consumed, back,
                            total, &decoded);
    } else {
      status = zxp_decode_one(packed, cut, &consumed, back, total, &decoded);
    }
    CHECK(is_truncation(status) && consumed == 0 && decoded == 0);
    checks++;
  }

  /* The ordinary bytes walk and load to the same words and fail on every cut. */
  for (i = 0; i < total; i++) {
    store32(ordinary + 4 * i, words[i]);
  }
  CHECK(zxp_walk_block(ordinary, 4 * total, 1, &consumed) == ZXP_OK &&
        consumed == 4 * total);
  CHECK(zxp_load_block(ordinary, 4 * total, 1, &consumed, back, total, &decoded) ==
            ZXP_OK &&
        consumed == 4 * total && decoded == total);
  CHECK(memcmp(back, words, total * sizeof(uint32_t)) == 0);
  CHECK(zxp_load_block(ordinary, 4 * total, 1, &consumed, back, total - 1, &decoded) ==
        ZXP_OUTPUT_FULL);
  for (cut = 0; cut < 4 * total; cut++) {
    CHECK(zxp_walk_block(ordinary, cut, 1, &consumed) == ZXP_TRUNCATED_WORDS &&
          consumed == 0);
    CHECK(zxp_load_block(ordinary, cut, 1, &consumed, back, total, &decoded) ==
              ZXP_TRUNCATED_WORDS &&
          consumed == 0 && decoded == 0);
    checks++;
  }
  checks++;
  return written;
}

static void check_add(void) {
  static const uint32_t add[3] = {0x0002040cu, 0, 1};
  static const uint32_t text[2] = {0x00010902u, 7};
  unsigned char out[16];
  size_t used, written;
  /* add.i32 v0, v1: opcode 12, type 4 (i32), operands 0 and 1. */
  CHECK(zxp_encode_one(add, 3, &used, out, sizeof out, &written) == ZXP_OK);
  CHECK(written == 4 && memcmp(out, "\x0c\x82\x00\x01", 4) == 0);
  CHECK(round_trip(add, 3) == 4);
  CHECK(zxp_encode_one(text, 2, &used, out, sizeof out, &written) == ZXP_OK);
  CHECK(written == 3 && memcmp(out, "\x82\x44\x07", 3) == 0);
  printf("add.i32 v0,v1: 12 ordinary bytes -> 4 packed bytes 0c 82 00 01\n");
}

static unsigned long long check_boundaries(void) {
  static const uint32_t counts[] = {0,     1,     2,     3,     4,       127,
                                    128,   129,   16382, 16383, 16384,   65534,
                                    65535, 65536, 65537, 70000, 2097151, 2097152};
  static const uint32_t values[] = {0, 127, 128, 255, 256, 65535, 65536, 0xffffffffu};
  static const uint32_t kinds[][2] = {{0, 0},    {127, 31}, {128, 0},  {0, 32},
                                      {128, 31}, {127, 32}, {255, 255}};
  unsigned long long cases = 0;
  size_t c, v, k, at, total;
  uint32_t *words = allocate((2097152 + 2) * sizeof(uint32_t));

  for (c = 0; c < sizeof counts / sizeof counts[0]; c++) {
    for (k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
      /* The largest counts keep one short and one escaped header. */
      if (counts[c] > 70000 && k != 1 && k != 6) {
        continue;
      }
      for (v = 0; v < sizeof values / sizeof values[0]; v++) {
        if (counts[c] == 0 && v > 0) {
          break;
        }
        at = make_instruction(words, kinds[k][0], kinds[k][1], counts[c]);
        total = at + counts[c];
        memset(words + at, 0, counts[c] * sizeof(uint32_t));
        if (counts[c]) {
          words[total - 1] = values[v];
        }
        round_trip(words, total);
        cases++;
      }
    }
  }
  free(words);
  return cases;
}

typedef struct {
  const char *bytes;
  size_t length;
  ZxpStatus status;
  size_t consumed;
} Malformed;

/* Hand-written cases with one exact expected status each. Returns the number of
   rejections and stores the number of valid controls. */
static unsigned long long check_malformed(unsigned long long *controls) {
  static const Malformed cases[] = {
      {"", 0, ZXP_TRUNCATED_HEADER, 0},
      {"\x0c", 1, ZXP_TRUNCATED_HEADER, 0},
      {"\x03\x30\x80\x00", 4, ZXP_ESCAPE_BAD_WIDTH, 0},
      {"\x04\x30\x80\x00", 4, ZXP_ESCAPE_RESERVED_BITS, 0},
      {"\x00\x38\x80\x00", 4, ZXP_ESCAPE_RESERVED_BITS, 0},
      {"\x00\x30\x7f\x1f", 4, ZXP_ESCAPE_NONCANONICAL, 0},
      {"\x00\x30", 2, ZXP_TRUNCATED_ESCAPE, 0},
      {"\x00\x30\x80", 3, ZXP_TRUNCATED_ESCAPE, 0},
      {"\x00\x30\x80\x00", 4, ZXP_OK, 4},
      {"\x00\x70\x00\x20\x05", 5, ZXP_OK, 5},
      {"\x00\xc0", 2, ZXP_TRUNCATED_COUNT, 0},
      {"\x00\xc0\x80", 3, ZXP_TRUNCATED_COUNT, 0},
      {"\x00\xc0\x00", 3, ZXP_NONCANONICAL_COUNT, 0},
      {"\x00\xc0\x02\x00\x00", 5, ZXP_NONCANONICAL_COUNT, 0},
      {"\x00\xc0\x83\x00\x00\x00\x00", 7, ZXP_NONCANONICAL_COUNT, 0},
      {"\x00\xc0\x80\x80\x80\x80\x00", 7, ZXP_NONCANONICAL_COUNT, 0},
      {"\x00\xc0\xff\xff\xff\xff\x10", 7, ZXP_COUNT_OVERFLOW, 0},
      {"\x00\xc0\x80\x80\x80\x80\x80\x00", 8, ZXP_COUNT_OVERFLOW, 0},
      {"\x00\xc0\xff\xff\xff\xff\x0f\x00", 8, ZXP_TRUNCATED_OPERANDS, 0},
      {"\x00\xc0\x80\x80\x80\x80\x01", 7, ZXP_TRUNCATED_OPERANDS, 0},
      {"\x00\xc0\x03\x01\x02", 5, ZXP_TRUNCATED_OPERANDS, 0},
      {"\x00\xc0\x03\x01\x02\x03", 6, ZXP_OK, 6},
      {"\x0c\x52\x05\x00", 4, ZXP_NONCANONICAL_WIDTH, 0},
      {"\x0c\x62\xff\xff\x00\x00", 6, ZXP_NONCANONICAL_WIDTH, 0},
      {"\x0c\x12", 2, ZXP_NONCANONICAL_WIDTH, 0},
      {"\x02\x30\x80\x00", 4, ZXP_NONCANONICAL_WIDTH, 0},
      {"\x0c\x92\xff\x00\x00\x01", 6, ZXP_OK, 6},
      {"\x0c\x82\x00\x01", 4, ZXP_OK, 4},
  };
  uint32_t out[8];
  unsigned char exact[16];
  size_t i, consumed, written, used;
  unsigned long long count = 0;
  ZxpStatus status;
  static const uint32_t extended[2] = {0xffff000cu, 65534};
  static const uint32_t short_operands[3] = {0x0003000cu, 1, 2};
  static const unsigned char two_adds_then_bad[] = {0x0c, 0x82, 0x00, 0x01, 0x0c,
                                                    0x82, 0x02, 0x03, 0x03, 0x30};

  for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    status = decode_exact((const unsigned char *)cases[i].bytes, cases[i].length, exact,
                          sizeof exact, &consumed, out, 8, &written);
    if (status != cases[i].status || consumed != cases[i].consumed) {
      fail("malformed case %lu: expected %s, got %s", (unsigned long)i,
           zxp_status_name(cases[i].status), zxp_status_name(status));
    }
    if (status == ZXP_OK) {
      unsigned char again[16];
      CHECK(zxp_encode_one(out, written, &used, again, sizeof again, &consumed) ==
            ZXP_OK);
      CHECK(consumed == cases[i].length &&
            memcmp(again, cases[i].bytes, cases[i].length) == 0);
      ++*controls;
    } else {
      count++;
    }
  }
  CHECK(zxp_decode_one((const unsigned char *)"\x0c\x82\x00\x01", 4, &consumed, out, 2,
                       &written) == ZXP_OUTPUT_FULL);
  CHECK(zxp_decode_one((const unsigned char *)"\x0c\x82\x00\x01", 4, &consumed, out, 0,
                       &written) == ZXP_OUTPUT_FULL);
  CHECK(zxp_encode_one(extended, 2, &used, exact, sizeof exact, &written) ==
        ZXP_NONCANONICAL_EXTENDED);
  CHECK(zxp_encode_one(short_operands, 3, &used, exact, sizeof exact, &written) ==
        ZXP_TRUNCATED_WORDS);
  store32(exact, extended[0]);
  store32(exact + 4, extended[1]);
  CHECK(zxp_walk_block(exact, 8, 1, &consumed) == ZXP_NONCANONICAL_EXTENDED);
  CHECK(zxp_load_block(exact, 8, 1, &consumed, out, 8, &written) ==
        ZXP_NONCANONICAL_EXTENDED);
  /* A block reports the instructions completed before the failing one. */
  CHECK(zxp_decode_block(two_adds_then_bad, sizeof two_adds_then_bad, 3, &consumed, out,
                         8, &written) == ZXP_ESCAPE_BAD_WIDTH &&
        consumed == 8 && written == 6);
  /* The seven checks above are rejections too. */
  return count + 7;
}

static size_t random_instruction(uint32_t *words, uint32_t largest_count) {
  uint32_t opcode = below(2) ? below(128) : below(256);
  uint32_t type = below(2) ? below(32) : below(256);
  uint32_t roll = below(10000), count, i;
  unsigned bits = below(33);
  size_t at;
  if (roll < 7000) {
    count = below(5);
  } else if (roll < 9000) {
    count = 5 + below(300);
  } else if (roll < 9990) {
    count = 305 + below(3000);
  } else {
    count = 65530 + below(600);
  }
  if (count > largest_count) {
    count = below(largest_count + 1);
  }
  at = make_instruction(words, opcode, type, count);
  for (i = 0; i < count; i++) {
    words[at + i] = random_bits(below(bits + 1));
  }
  return at + count;
}

static unsigned long long fuzz_instructions(unsigned long long iterations) {
  uint32_t *words = allocate(70000 * sizeof(uint32_t));
  unsigned long long i;
  for (i = 0; i < iterations; i++) {
    round_trip(words, random_instruction(words, 66200));
  }
  free(words);
  return iterations;
}

static unsigned long long fuzz_blocks(unsigned long long iterations) {
  enum { MAX_WORDS = 64 * 310 };

  uint32_t *words = allocate(MAX_WORDS * sizeof(uint32_t));
  uint32_t *back = allocate(MAX_WORDS * sizeof(uint32_t));
  unsigned char *packed = allocate(8 * MAX_WORDS);
  unsigned char *ordinary = allocate(4 * MAX_WORDS);
  size_t *ends = allocate(65 * sizeof(size_t)),
         *word_ends = allocate(65 * sizeof(size_t));
  unsigned long long it;
  size_t total, used, written, consumed, decoded, cut, j, k;
  uint32_t count, n;

  for (it = 0; it < iterations; it++) {
    count = 1 + below(64);
    total = 0;
    for (n = 0; n < count; n++) {
      total += random_instruction(words + total, 300);
    }
    CHECK(zxp_encode_block(words, total, count, &used, packed, 8 * MAX_WORDS,
                           &written) == ZXP_OK &&
          used == total);
    CHECK(zxp_decode_block(packed, written, count, &consumed, back, total, &decoded) ==
              ZXP_OK &&
          consumed == written && decoded == total);
    CHECK(memcmp(back, words, total * sizeof(uint32_t)) == 0);
    for (j = 0; j < total; j++) {
      store32(ordinary + 4 * j, words[j]);
    }
    CHECK(zxp_walk_block(ordinary, 4 * total, count, &consumed) == ZXP_OK &&
          consumed == 4 * total);
    CHECK(zxp_load_block(ordinary, 4 * total, count, &consumed, back, total,
                         &decoded) == ZXP_OK &&
          decoded == total && memcmp(back, words, total * sizeof(uint32_t)) == 0);
    /* Instruction ends, for the partial results of truncated blocks. */
    ends[0] = word_ends[0] = 0;
    for (n = 0; n < count; n++) {
      CHECK(zxp_decode_one(packed + ends[n], written - ends[n], &consumed, back, total,
                           &decoded) == ZXP_OK);
      ends[n + 1] = ends[n] + consumed;
      word_ends[n + 1] = word_ends[n] + decoded;
    }
    /* Cuts at, just after and just before every instruction end, plus random
       ones. round_trip already cuts single instructions at every byte. */
    for (j = 0; j < 3 * (size_t)count + 16; j++) {
      size_t end = ends[j / 3 % count];
      cut = j >= 3 * (size_t)count ? below((uint32_t)written)
            : j % 3 == 0           ? end
            : j % 3 == 1           ? end + 1
                                   : ends[j / 3 % count + 1] - 1;
      for (k = 0; ends[k + 1] <= cut; k++) {
      }
      CHECK(is_truncation(
          zxp_decode_block(packed, cut, count, &consumed, back, total, &decoded)));
      CHECK(consumed == ends[k] && decoded == word_ends[k]);
      checks++;
    }
  }
  free(words);
  free(back);
  free(packed);
  free(ordinary);
  free(ends);
  free(word_ends);
  return iterations;
}

/* Random headers over random words: the encoder either rejects them by name or
   the result round-trips. */
static unsigned long long fuzz_words(unsigned long long iterations) {
  enum { WORDS = 80 };

  uint32_t words[WORDS];
  unsigned long long i, accepted = 0;
  size_t j, used, written;
  unsigned char packed[8 * WORDS];
  ZxpStatus status;
  for (i = 0; i < iterations; i++) {
    for (j = 0; j < WORDS; j++) {
      words[j] = random_bits(below(33));
    }
    switch (below(4)) {
    case 0:
      words[0] = (words[0] & 0xffff) | below(WORDS) << 16;
      break;
    case 1:
      words[0] |= 0xffff0000u;
      words[1] = below(2) ? below(70000) : (uint32_t)next64();
      break;
    default:
      words[0] = (uint32_t)next64();
      break;
    }
    status =
        zxp_encode_one(words, 1 + below(WORDS), &used, packed, sizeof packed, &written);
    status_seen[status]++;
    if (status == ZXP_OK) {
      round_trip(words, used);
      accepted++;
    } else {
      CHECK(status == ZXP_TRUNCATED_WORDS || status == ZXP_NONCANONICAL_EXTENDED);
    }
  }
  return accepted;
}

/* Random and mutated byte strings against the bounded decoder. An accepted string
   re-encodes to exactly the bytes consumed. */
static unsigned long long fuzz_bytes(unsigned long long iterations) {
  enum { MAX_BYTES = 48 };

  uint32_t words[64], out[128];
  unsigned char bytes[8 * 400], again[8 * 128];
  unsigned long long i, accepted = 0;
  size_t length, total, written, consumed, used, m, mutations, capacity;
  ZxpStatus status;
  unsigned char *arena = allocate(MAX_BYTES);

  for (i = 0; i < iterations; i++) {
    if (below(2)) {
      length = below(MAX_BYTES + 1);
      for (m = 0; m < length; m++) {
        bytes[m] = (unsigned char)below(256);
      }
    } else {
      total = random_instruction(words, 40);
      CHECK(zxp_encode_one(words, total, &used, bytes, sizeof bytes, &length) ==
            ZXP_OK);
      mutations = 1 + below(3);
      for (m = 0; m < mutations; m++) {
        switch (below(4)) {
        case 0:
          if (length) {
            bytes[below((uint32_t)length)] ^= (unsigned char)(1u << below(8));
          }
          break;
        case 1:
          if (length) {
            bytes[below((uint32_t)length)] = (unsigned char)below(256);
          }
          break;
        case 2:
          length = below((uint32_t)length + 1);
          break;
        default:
          while (length < MAX_BYTES && below(2)) {
            bytes[length++] = (unsigned char)below(256);
          }
          break;
        }
      }
    }
    if (length > MAX_BYTES) {
      length = MAX_BYTES;
    }
    capacity = below(4) ? 128 : below(8);
    status = decode_exact(bytes, length, arena, MAX_BYTES, &consumed, out, capacity,
                          &written);
    status_seen[status]++;
    if (status == ZXP_OK) {
      CHECK(consumed <= length && written <= capacity);
      CHECK(zxp_encode_one(out, written, &used, again, sizeof again, &total) == ZXP_OK);
      CHECK(used == written && total == consumed &&
            memcmp(again, bytes, consumed) == 0);
      accepted++;
    } else {
      CHECK(consumed == 0 && written == 0);
      CHECK(status != ZXP_TRUNCATED_WORDS && status != ZXP_NONCANONICAL_EXTENDED);
    }
    checks++;
  }
  free(arena);
  return accepted;
}

static int selftest(void) {
  unsigned long long boundaries, malformed, controls = 0, words, bytes;
  int s;
  seed_state = UINT64_C(0x5a5830315a583031);
  check_add();
  boundaries = check_boundaries();
  malformed = check_malformed(&controls);
  printf("boundaries: %llu cases, every truncation point rejected\n", boundaries);
  printf("malformed: %llu exact named rejections, %llu valid controls\n", malformed,
         controls);
  printf("fuzz instructions: %llu\n", fuzz_instructions(200000));
  printf("fuzz blocks: %llu\n", fuzz_blocks(20000));
  words = fuzz_words(400000);
  printf("fuzz random words: 400000, %llu accepted\n", words);
  bytes = fuzz_bytes(2000000);
  printf("fuzz bytes: 2000000, %llu accepted\n", bytes);
  printf("statuses:");
  for (s = 0; s <= ZXP_OUTPUT_FULL; s++) {
    printf(" %s=%llu", zxp_status_name((ZxpStatus)s), status_seen[s]);
  }
  printf("\nchecks: %llu, seed 0x5a5830315a583031\n", checks);
  free(scratch_packed);
  free(scratch_ordinary);
  free(scratch_arena);
  free(scratch_words);
  return 0;
}

/* --------------------------------------------------------------- image input */

typedef struct {
  size_t head, code, code_bytes, packed_at, packed_bytes;
  uint32_t count;
} Block;

typedef struct {
  uint32_t offset, size;
  size_t first, blocks;
} Function;

typedef struct {
  const unsigned char *data;
  size_t size, function_count, block_count, largest_block_words;
  Function *functions;
  Block *blocks;
  unsigned char *packed;
  unsigned long long instructions, operands, escapes, extended, ordinary_bytes,
      packed_bytes, padded_bytes;
  /* add.i32 (opcode 12, type 4) by packed size: 4, 6, 10 bytes, other. */
  unsigned long long add_i32[4];
} Image;

static unsigned char *read_input(size_t *size) {
  size_t capacity = 1 << 20, length = 0, got;
  unsigned char *data = allocate(capacity);
  while ((got = fread(data + length, 1, capacity - length, stdin)) > 0) {
    length += got;
    if (length == capacity) {
      unsigned char *grown = realloc(data, capacity * 2);
      if (!grown) {
        fail("out of memory reading input");
      }
      data = grown;
      capacity *= 2;
    }
  }
  if (ferror(stdin)) {
    fail("cannot read input");
  }
  *size = length;
  return data;
}

static void parse_function(Image *image, Function *function, size_t *block_capacity) {
  const unsigned char *base = image->data + function->offset;
  size_t words = function->size / 4, pos = 5, consumed;
  uint32_t blocks, b, params;
  ZxpStatus status;

  if (function->offset % 4 || function->size % 4 || words < 5) {
    fail("function at %lu is not a word-aligned record",
         (unsigned long)function->offset);
  }
  blocks = load32(base + 16);
  function->first = image->block_count;
  function->blocks = blocks;
  for (b = 0; b < blocks; b++) {
    Block *block;
    if (pos >= words || (params = load32(base + 4 * pos)) >= words - pos - 1) {
      fail("block parameters overrun the function at %lu",
           (unsigned long)function->offset);
    }
    if (image->block_count == *block_capacity) {
      Block *grown;
      *block_capacity *= 2;
      grown = realloc(image->blocks, *block_capacity * sizeof(Block));
      if (!grown) {
        fail("out of memory for blocks");
      }
      image->blocks = grown;
    }
    block = &image->blocks[image->block_count++];
    block->head = function->offset + 4 * pos;
    pos += 1 + params;
    block->count = load32(base + 4 * pos);
    pos++;
    if (block->count == 0) {
      fail("empty block in the function at %lu", (unsigned long)function->offset);
    }
    block->code = function->offset + 4 * pos;
    status = zxp_walk_block(base + 4 * pos, 4 * (words - pos), block->count, &consumed);
    if (status != ZXP_OK) {
      fail("function at %lu: %s", (unsigned long)function->offset,
           zxp_status_name(status));
    }
    block->code_bytes = consumed;
    pos += consumed / 4;
    if (consumed / 4 > image->largest_block_words) {
      image->largest_block_words = consumed / 4;
    }
  }
  if (pos != words) {
    fail("incorrect function boundary at %lu", (unsigned long)function->offset);
  }
}

/* Parse one record, check every function like ../storage.py, then encode every
   block and verify that it decodes to the original words. */
static size_t parse_image(const unsigned char *input, size_t length, Image *image) {
  size_t pos = 0, i, last = 0, block_capacity = 1024, at = 0;
  uint32_t *original, *decoded, words;

  memset(image, 0, sizeof *image);
  if (length < 8 || (image->size = load32(input)) > length - 8) {
    fail("truncated image record");
  }
  image->data = input + 4;
  pos = 4 + image->size;
  image->function_count = load32(input + pos);
  pos += 4;
  if (image->function_count > (length - pos) / 8) {
    fail("truncated function table");
  }
  image->functions = allocate(image->function_count * sizeof(Function));
  image->blocks = allocate(block_capacity * sizeof(Block));
  if (image->size < 16 || memcmp(image->data, "ZX01", 4) ||
      load32(image->data + 8) != image->size) {
    fail("record is not a complete ZX01 image");
  }
  for (i = 0; i < image->function_count; i++) {
    Function *function = &image->functions[i];
    function->offset = load32(input + pos + 8 * i);
    function->size = load32(input + pos + 8 * i + 4);
    if (function->offset < last || function->size > image->size - function->offset) {
      fail("invalid function range");
    }
    parse_function(image, function, &block_capacity);
    last = function->offset + function->size;
  }
  pos += 8 * image->function_count;

  original = allocate((image->largest_block_words + 1) * sizeof(uint32_t));
  decoded = allocate((image->largest_block_words + 1) * sizeof(uint32_t));
  for (i = 0; i < image->block_count; i++) {
    at += aligned(zxp_packed_bound(image->blocks[i].code_bytes));
  }
  image->packed = allocate(at);
  at = 0;
  for (i = 0; i < image->block_count; i++) {
    Block *block = &image->blocks[i];
    size_t consumed, written, used, j;
    ZxpStatus status;
    status = zxp_load_block(image->data + block->code, block->code_bytes, block->count,
                            &consumed, original, image->largest_block_words, &written);
    CHECK(status == ZXP_OK && consumed == block->code_bytes);
    words = (uint32_t)written;
    status =
        zxp_encode_block(original, words, block->count, &used, image->packed + at,
                         zxp_packed_bound(block->code_bytes), &block->packed_bytes);
    if (status != ZXP_OK || used != words) {
      fail("block %lu does not encode: %s", (unsigned long)i, zxp_status_name(status));
    }
    block->packed_at = at;
    status = zxp_decode_block(image->packed + at, block->packed_bytes, block->count,
                              &consumed, decoded, image->largest_block_words, &written);
    if (status != ZXP_OK || consumed != block->packed_bytes || written != words ||
        memcmp(decoded, original, words * sizeof(uint32_t))) {
      fail("block %lu does not round-trip: %s", (unsigned long)i,
           zxp_status_name(status));
    }
    for (j = 0; j < words;) {
      uint32_t header = original[j], n = header >> 16;
      size_t skip = 1;
      if (n == ZXP_EXTENDED_COUNT) {
        n = original[j + 1];
        skip = 2;
        image->extended++;
      }
      image->escapes += (header & 255) >= 128 || ((header >> 8) & 255) >= 32;
      image->operands += n;
      if ((header & 0xffff) == 0x040c) {
        uint32_t largest = 0, a;
        size_t size;
        for (a = 0; a < n; a++) {
          largest |= original[j + skip + a];
        }
        size = 2 + (n >= 3 ? leb_size(n) : 0) +
               n * (largest < 256     ? 1u
                    : largest < 65536 ? 2u
                                      : 4u);
        image->add_i32[size == 4 ? 0 : size == 6 ? 1 : size == 10 ? 2 : 3]++;
      }
      j += skip + n;
    }
    image->instructions += block->count;
    image->ordinary_bytes += block->code_bytes;
    image->packed_bytes += block->packed_bytes;
    image->padded_bytes += aligned(block->packed_bytes);
    at += aligned(block->packed_bytes);
  }
  free(original);
  free(decoded);
  return pos;
}

static void free_image(Image *image) {
  free(image->functions);
  free(image->blocks);
  free(image->packed);
}

/* --------------------------------------------------------------------- pack */

/* The same stream as ../storage.py builds for short_header: unchanged bytes around
   each function, a u32 body length before it, block payloads padded to four bytes
   and the total length rewritten at byte 8. */
static unsigned char *pack_stream(const Image *image, size_t *length) {
  size_t capacity = image->size + 4 * image->function_count + image->padded_bytes;
  unsigned char *out = allocate(capacity);
  size_t pos = 0, last = 0, f, b;
  for (f = 0; f < image->function_count; f++) {
    const Function *function = &image->functions[f];
    size_t body;
    memcpy(out + pos, image->data + last, function->offset - last);
    pos += function->offset - last;
    body = pos;
    pos += 4;
    memcpy(out + pos, image->data + function->offset, 20);
    pos += 20;
    for (b = function->first; b < function->first + function->blocks; b++) {
      const Block *block = &image->blocks[b];
      size_t head = block->code - block->head;
      memcpy(out + pos, image->data + block->head, head);
      pos += head;
      memcpy(out + pos, image->packed + block->packed_at, block->packed_bytes);
      pos += block->packed_bytes;
      while (pos & 3) {
        out[pos++] = 0;
      }
    }
    store32(out + body, (uint32_t)(pos - body - 4));
    last = function->offset + function->size;
  }
  memcpy(out + pos, image->data + last, image->size - last);
  pos += image->size - last;
  CHECK(pos <= capacity);
  store32(out + 8, (uint32_t)pos);
  *length = pos;
  return out;
}

/* Rebuild the original image from the packed stream alone, given only the
   original function offsets to locate each record. */
static void unpack_check(const Image *image, const unsigned char *stream,
                         size_t length) {
  unsigned char *out = allocate(image->size);
  uint32_t *words = allocate((image->largest_block_words + 1) * sizeof(uint32_t));
  size_t sp = 0, op = 0, last = 0, f, gap;
  for (f = 0; f < image->function_count; f++) {
    const Function *function = &image->functions[f];
    size_t body_length, bp;
    uint32_t blocks, b;
    gap = function->offset - last;
    CHECK(gap <= length - sp && gap <= image->size - op);
    memcpy(out + op, stream + sp, gap);
    sp += gap;
    op += gap;
    CHECK(length - sp >= 4);
    body_length = load32(stream + sp);
    sp += 4;
    CHECK(body_length >= 20 && body_length <= length - sp && body_length % 4 == 0);
    CHECK(image->size - op >= 20);
    memcpy(out + op, stream + sp, 20);
    blocks = load32(stream + sp + 16);
    op += 20;
    bp = 20;
    for (b = 0; b < blocks; b++) {
      size_t params, head, consumed, written, i;
      uint32_t count;
      ZxpStatus status;
      CHECK(body_length - bp >= 4);
      params = load32(stream + sp + bp);
      CHECK(params < (body_length - bp) / 4);
      head = 4 * (params + 2);
      CHECK(head <= body_length - bp && head <= image->size - op);
      memcpy(out + op, stream + sp + bp, head);
      count = load32(stream + sp + bp + head - 4);
      bp += head;
      op += head;
      status = zxp_decode_block(stream + sp + bp, body_length - bp, count, &consumed,
                                words, image->largest_block_words, &written);
      if (status != ZXP_OK) {
        fail("unpack: function %lu block %lu: %s", (unsigned long)f, (unsigned long)b,
             zxp_status_name(status));
      }
      CHECK(4 * written <= image->size - op);
      for (i = 0; i < written; i++) {
        store32(out + op + 4 * i, words[i]);
      }
      op += 4 * written;
      bp += consumed;
      while (bp & 3) {
        CHECK(bp < body_length && stream[sp + bp] == 0);
        bp++;
      }
    }
    CHECK(bp == body_length);
    sp += body_length;
    last = function->offset + function->size;
    CHECK(op == last);
  }
  CHECK(length - sp == image->size - op);
  memcpy(out + op, stream + sp, length - sp);
  store32(out + 8, (uint32_t)image->size);
  if (memcmp(out, image->data, image->size)) {
    fail("unpacked stream differs from the original image");
  }
  free(out);
  free(words);
}

static int pack(void) {
  size_t length, used, stream_length;
  unsigned char *input = read_input(&length), *stream;
  Image image;
  used = parse_image(input, length, &image);
  if (used != length) {
    fail("pack takes exactly one image record");
  }
  stream = pack_stream(&image, &stream_length);
  unpack_check(&image, stream, stream_length);
  if (fwrite(stream, 1, stream_length, stdout) != stream_length || fflush(stdout)) {
    fail("cannot write the packed stream");
  }
  free(stream);
  free_image(&image);
  free(input);
  return 0;
}

/* --------------------------------------------------------------------- time */

static uint64_t now(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t)) {
    fail("clock_gettime failed");
  }
  return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

enum { WALK, LOAD, PACKED, VARIANTS };

static const char *const variant_names[VARIANTS] = {"walk", "load", "packed"};

/* One pass decodes every block of the image once. The sum keeps the work live and
   must agree between the load and the packed decode. */
static uint64_t pass(const Image *image, int variant, uint32_t *out) {
  uint64_t sum = 0;
  size_t i, consumed, written;
  ZxpStatus status = ZXP_OK;
  for (i = 0; i < image->block_count; i++) {
    const Block *block = &image->blocks[i];
    switch (variant) {
    case WALK:
      status = zxp_walk_block(image->data + block->code, block->code_bytes,
                              block->count, &consumed);
      sum += consumed;
      break;
    case LOAD:
      status =
          zxp_load_block(image->data + block->code, block->code_bytes, block->count,
                         &consumed, out, image->largest_block_words, &written);
      sum += written + out[written - 1];
      break;
    default:
      status = zxp_decode_block(image->packed + block->packed_at, block->packed_bytes,
                                block->count, &consumed, out,
                                image->largest_block_words, &written);
      sum += written + out[written - 1];
      break;
    }
    if (status != ZXP_OK) {
      fail("timed pass failed: %s", zxp_status_name(status));
    }
  }
  return sum;
}

static int time_images(int argc, char **argv) {
  long runs = argc > 2 ? strtol(argv[2], NULL, 10) : 0;
  unsigned long long target = argc > 3 ? strtoull(argv[3], NULL, 10) : 2000000;
  size_t length, pos = 0, count = 0, capacity = 8, i, largest = 0;
  unsigned char *input = read_input(&length);
  Image *images = allocate(capacity * sizeof(Image));
  unsigned long long *inner, *samples;
  uint32_t *out;
  long round;
  int v;

  if (runs < 0 || target < 1) {
    fail("usage: bench time RUNS [PER_SAMPLE]");
  }
  while (pos < length) {
    if (count == capacity) {
      Image *grown = realloc(images, 2 * capacity * sizeof(Image));
      if (!grown) {
        fail("out of memory for images");
      }
      images = grown;
      capacity *= 2;
    }
    pos += parse_image(input + pos, length - pos, &images[count]);
    if (images[count].largest_block_words > largest) {
      largest = images[count].largest_block_words;
    }
    count++;
  }
  out = allocate((largest + 1) * sizeof(uint32_t));
  inner = allocate(count * sizeof(unsigned long long));
  samples =
      allocate(count * VARIANTS * (size_t)(runs + 1) * sizeof(unsigned long long));
  for (i = 0; i < count; i++) {
    if (images[i].instructions == 0) {
      fail("image %lu has no instructions to time", (unsigned long)i);
    }
    inner[i] = (target + images[i].instructions - 1) / images[i].instructions;
    CHECK(pass(&images[i], LOAD, out) == pass(&images[i], PACKED, out));
  }
  /* Two untimed rounds, then rotate the variant order each round. RUNS 0 only
     reports the counts. */
  for (round = runs ? -2 : 0; round < runs; round++) {
    for (i = 0; i < count; i++) {
      uint64_t sums[VARIANTS];
      for (v = 0; v < VARIANTS; v++) {
        int variant = (int)((v + (round < 0 ? 0 : round)) % VARIANTS);
        unsigned long long k;
        uint64_t sum = 0, start = now(), elapsed;
        for (k = 0; k < inner[i]; k++) {
          sum += pass(&images[i], variant, out);
        }
        elapsed = now() - start;
        sums[variant] = sum;
        if (round >= 0) {
          samples[(i * VARIANTS + (size_t)variant) * (size_t)runs + (size_t)round] =
              elapsed;
        }
      }
      CHECK(sums[LOAD] == sums[PACKED]);
    }
  }
  printf("{\"clock\":\"CLOCK_MONOTONIC\",\"runs\":%ld,\"target\":%llu,\"images\":[",
         runs, target);
  for (i = 0; i < count; i++) {
    const Image *image = &images[i];
    printf("%s{\"bytes\":%lu,\"functions\":%lu,\"blocks\":%lu,\"instructions\":%llu,"
           "\"operands\":%llu,\"escapes\":%llu,\"extended\":%llu,"
           "\"ordinary_instruction_bytes\":%llu,\"packed_instruction_bytes\":%llu,"
           "\"packed_padded_bytes\":%llu,\"add_i32\":[%llu,%llu,%llu,%llu],"
           "\"inner\":%llu,\"ns\":{",
           i ? "," : "", (unsigned long)image->size,
           (unsigned long)image->function_count, (unsigned long)image->block_count,
           image->instructions, image->operands, image->escapes, image->extended,
           image->ordinary_bytes, image->packed_bytes, image->padded_bytes,
           image->add_i32[0], image->add_i32[1], image->add_i32[2], image->add_i32[3],
           inner[i]);
    for (v = 0; v < VARIANTS; v++) {
      printf("%s\"%s\":[", v ? "," : "", variant_names[v]);
      for (round = 0; round < runs; round++) {
        printf("%s%llu", round ? "," : "",
               samples[(i * VARIANTS + (size_t)v) * (size_t)runs + (size_t)round]);
      }
      printf("]");
    }
    printf("}}");
  }
  printf("]}\n");
  for (i = 0; i < count; i++) {
    free_image(&images[i]);
  }
  free(images);
  free(inner);
  free(samples);
  free(out);
  free(input);
  return 0;
}

int main(int argc, char **argv) {
  if (argc >= 2 && strcmp(argv[1], "selftest") == 0) {
    return selftest();
  }
  if (argc == 2 && strcmp(argv[1], "pack") == 0) {
    return pack();
  }
  if (argc >= 3 && strcmp(argv[1], "time") == 0) {
    return time_images(argc, argv);
  }
  fputs("usage: bench selftest | bench pack | bench time RUNS [PER_SAMPLE]\n", stderr);
  return 2;
}
