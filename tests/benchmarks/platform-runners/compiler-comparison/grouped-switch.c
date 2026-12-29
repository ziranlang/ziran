/* Adjacent case labels share a destination. Check both sides of every run. */
static int group(unsigned x) {
  switch (x) {
  case 0: case 1: case 2: case 3: return 1;
  case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 13:
  case 14: case 15: case 16: case 17: case 18: case 19: case 20: case 21: return 2;
  case 23: case 22: return 3;
  case 25: case 26: x += 2; /* fall through */
  case 27: case 28: case 29: return (int)x;
  case 30: case 31: case 32: return 4;
  case 0xfffffffdU: case 0xfffffffeU: case 0xffffffffU: return 5;
  default: return 0;
  }
}
static int wide(unsigned long long x) {
  switch (x) {
  case 0xffffffffULL: case 0x100000000ULL: case 0x100000001ULL: return 1;
  case 0xfffffffffffffffdULL: case 0xfffffffffffffffeULL:
  case 0xffffffffffffffffULL: return 2;
  default: return 0;
  }
}
int main(void) {
  for (int i = -5; i < 36; i++) {
    int expected = i < -3 ? 0 : i < 0 ? 5 : i < 4 ? 1 : i < 6 ? 0 : i < 22 ? 2 :
                   i < 24 ? 3 : i == 24 ? 0 : i < 27 ? i + 2 : i < 30 ? i : i < 33 ? 4 : 0;
    if (group((unsigned)i) != expected) return 1;
    if (wide(0x100000000ULL + i) != (i >= -1 && i <= 1)) return 2;
    if (wide((unsigned long long)i) != (i >= -3 && i < 0 ? 2 : 0)) return 3;
  }
  return 0;
}
