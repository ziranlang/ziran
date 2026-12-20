/* Benchmark-only compact form of ZX01 instruction records.
   No compiler, reader or runtime accepts it as ZX01, and nothing writes it to a
   .zx file. Self-contained C99: this header needs only <stddef.h> and <stdint.h>.

   ORDINARY ZX01 INSTRUCTION (spec/zx-spec/docs/image.md, unchanged)
     word 0, u32 header: bits 0-7 opcode, bits 8-15 result type,
                         bits 16-31 operand count, or 0xffff for an extended count
     word 1, u32 extended count, only when the header count is 0xffff; must be
                         65,535 or more
     then exactly `count` u32 operand words.
   In an image every word is little-endian. The codec API below takes and returns
   ordinary words as host-order uint32_t values. zxp_walk_block and zxp_load_block
   read the little-endian image bytes directly.

   PACKED INSTRUCTION, format ZXP_FORMAT_VERSION 1
     bytes 0-1, little-endian u16 short header h:
       bits 0-6    opcode (0-127)
       bits 7-11   result type (0-31)
       bits 12-13  width code: 0, 1 or 2 stores every operand in 1, 2 or 4
                   little-endian bytes; 3 is the escape below
       bits 14-15  count code: 0, 1 or 2 is the operand count; 3 means an unsigned
                   LEB128 count follows
     Escape, when bits 12-13 are 3:
       bits 0-1    width code of the operands (0, 1 or 2; 3 is ZXP_ESCAPE_BAD_WIDTH)
       bits 2-11   zero (else ZXP_ESCAPE_RESERVED_BITS)
       bits 14-15  count code, as above
       byte 2      full 8-bit opcode
       byte 3      full 8-bit result type
       Only an opcode of 128 or more or a type of 32 or more may use the escape
       (else ZXP_ESCAPE_NONCANONICAL). It costs two bytes more than h.
     LEB128 count, when the count code is 3: seven bits per byte, low group first,
       bit 7 set on every byte but the last. The value is at least 3, at most
       0xffffffff (else ZXP_COUNT_OVERFLOW), and uses the fewest bytes (no
       trailing zero group), at most five.
     Operands: `count` values, each in the selected width. The width is the
       smallest that holds the largest operand: 1 byte below 256, 2 bytes below
       65,536, else 4 (else ZXP_NONCANONICAL_WIDTH). A count of zero uses width 0.
     There is no padding between instructions. Exactly one byte string encodes
     each ordinary instruction, so decode followed by encode reproduces the input.

   Examples: add.i32 v0, v1 is ordinary 0x0002040c 0 1 (12 bytes) and packed
   0c 82 00 01 (4 bytes). text.const 7 is ordinary 0x00010902 7 (8 bytes) and
   packed 82 44 07 (3 bytes).

   BOUNDS. Decoders never read past `length` and never write past `capacity`
   words. On success `consumed` is the exact number of input bytes used and
   `written` the exact number of words stored. On failure both describe only the
   whole instructions completed before the failing one (zero for the single
   instruction calls); words past `written` may have been overwritten. */
#ifndef ZXP_PACKED_H
#define ZXP_PACKED_H

#include <stddef.h>
#include <stdint.h>

#define ZXP_FORMAT_VERSION 1
#define ZXP_ESCAPE_WIDTH 3u
#define ZXP_EXTENDED_COUNT 0xffffu

/* Every failure has a name. Values are stable within ZXP_FORMAT_VERSION 1. */
typedef enum {
  ZXP_OK = 0,
  ZXP_TRUNCATED_HEADER = 1,       /* fewer than two bytes for the short header */
  ZXP_TRUNCATED_ESCAPE = 2,       /* escape without its opcode and type bytes */
  ZXP_TRUNCATED_COUNT = 3,        /* LEB128 count cut off before its last byte */
  ZXP_TRUNCATED_OPERANDS = 4,     /* fewer bytes than the operand span needs */
  ZXP_ESCAPE_BAD_WIDTH = 5,       /* escape carries width code 3 */
  ZXP_ESCAPE_RESERVED_BITS = 6,   /* escape header bits 2-11 are not zero */
  ZXP_ESCAPE_NONCANONICAL = 7,    /* escape used where the short header fits */
  ZXP_NONCANONICAL_COUNT = 8,     /* LEB128 count below 3 or with a zero last group */
  ZXP_COUNT_OVERFLOW = 9,         /* LEB128 count above 0xffffffff */
  ZXP_NONCANONICAL_WIDTH = 10,    /* operand width wider than the largest operand */
  ZXP_TRUNCATED_WORDS = 11,       /* ordinary instruction runs past the given input */
  ZXP_NONCANONICAL_EXTENDED = 12, /* ordinary extended count below 65,535 */
  ZXP_OUTPUT_FULL = 13            /* output buffer too small */
} ZxpStatus;

/* Stable lowercase name such as "truncated-count", for reports. */
const char *zxp_status_name(ZxpStatus status);

/* Largest packed size for `ordinary_bytes` of ordinary instructions, or 0 on
   overflow. A packed instruction never exceeds twice its ordinary size. */
size_t zxp_packed_bound(size_t ordinary_bytes);

/* Encode one ordinary instruction from `word_count` host-order words. Reports the
   ordinary words used and the packed bytes written. Fails with
   ZXP_TRUNCATED_WORDS, ZXP_NONCANONICAL_EXTENDED or ZXP_OUTPUT_FULL. */
ZxpStatus zxp_encode_one(const uint32_t *words, size_t word_count, size_t *words_used,
                         unsigned char *out, size_t capacity, size_t *written);

/* Encode `count` consecutive ordinary instructions. */
ZxpStatus zxp_encode_block(const uint32_t *words, size_t word_count, uint32_t count,
                           size_t *words_used, unsigned char *out, size_t capacity,
                           size_t *written);

/* Decode one packed instruction of at most `length` bytes into ordinary words.
   Rejects every byte string that zxp_encode_one would not produce. */
ZxpStatus zxp_decode_one(const unsigned char *in, size_t length, size_t *consumed,
                         uint32_t *out, size_t capacity, size_t *written);

/* Decode exactly `count` packed instructions (the block's retained ZX01
   instruction count) from at most `length` bytes. A caller that pads blocks
   checks the bytes after `consumed` itself. */
ZxpStatus zxp_decode_block(const unsigned char *in, size_t length, uint32_t count,
                           size_t *consumed, uint32_t *out, size_t capacity,
                           size_t *written);

/* Baselines over ordinary little-endian image bytes. The walk validates headers,
   extended counts and operand spans in place without copying. The load also
   copies every word to host order and yields the same words as
   zxp_decode_block. Both fail with ZXP_TRUNCATED_WORDS or
   ZXP_NONCANONICAL_EXTENDED; the load also with ZXP_OUTPUT_FULL. */
ZxpStatus zxp_walk_block(const unsigned char *in, size_t length, uint32_t count,
                         size_t *consumed);

ZxpStatus zxp_load_block(const unsigned char *in, size_t length, uint32_t count,
                         size_t *consumed, uint32_t *out, size_t capacity,
                         size_t *written);

#endif
