/* fread and fwrite on plain, buffered, append and one-way files. Compare with libc:
 * cc tests/compiler/stdio_blocks.c -o build/stdio-blocks, or ziran run. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x)                                                                       \
  do {                                                                                 \
    if (!(x)) {                                                                        \
      printf("FAIL %d %s\n", __LINE__, #x);                                            \
      return 1;                                                                        \
    }                                                                                  \
  } while (0)

int main(void) {
  FILE *f = tmpfile();
  char b[64] = {0};
  CHECK(f);
  CHECK(fwrite("abcdefghij", 1, 10, f) == 10 && ftell(f) == 10);
  rewind(f);
  CHECK(fread(b, 3, 4, f) == 3 && !memcmp(b, "abcdefghij", 10) && feof(f));
  CHECK(fread(b, 1, 1, f) == 0);
  rewind(f);
  CHECK(!feof(f));
  CHECK(fread(b, 1, 10, f) == 10 && !feof(f));
  CHECK(fgetc(f) == EOF && feof(f));
  rewind(f);
  CHECK(fgetc(f) == 'a' && ungetc('Z', f) == 'Z');
  CHECK(fread(b, 1, 4, f) == 4 && !memcmp(b, "Zbcd", 4) && ftell(f) == 4);
  CHECK(!fseek(f, 20, SEEK_SET) && fwrite("XY", 2, 1, f) == 1);
  rewind(f);
  CHECK(fread(b, 1, 64, f) == 22 && !memcmp(b, "abcdefghij\0\0\0\0\0\0\0\0\0\0XY", 22));
  CHECK(!fseek(f, 2, SEEK_SET) && fwrite("--", 1, 2, f) == 2 &&
        !fseek(f, 0, SEEK_END) && ftell(f) == 22);
  rewind(f);
  CHECK(fread(b, 0, 5, f) == 0 && fread(b, 5, 0, f) == 0 && fread(b, 1, 5, f) == 5 &&
        !memcmp(b, "ab--e", 5));
  fclose(f);
  f = fopen("t.bin", "wb");
  CHECK(f && fread(b, 1, 1, f) == 0 && ferror(f));
  clearerr(f);
  CHECK(fwrite("123", 1, 3, f) == 3);
  fclose(f);
  f = fopen("t.bin", "ab");
  CHECK(f && !fseek(f, 0, SEEK_SET) && fwrite("45", 1, 2, f) == 2);
  fclose(f);
  f = fopen("t.bin", "rb");
  CHECK(f && fwrite("9", 1, 1, f) == 0 && ferror(f));
  clearerr(f);
  CHECK(fread(b, 1, 9, f) == 5 && !memcmp(b, "12345", 5));
  fclose(f);
  f = fopen("t.bin", "rb");
  setvbuf(f, NULL, _IOFBF, 3);
  CHECK(fread(b, 1, 9, f) == 5 && !memcmp(b, "12345", 5));
  fclose(f);
  int n = 4000000;
  unsigned char *d = malloc(n), *e = malloc(n);
  for (int i = 0; i < n; i++) {
    d[i] = i * 7 + (i >> 9);
  }
  f = tmpfile();
  CHECK(fwrite(d, 1, n, f) == (size_t)n);
  rewind(f);
  CHECK(fread(e, 1, n, f) == (size_t)n && !memcmp(d, e, n));
  fclose(f);
  puts("PASS stdio blocks");
  return 0;
}
