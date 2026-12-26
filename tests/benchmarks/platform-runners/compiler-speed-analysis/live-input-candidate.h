/* Experimental portable bit-parallel classification of block inputs. */
#include <stdint.h>
#include <stddef.h>

static unsigned input_bit(uint32_t bits) {
#if defined(__GNUC__) || defined(__clang__)
  return (unsigned)__builtin_ctz(bits);
#else
  unsigned bit = 0;
  while (!(bits & 1)) {
    bits >>= 1;
    ++bit;
  }
  return bit;
#endif
}

static void classify_inputs(uint32_t registers, uint32_t count, size_t width,
                            const uint32_t *live, const uint32_t *defined,
                            const uint32_t *last, const uint32_t *named,
                            uint32_t *spill, uint32_t *flow) {
  for (size_t w = 0; w < width; ++w) {
    uint32_t candidates = 0;
    for (unsigned k = 0; k < 32 && w * 32 + k < registers; ++k) {
      size_t i = w * 32 + k;
      if (!named[i] && spill[i] != UINT32_MAX) {
        candidates |= UINT32_C(1) << k;
      }
    }
    uint32_t eligible = candidates;
    uint32_t once = 0, multiple = 0, ones = 0, twos = 0, fours = 0;
    uint32_t first[32] = {0};
    for (uint32_t b = 1; candidates && b <= count; ++b) {
      size_t at = b * width + w;
      uint32_t defs = defined[at] & candidates;
      multiple |= once & defs;
      once |= defs;
      /* Counts saturate at five. Three bit planes count all 32 registers
       * in parallel; only a first observation needs a per-register store. */
      uint32_t reads = live[at] & candidates & ~(fours & ones);
      uint32_t fresh = reads & ~(ones | twos | fours);
      while (fresh) {
        first[input_bit(fresh)] = b;
        fresh &= fresh - 1;
      }
      uint32_t carry = ones & reads;
      ones ^= reads;
      uint32_t carry2 = twos & carry;
      twos ^= carry;
      fours |= carry2;
      candidates &= ~(multiple & fours & ones);
    }
    uint32_t shared = once & ~multiple & (twos | fours);
    uint32_t argument = (ones | twos | fours) & ~(fours & ones);
    while (eligible) {
      unsigned k = input_bit(eligible);
      uint32_t mask = UINT32_C(1) << k;
      size_t i = w * 32 + k;
      if ((shared & mask) && last[i] < first[k]) {
        flow[i] = 2;
        spill[i] = UINT32_MAX;
      } else if (argument & mask) {
        flow[i] = 1;
        spill[i] = UINT32_MAX;
      }
      eligible &= eligible - 1;
    }
  }
}
