#include <stdio.h>

static void check(unsigned start, unsigned end, unsigned divisor) {
  unsigned sum = 4294967291u, masked = 13u, remainder = 1u;
  double total = 9007199254740992.0;
  unsigned i;
  for (i = start; i < end; ++i) {
    sum += ((i * 65537u - 19u) ^ 37u) | 2u;
  }
  printf("%u %u ", i, sum);
  for (i = start; i < end; ++i) {
    masked = (masked + (i ^ 123u)) & 61423u;
  }
  for (i = start; i < end; ++i) {
    remainder += i % divisor;
  }
  for (i = start; i < end; ++i) {
    total += (double)(i % 16u) * 0.3 - 0.5;
  }
  printf("%u %u %u\n", masked, remainder, (unsigned)(total - 9007199254740992.0));
}

/* Vary both the initial phase and which arm runs at the replay boundary. */
static void branches(unsigned start, unsigned end, unsigned divisor, unsigned target) {
  unsigned sum = 4294967291u;
  unsigned i;
  for (i = start; i < end; ++i) {
    if (i % divisor == target) {
      sum = (sum + i * 7u + 23u) & 4095u;
    } else {
      sum = (sum - (i & 8191u)) & 4095u;
    }
  }
  printf("%u %u ", i, sum);
  for (i = start; i < end; ++i) {
    if ((i & 7u) != target) {
      sum -= i;
    } else {
      sum += i + 13u;
    }
  }
  printf("%u ", sum);
  /* A narrower intermediate mask must not be discarded. */
  for (i = start; i < end; ++i) {
    if (i % divisor == target) {
      sum = (sum + (i & 31u)) & 1023u;
    } else {
      sum = (sum - i) & 1023u;
    }
  }
  printf("%u ", sum);
  for (i = start; i < end; ++i) {
    if (i % divisor != target) {
      sum += i * 3u;
    }
  }
  printf("%u ", sum);
  /* Neither a change in the modulus nor a dependence on the preceding
     accumulator can be reduced as independent contributions. */
  for (i = start; i < end; ++i) {
    if (i % divisor == target) {
      sum = (sum + i) & 255u;
    } else {
      sum = (sum - i) & 65535u;
    }
  }
  printf("%u ", sum);
  for (i = start; i < end; ++i) {
    if (i % divisor == target) {
      sum = sum * 3u + i;
    } else {
      sum -= i;
    }
  }
  printf("%u\n", sum);
}

int main(void) {
  branches(9, 9, 1, 0);
  branches(8, 40, 2, 1);
  branches(7, 40, 3, 2);
  branches(1, 4096, 1, 0);
  branches(3, 4099, 2, 1);
  branches(7, 4104, 13, 4);
  branches(19, 12413, 7, 9);
  branches(4294950000u, 4294967295u, 4294967295u, 4294967294u);
  check(0, 0, 1);
  check(17, 48, 2);
  check(17, 49, 4);
  check(17, 50, 8);
  check(0, 4095, 32);
  check(0, 4096, 7);
  check(0, 4097, 64);
  check(4294950000u, 4294967295u, 3);
  return 0;
}
