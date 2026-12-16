/* Freestanding ABI checks for the fixture under qemu-aarch64. The harness
 * passes the function IDs from the inspector as compile-time aliases. */
typedef double Scalar(double, double);
extern Scalar poly, delta;
extern double difference(Scalar *, double, double);
extern double apply(Scalar *, double, double);
extern double sum(const unsigned char *, unsigned long, double, unsigned char *);

static int check(void) {
  if (poly(2, 3) != 90 || delta(2, 7) != 5 || delta(7, 2) != 5 ||
      difference(poly, 2, 3) != -42 || apply(delta, 4, 9) != 5 ||
      apply(poly, 2, 3) != 90) {
    return 1;
  }
  double nan = __builtin_nan("");
  if (!__builtin_isnan(delta(nan, 1)) || !__builtin_signbit(delta(-0.0, 0.0))) {
    return 2;
  }
  unsigned char bytes[] = {0, 3, 7, 255};
  unsigned char failed = 0;
  if (sum(bytes + 1, 3, 3, &failed) != 265 || sum(bytes, 0, 0, &failed) || failed) {
    return 3;
  }
  bytes[3] = 4;
  if (sum(bytes + 1, 3, 3, &failed) != 14 || failed) {
    return 4;
  }
  sum(bytes + 1, 3, 4, &failed);
  return failed == 1 ? 0 : 5;
}

void _start(void) {
  register long status __asm__("x0") = check();
  register long exit_call __asm__("x8") = 93;
  __asm__ volatile("svc 0" : : "r"(status), "r"(exit_call) : "memory");
  __builtin_unreachable();
}
