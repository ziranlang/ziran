/* Linux diagnostic, included only in the checked overlap probe. */
#include <time.h>

typedef struct {
  ZxFunction *fn;
  unsigned id;
} Body;

/* Pair by full shape, using local order only to break ties. No function
   identity or semantic equivalence is inferred from this ordering. */
static int shape_order(const void *left, const void *right) {
  ZxFunction *a = ((const Body *)left)->fn, *b = ((const Body *)right)->fn;
  if (a->length != b->length) {
    return a->length < b->length ? -1 : 1;
  }
  for (unsigned i = 0; i < a->length; ++i) {
    ZxInstruction x = a->code[i], y = b->code[i];
    if (x.op != y.op) {
      return x.op < y.op ? -1 : 1;
    }
    if (x.count != y.count) {
      return x.count < y.count ? -1 : 1;
    }
  }
  return 0;
}

static int body_order(const void *left, const void *right) {
  int cmp = shape_order(left, right);
  unsigned a = ((const Body *)left)->id, b = ((const Body *)right)->id;
  return cmp ? cmp : (a > b) - (a < b);
}

/* Two native-endian words per instruction, relative to private words. */
static int unpack_shape(const uint32_t *pair, uint32_t *words, size_t n,
                        ZxInstruction *out) {
  uint32_t count = pair[0] >> 16, offset = pair[1];
  if (offset > n || count > n - offset) {
    return 0;
  }
  *out = (ZxInstruction){pair[0] & 65535, count, words + offset};
  return 1;
}

/* Only the two aliases, excluding the decoder and comparison scratch. */
static void measure_views(size_t bytes) {
  FILE *in = fopen("/proc/self/smaps", "r");
  char *line = NULL;
  size_t cap = 0, rss = 0, pss = 0, value;
  int selected = 0, mappings = 0;
  if (!in) {
    exit(2);
  }
  while (getline(&line, &cap, in) >= 0) {
    unsigned long first, last;
    if (sscanf(line, "%lx-%lx", &first, &last) == 2) {
      selected = strstr(line, "/memfd:zx-shape ") != NULL;
      mappings += selected;
    } else if (selected && sscanf(line, "Rss: %zu", &value) == 1) {
      rss += value;
    } else if (selected && sscanf(line, "Pss: %zu", &value) == 1) {
      pss += value;
    }
  }
  free(line);
  if (ferror(in) || fclose(in) || mappings != 2 || rss * 1024 != bytes * 2 ||
      pss * 1024 != bytes) {
    exit(2);
  }
  printf("alias_rss_kib %zu alias_pss_kib %zu\n", rss, pss);
}

static void compare_shapes(Sample *samples) {
  clock_t start = clock();
  Body *list[2];
  size_t n[2] = {0}, matched = 0, ops = 0, args = 0, changed = 0;
  for (int s = 0; s < 2; s++) {
    ZxProgram *p = &samples[s].runtime.program;
    char digest[65];
    zx_sha256_hex((const char *)p->reader->image, p->reader->size, digest);
    list[s] = alloc(p->function_count, sizeof(Body));
    for (unsigned i = 0; i < p->function_count; i++) {
      ZxFunction *f = p->functions + i;
      if (!f->decoded || !f->length || !f->packed_operands) {
        continue;
      }
      unsigned j = 0;
      for (; j < f->length; ++j) {
        if (f->code[j].op > UINT16_MAX || f->code[j].count > UINT16_MAX) {
          break;
        }
      }
      if (j == f->length) {
        list[s][n[s]++] = (Body){f, i};
      }
    }
    qsort(list[s], n[s], sizeof(Body), body_order);
    printf("image %s eligible %zu\n", digest, n[s]);
  }
  for (size_t i = 0, j = 0; i < n[0] && j < n[1];) {
    int cmp = shape_order(list[0] + i, list[1] + j);
    if (cmp == 0) {
      ZxFunction *f = list[0][i].fn;
      ops += f->length;
      for (unsigned k = 0; k < f->length; k++) {
        args += f->code[k].count;
      }
      if (ops > UINT32_MAX || args > UINT32_MAX) {
        exit(2);
      }
      list[0][matched] = list[0][i];
      list[1][matched++] = list[1][j];
    }
    i += cmp <= 0;
    j += cmp >= 0;
  }
  if (!ops || ops > (SIZE_MAX - page) / 8 || args > SIZE_MAX / 4) {
    exit(2);
  }
  size_t bytes = (ops * 8 + page - 1) / page * page;
  int fd = memfd_create("zx-shape", MFD_ALLOW_SEALING | MFD_CLOEXEC);
  if (fd < 0 || ftruncate(fd, bytes)) {
    exit(2);
  }
  uint32_t *dst = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (dst == MAP_FAILED) {
    exit(2);
  }
  uint32_t *words[2], *index[2];
  for (int s = 0; s < 2; s++) {
    words[s] = alloc(args + 1, sizeof(uint32_t));
    index[s] = alloc(matched, sizeof(uint32_t));
    size_t pc = 0, off = 0;
    for (size_t i = 0; i < matched; i++) {
      ZxFunction *f = list[s][i].fn;
      index[s][i] = pc;
      int different = 0;
      for (unsigned j = 0; j < f->length; j++, pc++) {
        ZxInstruction op = f->code[j];
        uint32_t bits = op.op | (op.count << 16);
        if (!s) {
          dst[2 * pc] = bits;
          dst[2 * pc + 1] = off;
        } else if (dst[2 * pc] != bits || dst[2 * pc + 1] != off) {
          exit(2);
        }
        for (unsigned k = 0; k < op.count; k++, off++) {
          words[s][off] = op.args[k];
          different |= s && words[0][off] != op.args[k];
        }
      }
      changed += different;
    }
  }
  if (munmap(dst, bytes) ||
      fcntl(fd, F_ADD_SEALS,
            F_SEAL_WRITE | F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL)) {
    exit(2);
  }
  const uint32_t *view[2];
  for (int s = 0; s < 2; s++) {
    view[s] = mmap(NULL, bytes, PROT_READ, MAP_SHARED, fd, 0);
    if (view[s] == MAP_FAILED) {
      exit(2);
    }
  }
  close(fd);
  ZxInstruction out;
  if (view[0] == view[1] ||
      unpack_shape((uint32_t[]){1u << 16, args}, words[0], args, &out) ||
      unpack_shape((uint32_t[]){0, 2}, words[0], 1, &out)) {
    exit(2);
  }
  for (int s = 0; s < 2; s++) {
    for (size_t i = 0; i < matched; i++) {
      ZxFunction *f = list[s][i].fn;
      for (unsigned j = 0; j < f->length; j++) {
        ZxInstruction op = f->code[j];
        size_t pc = (size_t)index[s][i] + j;
        if (pc >= ops || !unpack_shape(view[s] + 2 * pc, words[s], args, &out) ||
            op.op != out.op || op.count != out.count ||
            (op.count && memcmp(op.args, out.args, 4ull * op.count))) {
          exit(2);
        }
      }
    }
    if (!present(view[s], bytes)) {
      exit(2);
    }
  }
  printf("pairs %zu different_operands %zu instructions %zu private_words_per_image "
         "%zu shared_bytes %zu page_bytes %ld private_index_bytes_total %zu "
         "probe_cpu_ms %.3f\n",
         matched, changed, ops, args, bytes, page, 8 * matched,
         1000.0 * (clock() - start) / CLOCKS_PER_SEC);
  measure_views(bytes);
  for (int s = 0; s < 2; s++) {
    munmap((void *)view[s], bytes);
    free(words[s]);
    free(index[s]);
    free(list[s]);
  }
}
