/* File and command-line boundary for the x86-64 object writers. */
#define _POSIX_C_SOURCE 200809L
#include "../modules/asm/ziran_asm.h"
#include "../modules/cpp/cpp.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { SOURCE_LIMIT = 64 * 1024 * 1024 };

static int usage(void) {
  fputs("Usage: ziran asm [--coff] [--intel] [-DNAME[=VALUE]] [-IDIR] INPUT.S|INPUT.s|- -o "
        "FILE.o|-\n",
        stderr);
  return 2;
}

static char *read_raw(FILE *in) {
  size_t n = 0, cap = 8192;
  char *data = malloc(cap + 1);
  if (!data) {
    return NULL;
  }
  for (;;) {
    size_t got = fread(data + n, 1, cap - n, in);
    if (ferror(in)) {
      break;
    }
    if (memchr(data + n, 0, got)) {
      errno = EINVAL;
      break;
    }
    n += got;
    if (n < cap) {
      data[n] = 0;
      return data;
    }
    if (cap == SOURCE_LIMIT + 1) {
      errno = EFBIG;
      break;
    }
    cap = cap >= SOURCE_LIMIT / 2 ? SOURCE_LIMIT + 1 : cap * 2;
    char *more = realloc(data, cap + 1);
    if (!more) {
      break;
    }
    data = more;
  }
  free(data);
  return NULL;
}

static int write_object(const char *path, const unsigned char *data, size_t size) {
  if (!strcmp(path, "-")) {
    return fwrite(data, 1, size, stdout) == size && fflush(stdout) == 0;
  }
  char *tmp = malloc(strlen(path) + sizeof ".XXXXXX");
  if (!tmp) {
    return 0;
  }
  sprintf(tmp, "%s.XXXXXX", path);
  int fd = mkstemp(tmp);
  int ok = 0;
  if (fd >= 0) {
    FILE *out = fdopen(fd, "wb");
    if (out) {
      ok = fwrite(data, 1, size, out) == size;
      if (fclose(out)) {
        ok = 0;
      }
      if (ok) {
        ok = rename(tmp, path) == 0;
      }
    } else {
      close(fd);
    }
    if (!ok) {
      int saved = errno;
      unlink(tmp);
      errno = saved;
    }
  }
  free(tmp);
  return ok;
}

int main(int argc, char **argv) {
  const char *input = NULL, *output = NULL;
  const char *defs[256] = {"__linux__", "__x86_64__", "__ELF__", "__LP64__"};
  const char *dirs[256];
  int intel = 0, coff = 0;
  size_t nd = 4, ni = 0;
  for (int i = 1; i < argc; i++) {
    const char *arg = argv[i];
    if (!strcmp(arg, "--coff") && !coff) {
      coff = 1;
    } else if (!strcmp(arg, "--intel")) {
      intel = 1;
    } else if (!strcmp(arg, "-o")) {
      if (output || ++i == argc) {
        return usage();
      }
      output = argv[i];
    } else if (!strncmp(arg, "-D", 2) || !strncmp(arg, "-I", 2)) {
      const char *value = arg + 2;
      if (!*value && ++i < argc) {
        value = argv[i];
      }
      if (!*value || nd >= 256 || ni >= 254) {
        return usage();
      }
      if (arg[1] == 'D') {
        defs[nd++] = value;
      } else {
        dirs[ni++] = value;
      }
    } else if (input || (arg[0] == '-' && arg[1])) {
      return usage();
    } else {
      input = arg;
    }
  }
  if (!input || !output || !*output) {
    return usage();
  }
  const char *ext = strrchr(input, '.');
  int preprocess = ext && !strcmp(ext, ".S");
  if (!preprocess &&
      (ni || nd != 4 || (strcmp(input, "-") && (!ext || strcmp(ext, ".s"))))) {
    return usage();
  }
  struct stat src, dst;
  if (strcmp(input, "-") && strcmp(output, "-") && !stat(input, &src) &&
      !stat(output, &dst) && src.st_dev == dst.st_dev && src.st_ino == dst.st_ino) {
    fputs("ziran asm: input and output refer to the same file\n", stderr);
    return 2;
  }
  char error[1024] = {0};
  char *source = NULL;
  if (preprocess) {
    if (coff) {
      defs[0] = "_WIN32";
      defs[2] = "_WIN64";
      defs[3] = "__MINGW64__";
    } else {
      dirs[ni++] = "/usr/include/x86_64-linux-gnu";
      dirs[ni++] = "/usr/include";
    }
    if (zcpp_preprocess_file(input, defs, nd, dirs, ni, &source, error, sizeof error)) {
      fprintf(stderr, "ziran asm: %s\n", error);
      return 1;
    }
  } else {
    FILE *in = !strcmp(input, "-") ? stdin : fopen(input, "rb");
    if (!in || !(source = read_raw(in))) {
      int saved = errno;
      if (in && in != stdin) {
        fclose(in);
      }
      errno = saved;
      perror(input);
      return 2;
    }
    if (in != stdin) {
      fclose(in);
    }
  }
  if (intel) {
    static const char directive[] = ".intel_syntax noprefix\n";
    size_t n = strlen(source);
    char *prefixed = realloc(source, n + sizeof directive);
    if (!prefixed) {
      free(source);
      perror("ziran asm");
      return 2;
    }
    source = prefixed;
    memmove(source + sizeof directive - 1, source, n + 1);
    memcpy(source, directive, sizeof directive - 1);
  }
  unsigned char *object = NULL;
  size_t size = 0;
  int ok = (coff ? ziran_asm_coff_x86_64 : ziran_asm_x86_64)(
      source, strlen(source), &object, &size, error, sizeof error);
  free(source);
  if (!ok) {
    fprintf(stderr, "%s: %s\n", input, error);
    return 1;
  }
  ok = write_object(output, object, size);
  free(object);
  if (!ok) {
    perror(output);
  }
  return ok ? 0 : 2;
}
