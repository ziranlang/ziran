/* Standalone attribution only. Include the checked reader to inspect its private
   signature table without changing the runtime ABI or the timed runner. */
#include "zx/load.c"
#include <fcntl.h>
#include <malloc.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static long page;
static int maps;

static int present(const void *address, size_t bytes) {
  uintptr_t first = (uintptr_t)address / page;
  uintptr_t end = ((uintptr_t)address + bytes + page - 1) / page;
  for (uintptr_t i = first; bytes && i < end; ++i) {
    uint64_t entry;
    if (pread(maps, &entry, sizeof entry, i * sizeof entry) != sizeof entry) {
      perror("pagemap");
      exit(2);
    }
    if (!(entry >> 63)) {
      return 0;
    }
  }
  return 1;
}

typedef struct {
  ZxRuntime runtime;
  ZxImageLayout layout;
  unsigned char *called;
} Sample;

static void read_sample(Sample *s, const char *path, const char *selection) {
  int fd = open(path, O_RDONLY);
  struct stat st;
  if (fd < 0 || fstat(fd, &st) || st.st_size <= 0) {
    exit(2);
  }
  const unsigned char *data = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (data == MAP_FAILED) {
    exit(2);
  }
  ZxRuntime *r = &s->runtime;
  zx_load_resident(r, data, st.st_size, NULL);
  ZxProgram *p = &r->program;
  s->called = alloc(p->function_count, 1);
  if (strcmp(selection, "all") && strcmp(selection, "init")) {
    FILE *in = fopen(selection, "r");
    if (!in) {
      exit(2);
    }
    unsigned id;
    while (fscanf(in, "%u", &id) == 1) {
      if (id >= p->function_count) {
        exit(2);
      }
      s->called[id] = 1;
    }
    if (!feof(in)) {
      exit(2);
    }
    fclose(in);
  }
  for (unsigned i = 0; i < p->function_count; i++) {
    if (s->called[i] || !strcmp(selection, "all")) {
      zx_ready_function(r, i);
    }
  }
}

static void signature(ZxProgram *p, ZxFunction *f) {
  Signature01 sig = p->reader->sig[f->wire_signature];
  printf("%u.%u.%u.%u", sig.result, sig.pack, sig.async, f->captures);
  for (unsigned i = 0; i < sig.arity; i++) {
    printf(".%u", zx_image_word(sig.types + 4 * i));
  }
}

static void symbol(ZxProgram *p, unsigned id) {
  ZxHeap *h = p->strings[id].heap;
  char digest[65];
  zx_sha256_hex((const char *)h->text, h->length * 2, digest);
  printf("s%s", digest);
}

static int operand(ZxProgram *p, ZxInstruction op, unsigned k) {
  unsigned a = op.args[k];
  const char *roles = zx01_roles(op.op);
  unsigned first = !zx01_setter(op.op);
  char role = roles && k >= first ? zx01_role(op.op, roles, k - first) : 0;
  if (op.args + k == zx_function_operand(op.op, op.args, op.count)) {
    ZxFunction *target = p->functions + a;
    symbol(p, p->modules[target->module].id);
    symbol(p, target->name);
    signature(p, target);
  } else if (op.op == ZX_OP_RESOURCE && k == 1) {
    ZxResource resource = p->resources[a];
    char digest[65];
    zx_sha256_hex((const char *)resource.bytes, resource.length, digest);
    printf("r%s:%s", resource.mime, digest);
  } else if (role == 's' || (role == 'n' && a != UINT32_MAX) ||
             (k == 1 && (op.op == ZX_OP_STRING || zx01_interface(op.op) >= 0)) ||
             (k == 0 && op.op == ZX_OP_GLOBAL_SET) ||
             (k == 1 && op.op == ZX_OP_GLOBAL_GET)) {
    symbol(p, op.op == ZX_OP_GLOBAL_SET || op.op == ZX_OP_GLOBAL_GET ? p->modules[a].id
                                                                     : a);
  } else {
    printf("%u", a);
    return 0;
  }
  return 1;
}

static void report(Sample *s) {
  ZxRuntime *r = &s->runtime;
  ZxProgram *p = &r->program;
  ZxImageReader *reader = p->reader;
  size_t lookup = sizeof *reader + reader->sig_count * sizeof(Signature01) +
                  reader->import_count * sizeof(Binding01) +
                  reader->blob_count * sizeof(Blob01) +
                  p->string_count * sizeof(ZxValue);
  size_t literal = 0;
  for (unsigned i = 0; i < reader->text; i++) {
    literal += 2 * p->strings[i].heap->length;
  }
  printf("I %zu %zu %zu %zu ", literal, lookup, sizeof(ZxFunction), sizeof(void *));
  for (size_t i = 0; i < reader->size; i += page) {
    printf("%d", present(reader->image + i, 1));
  }
  puts("");
  for (unsigned i = 0; i < p->module_count; i++) {
    ZxModule *m = p->modules + i;
    char *name = zx_to_utf8(r, p->strings[m->id]);
    for (char *c = name; *c; c++) {
      if ((unsigned char)*c <= 32) {
        *c = '_';
      }
    }
    printf("M %zu %zu %s\n", m->slots * sizeof(ZxValue),
           sizeof *m + m->export_count * sizeof(ZxExport) + (m->types ? m->slots : 0),
           name);
    free(name);
  }
  for (unsigned i = 0; i < p->function_count; i++) {
    ZxFunction *f = p->functions + i;
    size_t args = 0, debug = 4ull * (f->debug_scope_len + f->debug_info_count +
                                     (f->code_lines ? f->length : 0));
    size_t types = f->arity + (f->signature ? f->arity + 1 : 0) +
                   (f->types ? f->arity + 1 + f->length : 0);
    for (unsigned j = 0; j < f->length; j++) {
      args += 4ull * f->code[j].count;
    }
    if (f->code && !f->packed_operands) {
      exit(2);
    }
    size_t packed = f->length * sizeof(ZxInstruction) + args;
    printf("F %zu %u %u %u %d %u %zu %zu %zu ",
           f->code ? malloc_usable_size(f->code) - packed : 0, f->module, s->called[i],
           !!f->code,
           f->code && present(f->code, f->length * sizeof(ZxInstruction) + args),
           f->length, args, types, debug);
    signature(p, f);
    putchar(' ');
    symbol(p, f->name);
    putchar(' ');
    unsigned refs = 0;
    for (unsigned j = 0; j < f->length; j++) {
      ZxInstruction op = f->code[j];
      printf("/%u", op.op);
      for (unsigned k = 0; k < op.count; k++) {
        putchar(',');
        refs += operand(p, op, k);
      }
    }
    printf(" %u ", refs);
    for (unsigned j = 0; j < f->length; j++) {
      ZxInstruction op = f->code[j];
      printf("/%u", op.op);
      for (unsigned k = 0; k < op.count; k++) {
        printf(",%u", op.args[k]);
      }
    }
    putchar('\n');
  }
}

#ifdef ZX_SHAPE_PROBE
#include "shape.h"
#endif

int main(int argc, char **argv) {
  if (argc != 5) {
    return 2;
  }
  page = sysconf(_SC_PAGESIZE);
  maps = open("/proc/self/pagemap", O_RDONLY);
  if (page <= 0 || maps < 0) {
    return 2;
  }
  Sample samples[2] = {0};
  for (int i = 0; i < 2; i++) {
    read_sample(samples + i, argv[1 + i], argv[3 + i]);
  }
#ifdef ZX_SHAPE_PROBE
  compare_shapes(samples);
#else
  for (int i = 0; i < 2; i++) {
    report(samples + i);
  }
#endif
  for (int i = 0; i < 2; i++) {
    /* Full validation on a separate runtime after sampling both mappings. */
    ZxRuntime check = {0};
    ZxImageLayout *l = &samples[i].layout;
    ZxImageReader *reader = samples[i].runtime.program.reader;
    zx_load_with_layout(&check, reader->image, reader->size, l);
#ifndef ZX_SHAPE_PROBE
    printf("L");
    for (unsigned j = 0; j < check.program.function_count; j++) {
      printf(" %zu", l->function_offsets[j]);
    }
    printf(" %zu\n", l->resources);
#endif
    zx_dispose(&check);
    free(l->function_offsets);
    free(l->module_offsets);
    free(l->resource_payloads);
    munmap((void *)reader->image, reader->size);
    zx_dispose(&samples[i].runtime);
    free(samples[i].called);
  }
  close(maps);
  return ferror(stdout);
}
