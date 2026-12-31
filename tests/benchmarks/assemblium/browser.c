/* Host for the pinned Linux x86-64 Assemblium ABI. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern int dom_init(void *);
extern void dom_free(void *);
extern int html_parse(void *, const void *, size_t);
extern int css_parse_external_sheet(void *, const void *, size_t);
extern void css_apply_document(void *);
extern int png_decode(const void *, size_t, void **, uint32_t *, uint32_t *, size_t *);
extern void mem_free_pages(void *, size_t);

static void require(int ok, const char *action) {
  if (!ok) {
    fprintf(stderr, "Assemblium failed %s\n", action);
    exit(1);
  }
}

static unsigned calls;
#ifdef EMBED_ZX
#include "zx/runtime.h"
#include "zx/ops01.h"
static ZxRuntime *runtime;
/* The compiler exports this typed body with the saved image digest in its
 * name. Its only calls are the two checked byte-stream bindings below. */
extern int browser_entry(unsigned, ZxMemory *, void *) __asm__(BROWSER_ENTRY);
static int entry_io, initialized, word_io, select_io;
static uint32_t scalar_input;
static int result;
static int active;
int browser_rows;
static unsigned char *row;
static size_t emitted;

enum { ROW_BYTES = 128 * 4 };

static void capture(void *host, const char *bytes, size_t length) {
  (void)host;
  if (row) {
    require(length == 1 && emitted < ROW_BYTES, "scanline output");
    row[emitted++] = (unsigned char)bytes[0];
    return;
  }
  require(length == 1 && result == -1, "scalar output");
  result = (unsigned char)bytes[0];
}

/* A second, explicitly measured host for the same compiled image. Only the
 * two byte stream functions change. Keep all decoder arithmetic in ZX. */
static int memory_io;
static unsigned char bytes_in[1 + 2 * ROW_BYTES];
static size_t pending;

/* The pixel binding exchanges full i32 values in the same two host slots.
 * Each residual must be read before the reconstructed pixel overwrites it. */
static int pixels_io, typed_io, fused_io, lanes_io;
uint32_t browser_read_id = UINT32_MAX, browser_write_id = UINT32_MAX;
static const unsigned char *previous;

static enum { SELECT_ROW, RESIDUAL, ABOVE, RECONSTRUCTED } phase;

/* The typed bridge can transport either the original byte stream or whole
 * pixels. Byte calls retain the same bounded input and capture checks. */
uint64_t browser_read_word(void) {
  if (scalar_input) {
    uint32_t input = scalar_input;
    scalar_input = 0;
    return input;
  }
  if (!pixels_io) {
    require(pending != 0, "typed byte input underflow");
    return bytes_in[--pending];
  }
  require(row && emitted < ROW_BYTES && phase != RECONSTRUCTED, "pixel input");
  if (phase == SELECT_ROW) {
    phase = RESIDUAL;
    return lanes_io ? 10 : fused_io ? 5 : 4;
  }
  const unsigned char *src = phase == RESIDUAL ? row : previous;
  phase = phase == RESIDUAL ? ABOVE : RECONSTRUCTED;
  uint32_t pixel = 0;
  if (src) {
    memcpy(&pixel, src + emitted, sizeof pixel);
  }
  return pixel;
}

uint64_t browser_write_word(uint32_t pixel) {
  if (!pixels_io) {
    unsigned char byte = (unsigned char)pixel;
    capture(NULL, (const char *)&byte, 1);
    return byte;
  }
  require(row && phase == RECONSTRUCTED && emitted < ROW_BYTES, "pixel output");
  memcpy(row + emitted, &pixel, sizeof pixel);
  emitted += sizeof pixel;
  phase = RESIDUAL;
  /* The fused loop takes its next residual from the write result. */
  if (fused_io && emitted < ROW_BYTES) {
    memcpy(&pixel, row + emitted, sizeof pixel);
    phase = ABOVE;
  }
  return pixel;
}

static ZxValue read_pixel(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  require(!typed_io && !n, "boxed pixel input");
  return zx_number(browser_read_word());
}

static ZxValue write_pixel(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  require(!typed_io && n == 1 && args[0].type == ZX_NUMBER, "boxed pixel output");
  browser_write_word((uint32_t)args[0].number);
  return args[0];
}

static ZxValue read_byte(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  require(!typed_io && !n && pending, "memory input underflow");
  return zx_number(bytes_in[--pending]);
}

static ZxValue write_byte(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  require(!typed_io && n == 1 && args[0].type == ZX_NUMBER, "memory output argument");
  unsigned char byte = (uint32_t)args[0].number;
  capture(NULL, (const char *)&byte, 1);
  return zx_number(byte);
}

static void bind_memory_io(ZxRuntime *r) {
  unsigned reads = 0, writes = 0;
  for (unsigned i = 0; i < r->program.function_count; i++) {
    ZxFunction *f = &r->program.functions[i];
    char *name = zx_to_utf8(r, r->program.strings[f->name]);
    if (!strcmp(name, "__c_getchar_direct") && !f->arity) {
      f->native = pixels_io ? read_pixel : read_byte;
      if (typed_io) {
        require(f->signature && f->signature[0] == ZX01_I32, "typed stream input");
        browser_read_id = i;
      }
      reads++;
    } else if (!strcmp(name, "__c_putchar_direct") && f->arity == 1) {
      f->native = pixels_io ? write_pixel : write_byte;
      if (typed_io) {
        require(f->signature && f->signature[0] == ZX01_I32 &&
                    f->signature[1] == ZX01_I32,
                "typed stream output");
        browser_write_id = i;
      }
      writes++;
    }
    free(name);
  }
  require(reads == 1 && writes == 1, "memory stream bindings");
  memory_io = 1;
}

static void supply(unsigned char byte) {
  if (memory_io) {
    require(pending < sizeof bytes_in, "memory input overflow");
    bytes_in[pending++] = byte;
  } else {
    require(ungetc(byte, stdin) != EOF, "console input");
  }
}

static int typed_entry(void) {
  ZxMemory *memory = &runtime->memory;
  uint32_t stack = memory->stack;
  int value = browser_entry(128, memory, NULL);
  require(memory->stack == stack, "typed entry stack");
  return value;
}

static void invoke(void) {
  ZxProgram *p = &runtime->program;
  if (entry_io && initialized) {
    require(typed_entry() == 0, "typed entry result");
  } else {
    /* Run the first live block through normal module initialization. That
     * block is part of the warmup decode in every mode. */
    zx_call(runtime, *zx_global(runtime, p->root, p->entry), NULL, 0);
    if (entry_io) {
      require(runtime->memory.globals != NULL, "uninitialized typed entry");
      initialized = 1;
    }
  }
  require(!pending, "unconsumed memory input");
}

/* The pinned RGBA image has four bytes per pixel. Feed the residual and
 * prior scanline in pairs. ZX retains the left and upper-left pixels. */
void browser_row(unsigned char *current, const unsigned char *above, size_t size,
                 unsigned bpp) {
  require(size == ROW_BYTES && bpp == 4 && browser_rows, "RGBA scanline");
  if (pixels_io) {
    previous = above;
    phase = SELECT_ROW;
  } else {
    for (size_t i = size; i-- > 0;) {
      supply(above ? above[i] : 0);
      supply(current[i]);
    }
    supply(3);
  }
  row = current;
  emitted = 0;
  invoke();
  require(emitted == size, "incomplete scanline");
  row = NULL;
  previous = NULL;
  calls++;
}

/* One nonzero selector followed by one or three live operand bytes. The
 * generated body returns the signed i32 directly, including -1 for bad hex. */
static int scalar_word(int kind, int a, int b, int c) {
  scalar_input = (unsigned)(6 + kind) | (uint32_t)(uint8_t)a << 8;
  if (kind == 2) {
    scalar_input |=
        (uint32_t)select_io | (uint32_t)(uint8_t)b << 16 | (uint32_t)(uint8_t)c << 24;
  }
  int value = typed_entry();
  require(!scalar_input && !pending, "scalar input consumption");
  return value;
}

/* Exercise all byte triples outside the timer. Each seed pixel sets left
 * to a. Each probe reconstructs b, so the next seed's left and upper-left
 * match and its predictor is exactly c (also true at the row boundary). */
static void check_paeth(unsigned rotation) {
  unsigned char current[ROW_BYTES], above[ROW_BYTES], expected[ROW_BYTES];
  for (int x = 0; x < 256; x++) {
    for (int y = 0; y < 256; y++) {
      for (int c = 0; c < 256; c++) {
        /* Rotate the lanes so each component independently sees every
         * possible triple. Permute both endpoints to stress cross-lane
         * carries even when adjacent c values differ by only one. */
        int lane = (c + rotation) % 4;
        int seed = (c / 4) * 8 + lane;
        int a = x ^ (85 * lane);
        int b = y ^ (51 * lane);
        int p = a + b - c;
        int da = abs(p - a), db = abs(p - b), dc = abs(p - c);
        int predictor = da <= db && da <= dc ? a : db <= dc ? b : c;
        if (word_io) {
          require(scalar_word(2, a, b, c) == predictor, "scalar Paeth check");
          continue;
        }
        above[seed] = c;
        above[seed + 4] = b;
        current[seed] = a - c;
        current[seed + 4] = b - predictor;
        expected[seed] = a;
        expected[seed + 4] = b;
      }
      if (!word_io) {
        browser_row(current, above, ROW_BYTES, 4);
        require(!memcmp(current, expected, ROW_BYTES), "exhaustive Paeth check");
      }
    }
  }
}

/* Supply each live block's input bytes to the portable console in read order. */
static int scalar_bytes(int kind, int a, int b, int c) {
  if (kind == 2) {
    supply(c);
    supply(b);
  }
  supply(a);
  supply(kind);
  result = -1;
  invoke();
  require(result >= 0, "missing scalar output");
  return kind == 1 && result == 255 ? -1 : result;
}

int browser_scalar(int kind, int a, int b, int c) {
  if (kind == active) {
    calls++;
  }
  return word_io && initialized ? scalar_word(kind, a, b, c)
                                : scalar_bytes(kind, a, b, c);
}

static void check_words(void) {
  for (int kind = 0; kind < 2; kind++) {
    for (int i = 0; i < 256; i++) {
      int expected = scalar_bytes(kind, i, 0, 0);
      require(scalar_word(kind, i, 0, 0) == expected, "scalar tag or hex check");
    }
  }
  check_paeth(0);
  select_io = 1;
  check_paeth(0);
}
#endif

static uint64_t nanos(void) {
  struct timespec t;
  require(clock_gettime(CLOCK_MONOTONIC, &t) == 0, "clock");
  return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static unsigned char *input(const char *path, size_t *length) {
  FILE *f = fopen(path, "rb");
  require(f && !fseek(f, 0, SEEK_END), path);
  long n = ftell(f);
  require(n > 0 && n < 1000000, path);
  rewind(f);
  *length = n;
  unsigned char *data = calloc(1, n + 32);
  require(data && fread(data, 1, n, f) == (size_t)n && !fclose(f), path);
  return data;
}

static void output(const void *data, size_t size) {
  if (size) {
    require(fwrite(data, 1, size, stdout) == size, "output");
  }
}

/* Only serialize values and pointed-to bytes, never process addresses. */
static uint32_t word(const unsigned char *p) {
  uint32_t n;
  memcpy(&n, p, sizeof n);
  return n;
}

static unsigned char *pointer(const unsigned char *p) {
  unsigned char *data;
  memcpy(&data, p, sizeof data);
  return data;
}

static void string_field(const unsigned char *p) {
  output(p + 8, 4);
  output(pointer(p), word(p + 8));
}

static void document(const unsigned char *doc, int css) {
  uint32_t nodes = word(doc + 32), attrs = word(doc + 48), rules = word(doc + 96);
  require(nodes > 1 && attrs && (!css || rules), "document counts");
  output(&nodes, 4);
  output(&attrs, 4);
  output(&rules, 4);
  for (unsigned i = 0; i < nodes; i++) {
    unsigned char *p = pointer(doc + 24) + 128 * i;
    output(p, 24);
    string_field(p + 24);
    output(p + 36, 48);
  }
  for (unsigned i = 0; i < attrs; i++) {
    unsigned char *p = pointer(doc + 40) + 32 * i;
    string_field(p);
    output(p + 12, 4);
    string_field(p + 16);
  }
  for (unsigned i = 0; i < rules; i++) {
    unsigned char *p = pointer(doc + 88) + 96 * i;
    string_field(p);
    output(p + 12, 4);
    string_field(p + 16);
  }
}

static void benchmark(void) {
  const char *name = getenv("BROWSER_CASE");
  int css = !strcmp(name, "css"),
      png = !strcmp(name, "png") || !strcmp(name, "png-row");
  size_t len, css_len = 0;
  unsigned char *data = input(
      png ? "examples/account-forms/flower.png" : "tests/ui/page_look.html", &len);
  unsigned char *sheet =
      css ? input("tests/native-inline-flow/view.css", &css_len) : NULL;
  unsigned char doc[256];
  if (!png) {
    require(!dom_init(doc), "dom_init");
  }
  unsigned char warmup[128 * 128 * 4];
  unsigned count = png ? 11 : 100;
  uint64_t total = 0;
  for (unsigned i = 0; i <= count; i++) {
    uint64_t start;
    if (png) {
      void *pixels = NULL;
      uint32_t w = 0, h = 0;
      size_t allocation = 0;
      start = nanos();
      int status = png_decode(data, len, &pixels, &w, &h, &allocation);
      uint64_t duration = nanos() - start;
      require(!status && pixels && w == 128 && h == 128 && allocation >= w * h * 4,
              "png_decode");
      if (i) {
        total += duration;
        require(!memcmp(warmup, pixels, sizeof warmup), "PNG changed between decodes");
      } else {
        memcpy(warmup, pixels, sizeof warmup);
      }
      if (i == count) {
        output(pixels, w * h * 4);
      }
      mem_free_pages(pixels, allocation);
    } else {
      start = nanos();
      require(!html_parse(doc, data, len), "html_parse");
      if (css) {
        start = nanos();
        require(!css_parse_external_sheet(doc, sheet, css_len),
                "css_parse_external_sheet");
        css_apply_document(doc);
      }
      if (i) {
        total += nanos() - start;
      }
      if (i == count) {
        document(doc, css);
      }
    }
  }
  if (!png) {
    dom_free(doc);
  }
  free(sheet);
  free(data);
  fprintf(stderr, "%llu %u %u\n", (unsigned long long)total, count, calls);
}

#ifdef EMBED_ZX
ZxValue __wrap_zx_start(ZxRuntime *r) {
  runtime = r;
  r->write = capture;
  const char *name = getenv("BROWSER_CASE");
  browser_rows = !strcmp(name, "png-row");
  active = browser_rows ? 3 : !strcmp(name, "png") ? 2 : !strcmp(name, "css");
  zx_initialize(r);
  const char *io = getenv("BROWSER_IO");
  lanes_io = !strcmp(io, "lanes") || !strcmp(io, "check-lanes");
  int row_entry =
      lanes_io || !strcmp(io, "fused-entry") || !strcmp(io, "check-row-entry");
  fused_io = row_entry || !strcmp(io, "fused") || !strcmp(io, "check-paeth");
  select_io = !strcmp(io, "word-select");
  require(!select_io || active == 2, "scalar selection requires PNG byte mode");
  word_io = select_io || !strcmp(io, "word") || !strcmp(io, "check-word");
  entry_io = row_entry || word_io || !strcmp(io, "entry");
  if (entry_io) {
    require(BROWSER_INDEX < r->program.function_count, "typed entry index");
    ZxFunction *main = &r->program.functions[BROWSER_INDEX];
    require(!main->arity && main->signature && main->signature[0] == ZX01_I32,
            "typed entry signature");
  }
  typed_io = entry_io || fused_io || !strcmp(io, "typed") || !strcmp(io, "bytes");
  pixels_io = fused_io || !strcmp(io, "typed") || !strcmp(io, "pixels");
  require(!pixels_io || browser_rows, "pixel mode requires scanlines");
  if (pixels_io || typed_io || !strcmp(io, "memory")) {
    bind_memory_io(r);
  }
  require(r->program.entry >= 0, "ZX entry");
  if (!strcmp(io, "check-word")) {
    check_words();
  } else if (!strcmp(io, "check-paeth") || !strcmp(io, "check-row-entry") ||
             !strcmp(io, "check-lanes")) {
    for (unsigned rotation = 0; rotation < (lanes_io ? 4u : 1u); rotation++) {
      check_paeth(rotation);
    }
  } else {
    benchmark();
  }
  r->exit_status = 0;
  return zx_void();
}
#else
int main(void) {
  benchmark();
  return 0;
}
#endif
