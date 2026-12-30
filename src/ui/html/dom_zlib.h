/* Compression streams use the system's zlib, which loads when a page first compresses.
 * Its layout is fixed since version 1, so that a build needs none of its headers. */
typedef struct {
  const unsigned char *in;
  unsigned in_left;
  unsigned long in_total;
  unsigned char *out;
  unsigned out_left;
  unsigned long out_total;
  const char *message;
  void *state, *(*allocate)(void *, unsigned, unsigned);
  void (*release)(void *, void *);
  void *opaque;
  int data_type;
  unsigned long checksum, reserved;
} ZlibStream;

enum { ZLIB_OK, ZLIB_END, ZLIB_NO_FLUSH = 0, ZLIB_FINISH = 4, ZLIB_BUFFER = -5 };

static struct {
  int loaded;
  const char *(*version)(void);
  int (*deflate_start)(ZlibStream *, int, int, int, int, int, const char *, int);
  int (*inflate_start)(ZlibStream *, int, const char *, int);
  int (*deflate)(ZlibStream *, int), (*inflate)(ZlibStream *, int);
  int (*deflate_end)(ZlibStream *), (*inflate_end)(ZlibStream *);
} zlib;

static void load_zlib(void) {
  if (zlib.loaded) {
    return;
  }
#ifdef _WIN32
  void *library = dlopen("zlib1.dll", RTLD_NOW | RTLD_LOCAL);
#else
  void *library = dlopen("libz.so.1", RTLD_NOW | RTLD_LOCAL);
#endif
  if (!library) {
    zx_error("compression needs the zlib library");
  }
  *(void **)&zlib.version = dlsym(library, "zlibVersion");
  *(void **)&zlib.deflate_start = dlsym(library, "deflateInit2_");
  *(void **)&zlib.inflate_start = dlsym(library, "inflateInit2_");
  *(void **)&zlib.deflate = dlsym(library, "deflate");
  *(void **)&zlib.inflate = dlsym(library, "inflate");
  *(void **)&zlib.deflate_end = dlsym(library, "deflateEnd");
  *(void **)&zlib.inflate_end = dlsym(library, "inflateEnd");
  if (!zlib.version || !zlib.deflate_start || !zlib.inflate_start || !zlib.deflate ||
      !zlib.inflate || !zlib.deflate_end || !zlib.inflate_end) {
    zx_error("the zlib library is incomplete");
  }
  zlib.loaded = 1;
}

typedef struct {
  ZlibStream stream;
  int inflate, ended;
} Compressor;

static void free_compressor(void *data) {
  Compressor *c = data;
  if (c->inflate) {
    zlib.inflate_end(&c->stream);
  } else {
    zlib.deflate_end(&c->stream);
  }
  free(c);
}

static const ZxClass compressor_class = {"Compressor", free_compressor, NULL};

/* The arguments are the format and whether to expand. */
static ZxValue new_compressor(ZxRuntime *r, const ZxValue *args) {
  load_zlib();
  Compressor *c = calloc(1, sizeof *c);
  if (!c) {
    zx_error("out of memory");
  }
  c->inflate = zx_truth(args[1]);
  /* The number of window bits also chooses the wrapper around the data. */
  int bits = zx_same_value(args[0], zx_utf8(r, "gzip"))          ? 31
             : zx_same_value(args[0], zx_utf8(r, "deflate-raw")) ? -15
                                                                 : 15;
  int status = c->inflate ? zlib.inflate_start(&c->stream, bits, zlib.version(),
                                               sizeof c->stream)
                          : zlib.deflate_start(&c->stream, -1, 8, bits, 8, 0,
                                               zlib.version(), sizeof c->stream);
  if (status != ZLIB_OK) {
    free(c);
    zx_error("cannot start compression");
  }
  return zx_userdata(r, &compressor_class, c, zx_void());
}

/* The arguments are the compressor, its next bytes, and whether they are the last. */
static ZxValue run_compressor(ZxRuntime *r, const ZxValue *args) {
  Compressor *c = zx_userdata_data(args[0], &compressor_class);
  BlobData input = {0}, output = {0};
  blob_part(r, &input, args[1], 0);
  int last = zx_truth(args[2]), status = ZLIB_OK, bad = 0;
  if (c->ended) {
    bad = input.size != 0;
  } else {
    unsigned char part[65536];
    c->stream.in = (const unsigned char *)input.bytes;
    c->stream.in_left = (unsigned)input.size;
    do {
      c->stream.out = part;
      c->stream.out_left = sizeof part;
      status = c->inflate
                   ? zlib.inflate(&c->stream, ZLIB_NO_FLUSH)
                   : zlib.deflate(&c->stream, last ? ZLIB_FINISH : ZLIB_NO_FLUSH);
      size_t made = sizeof part - c->stream.out_left;
      if (made) {
        memcpy(extend_blob(&output, made), part, made);
      }
    } while (status == ZLIB_OK && !c->stream.out_left);
    c->ended = status == ZLIB_END;
    bad = (status != ZLIB_OK && status != ZLIB_END && status != ZLIB_BUFFER) ||
          c->stream.in_left;
  }
  free(input.bytes);
  if (bad || (last && !c->ended)) {
    free(output.bytes);
    dom_exception(r, "TypeError",
                  bad ? "The compressed data was not valid."
                      : "Compressed input was truncated.");
  }
  ZxValue result = zx_numeric_array(r, ZX_TA_U8, output.bytes, output.size);
  free(output.bytes);
  return result;
}
