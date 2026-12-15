#define _GNU_SOURCE
#include "profile.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define VERSION "3.5.10"
#define DIGEST "809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03"

void crypto_fail(const char *format, ...) {
  va_list args;
  fputs("ziran: Android crypto: ", stderr);
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fputc('\n', stderr);
  exit(EXIT_FAILURE);
}

static char *join(const char *a, const char *b) {
  char *out;
  if (asprintf(&out, "%s/%s", a, b) < 0) {
    crypto_fail("out of memory");
  }
  return out;
}

char *crypto_read(const char *path) {
  FILE *in = fopen(path, "rb");
  if (!in || fseek(in, 0, SEEK_END)) {
    crypto_fail("cannot read %s", path);
  }
  long length = ftell(in);
  if (length < 0 || length > 16 * 1024 * 1024) {
    crypto_fail("invalid input size: %s", path);
  }
  rewind(in);
  char *bytes = calloc((size_t)length + 1, 1);
  if (!bytes || fread(bytes, 1, length, in) != (size_t)length || fclose(in)) {
    crypto_fail("cannot read %s", path);
  }
  return bytes;
}

/* All subprocess output belongs on stderr; stdout is the selected prefix. */
static char *run(char *const *args, int capture) {
  int pipefd[2] = {-1, -1};
  if (capture && pipe(pipefd)) {
    crypto_fail("cannot open command pipe");
  }
  pid_t child = fork();
  if (child < 0) {
    crypto_fail("cannot start %s", args[0]);
  }
  if (!child) {
    if (dup2(capture ? pipefd[1] : STDERR_FILENO, STDOUT_FILENO) < 0) {
      _exit(126);
    }
    if (capture) {
      close(pipefd[0]);
      close(pipefd[1]);
    }
    execvp(args[0], args);
    perror(args[0]);
    _exit(127);
  }
  char *out = calloc(16384, 1);
  if (!out) {
    crypto_fail("out of memory");
  }
  if (capture) {
    close(pipefd[1]);
    size_t length = 0;
    for (;;) {
      ssize_t n = read(pipefd[0], out + length, 16383 - length);
      if (n < 0 && errno == EINTR) {
        continue;
      }
      if (n < 0 || (n && length + n == 16383)) {
        crypto_fail("invalid command output from %s", args[0]);
      }
      if (!n) {
        break;
      }
      length += n;
    }
    close(pipefd[0]);
  }
  int status;
  while (waitpid(child, &status, 0) < 0) {
    if (errno != EINTR) {
      crypto_fail("cannot wait for %s", args[0]);
    }
  }
  if (!WIFEXITED(status) || WEXITSTATUS(status)) {
    crypto_fail("%s failed", args[0]);
  }
  return out;
}

#define RUN(...) free(run((char *const[]){__VA_ARGS__, NULL}, 0))
#define CAPTURE(...) run((char *const[]){__VA_ARGS__, NULL}, 1)

static void directory(const char *path) {
  RUN("mkdir", "-p", "--", (char *)path);
}

static FILE *output_file(const char *root, const char *name) {
  char *path = join(root, name);
  FILE *out = fopen(path, "w");
  if (!out) {
    crypto_fail("cannot write %s", path);
  }
  free(path);
  return out;
}

static void finish(FILE *out) {
  if (ferror(out) || fclose(out)) {
    crypto_fail("cannot finish output");
  }
}

static void copy_headers(const char *from, const char *to) {
  DIR *dir = opendir(from);
  if (!dir) {
    crypto_fail("cannot open headers: %s", from);
  }
  struct dirent *entry;
  while ((entry = readdir(dir))) {
    size_t length = strlen(entry->d_name);
    if (length > 2 && !strcmp(entry->d_name + length - 2, ".h")) {
      char *source = join(from, entry->d_name);
      RUN("cp", "--", source, (char *)to);
      free(source);
    }
  }
  closedir(dir);
}

static void metadata(const char *output, const char *prefix, unsigned features) {
  FILE *out = output_file(output, "requirements.h");
  crypto_requirements(out, features);
  finish(out);
  char *pc = join(output, "lib/pkgconfig");
  directory(pc);
  const char *names[] = {"libcrypto", "libssl", "openssl"};
  for (size_t i = 0; i < (features & CRYPTO_TLS ? 3u : 1u); i++) {
    char name[32];
    snprintf(name, sizeof name, "%s.pc", names[i]);
    out = output_file(pc, name);
    fprintf(out,
            "prefix=%s\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\n"
            "Name: %s\nDescription: Module-selected Android OpenSSL\n"
            "Version: " VERSION "\n",
            prefix, names[i]);
    if (i == 2) {
      fputs("Requires: libssl libcrypto\n", out);
    } else {
      fprintf(out, "Libs: -L${libdir} -l%s\n", i ? "ssl" : "crypto");
      if (i) {
        fputs("Requires.private: libcrypto\n", out);
      } else {
        fputs("Libs.private: -ldl\n", out);
      }
      fputs("Cflags: -I${includedir} -include ${prefix}/requirements.h\n", out);
    }
    finish(out);
  }
  free(pc);
}

static void configure(const char *source, const char *target, unsigned features) {
  char *args[100];
  size_t count = 0;
  args[count++] = join(source, "Configure");
  args[count++] = (char *)target;
  const char *common[] = {"-D__ANDROID_API__=21",
                          "-Os",
                          "-ffunction-sections",
                          "-fdata-sections",
                          "-fvisibility=hidden",
                          "-fno-unwind-tables",
                          "-fno-asynchronous-unwind-tables",
                          "-Wno-macro-redefined",
                          "no-shared",
                          "no-module",
                          "no-engine",
                          "no-legacy",
                          "no-tests",
                          "no-apps",
                          "no-docs",
                          "no-dso",
                          "no-ui-console",
                          NULL};
  for (size_t i = 0; common[i]; i++) {
    args[count++] = (char *)common[i];
  }
  if (!(features & CRYPTO_TLS)) {
    const char *reduced[] = {"no-deprecated",  "no-ssl",
                             "no-tls",         "no-dtls",
                             "no-quic",        "no-cmp",
                             "no-cms",         "no-ts",
                             "no-ocsp",        "no-srp",
                             "no-srtp",        "no-ct",
                             "no-autoalginit", "no-autoload-config",
                             "no-aria",        "no-bf",
                             "no-camellia",    "no-cast",
                             "no-cmac",        "no-des",
                             "no-dh",          "no-dsa",
                             "no-ec2m",        "no-ecdsa",
                             "no-gost",        "no-idea",
                             "no-md4",         "no-mdc2",
                             "no-ocb",         "no-rc2",
                             "no-rc4",         "no-rc5",
                             "no-rmd160",      "no-scrypt",
                             "no-seed",        "no-siphash",
                             "no-sm2",         "no-sm3",
                             "no-sm4",         "no-whirlpool",
                             "no-ml-kem",      "no-slh-dsa",
                             "no-http",        "no-sock",
                             "no-comp",        NULL};
    for (size_t i = 0; reduced[i]; i++) {
      args[count++] = (char *)reduced[i];
    }
    if (!(features & CRYPTO_AEAD)) {
      args[count++] = "no-chacha";
      args[count++] = "no-poly1305";
    }
    if (!(features & CRYPTO_X25519)) {
      args[count++] = "no-ecdh";
    }
  }
  args[count] = NULL;
  free(run(args, 0));
  free(args[0]);
}

int main(int argc, char **argv) {
  if (argc != 5) {
    crypto_fail("usage: ziran-android-crypto ABI NDK SOURCES PACKAGES");
  }
  const char *abi = argv[1], *target = NULL;
  if (!strcmp(abi, "arm64-v8a")) {
    target = "android-arm64";
  } else if (!strcmp(abi, "armeabi-v7a")) {
    target = "android-arm";
  } else if (!strcmp(abi, "x86")) {
    target = "android-x86";
  } else if (!strcmp(abi, "x86_64")) {
    target = "android-x86_64";
  } else {
    crypto_fail("unsupported ABI: %s", abi);
  }
  unsigned features = crypto_profile(argv[3], argv[4]);
  if (!features) {
    return 0;
  }
  char *ndk = realpath(argv[2], NULL);
  if (!ndk) {
    crypto_fail("cannot resolve NDK: %s", argv[2]);
  }
  char *toolchain = join(ndk, "toolchains/llvm/prebuilt/linux-x86_64/bin");
  char *path;
  if (asprintf(&path, "%s:%s", toolchain, getenv("PATH") ? getenv("PATH") : "") < 0 ||
      setenv("PATH", path, 1) || setenv("ANDROID_NDK_ROOT", ndk, 1)) {
    crypto_fail("cannot configure Android toolchain");
  }
  const char *cache_home = getenv("XDG_CACHE_HOME");
  if (!cache_home || *cache_home != '/') {
    const char *home = getenv("HOME");
    if (!home || *home != '/') {
      crypto_fail("HOME must be an absolute path");
    }
    cache_home = join(home, ".cache");
  }
  char *cache = join(cache_home, "ziran/android-openssl");
  directory(cache);
  char *lock_path = join(cache, "lock");
  int lock = open(lock_path, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
  if (lock < 0 || flock(lock, LOCK_EX)) {
    crypto_fail("cannot lock Android OpenSSL cache");
  }
  char *self = realpath("/proc/self/exe", NULL);
  if (!self) {
    crypto_fail("cannot identify build recipe");
  }
  char *recipe = CAPTURE("sha256sum", self);
  recipe[64] = 0;
  char *ndk_version = crypto_read(join(ndk, "source.properties"));
  char *identity = join(cache, "identity.XXXXXX");
  int identity_fd = mkstemp(identity);
  FILE *identity_file = identity_fd < 0 ? NULL : fdopen(identity_fd, "w");
  if (!identity_file) {
    crypto_fail("cannot create profile identity");
  }
  fprintf(identity_file, "%s\n%s\n%s\n%s\n%u\n", recipe, ndk, ndk_version, abi,
          features);
  finish(identity_file);
  char *key = CAPTURE("sha256sum", identity);
  key[64] = 0;
  unlink(identity);
  char *name;
  if (asprintf(&name, "openssl-" VERSION "-%s-%s", abi, key) < 0) {
    crypto_fail("out of memory");
  }
  char *prefix = join(cache, name);
  char *complete = join(prefix, "complete");
  if (!access(complete, F_OK)) {
    puts(prefix);
    return 0;
  }
  char *archive = join(cache, "openssl-" VERSION ".tar.gz");
  if (access(archive, F_OK)) {
    char *temporary = join(cache, "download.XXXXXX");
    int download = mkstemp(temporary);
    if (download < 0) {
      crypto_fail("cannot create dependency download");
    }
    close(download);
    RUN("curl", "-fSL", "-o", temporary,
        "https://github.com/openssl/openssl/releases/download/openssl-" VERSION
        "/openssl-" VERSION ".tar.gz");
    char *digest = CAPTURE("sha256sum", temporary);
    if (strncmp(digest, DIGEST, 64)) {
      unlink(temporary);
      crypto_fail("OpenSSL archive SHA-256 mismatch");
    }
    if (rename(temporary, archive)) {
      crypto_fail("cannot store dependency archive");
    }
  }
  char *digest = CAPTURE("sha256sum", archive);
  if (strncmp(digest, DIGEST, 64)) {
    crypto_fail("OpenSSL archive SHA-256 mismatch");
  }
  char *work = join(cache, "build.XXXXXX");
  if (!mkdtemp(work)) {
    crypto_fail("cannot create dependency build directory");
  }
  char *source = join(work, "source"), *build = join(work, "build");
  char *output = join(work, "output");
  directory(source);
  directory(build);
  char *headers = join(output, "include/openssl");
  char *library = join(output, "lib");
  directory(headers);
  directory(library);
  RUN("tar", "-xzf", archive, "--strip-components=1", "-C", source);
  if (chdir(build)) {
    crypto_fail("cannot enter dependency build directory");
  }
  fprintf(stderr, "Android OpenSSL %s linked feature mask: %u\n", abi, features);
  configure(source, target, features);
  RUN("make", "-s", "-j2", "build_generated");
  if (features & CRYPTO_TLS) {
    RUN("make", "-s", "-j2", "libcrypto.a", "libssl.a");
    RUN("cp", "libssl.a", library);
  } else {
    RUN("make", "-s", "-j2", "libcrypto.a");
  }
  RUN("cp", "libcrypto.a", library);
  copy_headers(join(source, "include/openssl"), headers);
  copy_headers("include/openssl", headers);
  if (chdir(cache)) {
    crypto_fail("cannot return to dependency cache");
  }
  metadata(output, prefix, features);
  const char *compiler = !strcmp(abi, "armeabi-v7a")
                             ? "armv7a-linux-androideabi21-clang"
                         : !strcmp(abi, "x86")       ? "i686-linux-android21-clang"
                         : !strcmp(abi, "arm64-v8a") ? "aarch64-linux-android21-clang"
                                                     : "x86_64-linux-android21-clang";
  char *include = join(output, "include");
  char *requirements = join(output, "requirements.h");
  RUN((char *)compiler, "-x", "c", "-fsyntax-only", "-I", include, requirements);
  FILE *marker = output_file(output, "complete");
  fprintf(marker, "OpenSSL " VERSION "\nABI %s\nFeatures %u\nRecipe %s\n", abi,
          features, recipe);
  finish(marker);
  if (rename(output, prefix)) {
    crypto_fail("cannot publish dependency profile: %s", prefix);
  }
  RUN("rm", "-rf", "--", work);
  puts(prefix);
  return 0;
}
