#include <stddef.h>

/* Independent native C and original Wasm controls for fixture.ts. Compile
 * exactly this workload twice. Neither path uses the ZX graph or the SDK. */
typedef double Scalar(double, double);

static double poly(double x, double y) {
  double t = x * 3 + y;
  return t * t + t;
}

static double delta(double x, double y) {
  return x < y ? y - x : x - y;
}

static double difference(double x, double y) {
  return poly(x, y) - poly(y, x);
}

static double apply(Scalar *f, double x, double y) {
  return f(x, y);
}

static double sum(const unsigned char *bytes, unsigned n) {
  double result = 0;
  for (unsigned i = 0; i < n; ++i) {
    result += bytes[i];
  }
  return result;
}

static double results[7];

double *workload(unsigned calls, unsigned scans) {
  unsigned char bytes[1026];
  for (unsigned i = 0; i < sizeof bytes; ++i) {
    bytes[i] = i % 251;
  }
  unsigned char *slice = bytes + 1;
  results[0] = sum(NULL, 0);
  results[1] = sum(slice, 1024);
  bytes[1024] = 255;
  results[2] = sum(slice, 1024);
  double total = 0;
  for (unsigned i = 0; i < calls; ++i) {
    total +=
        difference(i % 41, i % 11) + delta(i % 19, i % 23) + apply(poly, i % 29, i % 7);
  }
  results[3] = total;
  double checksum = 0;
  for (unsigned i = 0; i < scans; ++i) {
    bytes[1] = i % 251;
    checksum += sum(slice, 1024);
  }
  results[4] = checksum;
  results[5] = poly(2, 3);
  results[6] = apply(delta, 4, 9);
  return results;
}

#ifndef __wasm__
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double milliseconds(void) {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts)) {
    exit(1);
  }
  return ts.tv_sec * 1e3 + ts.tv_nsec * 1e-6;
}

int main(int argc, char **argv) {
  if (argc != 4) {
    return 1;
  }
  unsigned calls = atoi(argv[1]), scans = atoi(argv[2]), rounds = atoi(argv[3]);
  for (unsigned i = 0; i < rounds; i++) {
    double start = milliseconds();
    double *output = workload(calls, scans);
    double elapsed = milliseconds() - start;
    for (unsigned j = 0; j < 7; j++) {
      printf("%.0f\n", output[j]);
    }
    fprintf(stderr, "%.6f\n", elapsed);
  }
  return 0;
}
#endif
