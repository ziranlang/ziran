/* Small programs that spend their time in compiled code. The name of one is the argument.
 * Each prints a checksum, which must be the same with every compiler. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t seed = 42;

static uint32_t next_random(void) {
  seed ^= seed << 13;
  seed ^= seed >> 17;
  seed ^= seed << 5;
  return seed;
}

typedef struct {
  double x, y, z, vx, vy, vz, mass;
} Body;

static double nbody(void) {
  Body bodies[5];
  for (int i = 0; i < 5; i++) {
    Body body = {i * 3.1 + 1, i * 1.7 - 2, i * 0.9, 0.01 * i, 0.02, -0.01 * i, 1.0 / (i + 1)};
    bodies[i] = body;
  }
  for (int step = 0; step < 3600000; step++) {
    for (int i = 0; i < 5; i++) {
      Body *a = &bodies[i];
      for (int j = i + 1; j < 5; j++) {
        Body *b = &bodies[j];
        double dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;
        double square = dx * dx + dy * dy + dz * dz + 0.01;
        double scale = 0.001 / (square * sqrt(square));
        a->vx -= dx * b->mass * scale;
        a->vy -= dy * b->mass * scale;
        a->vz -= dz * b->mass * scale;
        b->vx += dx * a->mass * scale;
        b->vy += dy * a->mass * scale;
        b->vz += dz * a->mass * scale;
      }
    }
    for (int i = 0; i < 5; i++) {
      bodies[i].x += 0.001 * bodies[i].vx;
      bodies[i].y += 0.001 * bodies[i].vy;
      bodies[i].z += 0.001 * bodies[i].vz;
    }
  }
  return bodies[0].x + bodies[1].y + bodies[2].z;
}

static double mandelbrot(void) {
  long total = 0;
  for (int row = 0; row < 1000; row++) {
    for (int column = 0; column < 1000; column++) {
      double cr = column / 500.0 - 1.5, ci = row / 500.0 - 1.0, r = 0, i = 0;
      int count = 0;
      while (count < 200 && r * r + i * i < 4) {
        double old = r;
        r = r * r - i * i + cr;
        i = 2 * old * i + ci;
        count++;
      }
      total += count;
    }
  }
  return (double)total;
}

enum { SIDE = 320 };

static double matrix(void) {
  static double a[SIDE][SIDE], b[SIDE][SIDE], c[SIDE][SIDE];
  for (int i = 0; i < SIDE; i++) {
    for (int j = 0; j < SIDE; j++) {
      a[i][j] = i % 17 + j;
      b[i][j] = i - j % 13;
    }
  }
  for (int round = 0; round < 24; round++) {
    for (int i = 0; i < SIDE; i++) {
      for (int k = 0; k < SIDE; k++) {
        double factor = a[i][k];
        for (int j = 0; j < SIDE; j++) c[i][j] += factor * b[k][j];
      }
    }
  }
  double sum = 0;
  for (int i = 0; i < SIDE; i++) sum += c[i][i];
  return sum;
}

static double sieve(void) {
  enum { LIMIT = 3000000 };
  unsigned char *composite = malloc(LIMIT);
  long found = 0;
  for (int round = 0; round < 30; round++) {
    memset(composite, 0, LIMIT);
    for (int i = 2; i < LIMIT; i++) {
      if (composite[i]) continue;
      found++;
      for (long j = (long)i * i; j < LIMIT; j += i) composite[j] = 1;
    }
  }
  free(composite);
  return (double)found;
}

static void quicksort(int32_t *values, long low, long high) {
  while (low < high) {
    int32_t middle = values[low + (high - low) / 2];
    long i = low, j = high;
    while (i <= j) {
      while (values[i] < middle) i++;
      while (values[j] > middle) j--;
      if (i > j) break;
      int32_t held = values[i];
      values[i++] = values[j];
      values[j--] = held;
    }
    if (j - low < high - i) {
      quicksort(values, low, j);
      low = i;
    } else {
      quicksort(values, i, high);
      high = j;
    }
  }
}

static double sort(void) {
  enum { COUNT = 2500000 };
  int32_t *values = malloc(COUNT * sizeof *values);
  for (long i = 0; i < COUNT; i++) values[i] = (int32_t)next_random();
  quicksort(values, 0, COUNT - 1);
  double sum = 0;
  for (long i = 0; i < COUNT; i += 1000) sum += (double)values[i] * (double)(i % 7 + 1);
  free(values);
  return sum;
}

typedef struct Word {
  struct Word *next;
  uint32_t count;
  char text[12];
} Word;

static double words(void) {
  enum { SLOTS = 65536 };
  Word **table = calloc(SLOTS, sizeof *table);
  uint32_t most = 0, different = 0;
  for (long i = 0; i < 2500000; i++) {
    char text[12];
    uint32_t number = next_random() % 100000, hash = 2166136261u;
    int length = 0;
    do {
      text[length++] = (char)('a' + number % 26);
      number /= 26;
    } while (number);
    text[length] = 0;
    for (int j = 0; j < length; j++) hash = (hash ^ (unsigned char)text[j]) * 16777619u;
    Word **slot = &table[hash % SLOTS];
    Word *word = *slot;
    while (word && strcmp(word->text, text) != 0) word = word->next;
    if (!word) {
      word = malloc(sizeof *word);
      memcpy(word->text, text, sizeof text);
      word->count = 0;
      word->next = *slot;
      *slot = word;
      different++;
    }
    if (++word->count > most) most = word->count;
  }
  for (int i = 0; i < SLOTS; i++) {
    while (table[i]) {
      Word *next = table[i]->next;
      free(table[i]);
      table[i] = next;
    }
  }
  free(table);
  return different * 1000.0 + most;
}

static uint32_t rotate(uint32_t value, int count) { return value << count | value >> (32 - count); }

static double bits(void) {
  uint32_t state[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  for (uint32_t i = 0; i < 160000000; i++) {
    uint32_t a = state[i & 7], b = state[(i + 3) & 7];
    a += rotate(b, 7) ^ (b >> 3);
    a = rotate(a, 13) + (a & ~b) + i;
    state[i & 7] = a;
  }
  return state[0] ^ state[5];
}

/* An interpreter's loop: a switch over instructions, as in Ziran's own runner. */
static double machine(void) {
  static const unsigned char code[] = {0, 1, 2, 3, 4, 1, 5, 2, 6, 3, 7};
  uint64_t a = 1, b = 7, c = 0, steps = 0;
  for (int at = 0;; at++) {
    steps++;
    switch (code[at]) {
    case 0: a += b; break;
    case 1: b ^= a >> 3; break;
    case 2: a = a * 31 + 7; break;
    case 3: c += a & 255; break;
    case 4: if (a & 1) c++; break;
    case 5: b += c; break;
    case 6: a -= b << 2; break;
    default:
      if (steps > 330000000) return (double)(c % 1000003);
      at = -1;
    }
  }
}

int main(int argc, char **argv) {
  static const struct {
    const char *name;
    double (*run)(void);
  } programs[] = {{"nbody", nbody}, {"mandelbrot", mandelbrot}, {"matrix", matrix},
                  {"sieve", sieve}, {"sort", sort}, {"words", words},
                  {"bits", bits}, {"machine", machine}};
  for (size_t i = 0; argc > 1 && i < sizeof programs / sizeof *programs; i++) {
    if (strcmp(argv[1], programs[i].name) == 0) {
      printf("%.12g\n", programs[i].run());
      return 0;
    }
  }
  return 2;
}
