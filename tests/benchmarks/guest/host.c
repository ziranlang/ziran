/* Drive the actual provider with a host-owned broker and projected callback.
   This checks execution and retirement, not presentation or physical input. */
#include "zx/guest.h"
#include "zx/heap.h"
#include <assert.h>
#include <inttypes.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

void zx_embedded_app_prepare(ZxRuntime *, void *);
#ifdef GUEST_RETIRE_TEST
void test_suspend(ZxRuntime *, ZxValue button, int resume);
void test_retired(int resumed);
#endif

typedef struct {
  ZxValue app;
  unsigned saves, close_at;
  uint32_t state;
} Host;

static ZxValue field(ZxRuntime *r, ZxValue object, const char *key) {
  return zx_get(r, object, zx_utf8(r, key));
}

static ZxValue command(ZxRuntime *r, ZxValue app) {
  ZxValue req = zx_utf8(r, "status");
  return zx_call(r, field(r, app, "command"), &req, 1);
}

static void close_guest(ZxRuntime *r, ZxValue app) {
  zx_call(r, field(r, app, "close"), NULL, 0);
}

static void check_reply(ZxRuntime *r, ZxValue reply) {
  Host *host = r->host;
  assert(reply.type == ZX_STRING);
  char expected[64];
  snprintf(expected, sizeof expected, "%u/%" PRIu32, host->saves, host->state);
  char *actual = zx_to_utf8(r, reply);
  assert(!strcmp(actual, expected));
  free(actual);
}

static ZxValue broker(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t argc) {
  (void)self;
  Host *host = r->host;
  assert(argc == 2);
  assert(command(r, host->app).type == ZX_VOID);
  uint32_t w = host->state + host->saves++;
  for (unsigned i = 0; i < 12000; ++i) {
    w = (w << 5) ^ (w >> 3) ^ i;
  }
  host->state = w;
  check_reply(r, args[1]);
  if (host->saves == host->close_at) {
    close_guest(r, host->app);
    close_guest(r, host->app);
  }
  return zx_void();
}

static ZxValue open_guest(ZxRuntime *r, const char *path, const char *digest) {
  ZxValue keys[] = {zx_utf8(r, "path"), zx_utf8(r, "id"), zx_utf8(r, "sha256")};
  ZxValue values[] = {zx_utf8(r, path), zx_utf8(r, "counter"), zx_utf8(r, digest)};
  ZxValue pinned = zx_object(r, keys, values, 3);
  ZxValue fields[] = {zx_utf8(r, "pinnedFile"), zx_utf8(r, "broker"),
                      zx_utf8(r, "taken")};
  ZxValue input[] = {pinned, zx_native_closure(r, broker, NULL, 0),
                     zx_array(r, NULL, 0)};
  ZxValue req = zx_object(r, fields, input, 3);
  return r->call_value_service(r, zx_utf8(r, "embedded-app"), req);
}

static uint64_t ticks(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (uint64_t)now.tv_sec * UINT64_C(1000000000) + now.tv_nsec;
}

static ZxValue button_callback(ZxRuntime *r, ZxValue app) {
  ZxValue area = zx_object(r, NULL, NULL, 0);
  ZxValue root = zx_call(r, field(r, app, "view"), &area, 1);
  ZxValue button = zx_get(r, field(r, root, "children"), zx_number(0));
  ZxValue fn = field(r, field(r, button, "props"), "onClick");
  assert(fn.type == ZX_FUNCTION);
  return fn;
}

/* Give the same installation ID a new digest and function table immediately
   after admitting a job. Keep the old callback alive across collection. */
static void replace(ZxRuntime *r, ZxValue *held, char **argv) {
  Host *host = r->host;
  assert(strcmp(argv[2], argv[4]));
  for (unsigned round = 0; round < 12; ++round) {
    *host = (Host){.state = 17};
    held[0] = host->app = open_guest(r, argv[1], argv[2]);
    held[1] = button_callback(r, host->app);
    assert(open_guest(r, argv[3], argv[2]).type == ZX_VOID);
    zx_call(r, held[1], NULL, 0);
    assert(host->saves == 1);
    /* The first click only opens the gate. The next click exercises a hot
       backward edge immediately before replacing the guest. */
    zx_call(r, held[1], NULL, 0);
    assert(host->saves == 2);
    close_guest(r, host->app);
    held[0] = host->app = open_guest(r, argv[3], argv[4]);
    held[2] = button_callback(r, host->app);
    zx_collect(r);
    /* The first replacement outlasts the cold call threshold many times.
       Each host dispatch is still just one lightweight operation. */
    unsigned actions = round == 0 ? 4096 : 32;
    for (unsigned i = 0; i < actions; ++i) {
      zx_call(r, held[1], NULL, 0);
      char expected[40];
      snprintf(expected, sizeof expected, "replacement/%u", i);
      char *reply = zx_to_utf8(r, command(r, host->app));
      assert(!strcmp(reply, expected) && host->saves == 2);
      free(reply);
      zx_call(r, held[2], NULL, 0);
    }
    close_guest(r, host->app);
  }
  puts("12 replacements");
}

/* ru_maxrss can include the launching process before exec on Linux. */
static long peak_kib(void) {
  FILE *status = fopen("/proc/self/status", "r");
  assert(status);
  char line[256];
  long peak = 0;
  while (fgets(line, sizeof line, status)) {
    if (sscanf(line, "VmHWM: %ld kB", &peak) == 1) {
      break;
    }
  }
  fclose(status);
  assert(peak > 0);
  return peak;
}

int main(int argc, char **argv) {
  assert(argc == 3 || argc == 4 || argc == 5);
  Host host = {0};
  ZxRuntime runtime = {.host = &host};
  ZxRuntime *r = &runtime;
  zx_embedded_app_prepare(r, NULL);
  ZxValue held[3] = {0};
  ZxRoots roots = {.values = held, .count = 3};
  r->roots = &roots;
#ifdef GUEST_RETIRE_TEST
  if (argc == 4 && !strcmp(argv[1], "--retirement")) {
    for (int resume = 1; resume >= 0; --resume) {
      held[0] = host.app = open_guest(r, argv[2], argv[3]);
      held[1] = button_callback(r, host.app);
      test_suspend(r, held[1], resume);
      close_guest(r, host.app);
      test_retired(resume);
      zx_call(r, held[1], NULL, 0);
    }
    r->roots = NULL;
    zx_dispose(r);
    puts("resumed once, discarded once");
    return 0;
  }
#endif
  if (argc == 5) {
    replace(r, held, argv);
    r->roots = NULL;
    zx_dispose(r);
    return 0;
  }
  assert(open_guest(r, argv[1],
                    "0000000000000000000000000000000000000000000000000000000000000000")
             .type == ZX_VOID);
  unsigned runs[] = {0, 1, 240, 17, 96};
  for (size_t pass = 0; pass < sizeof runs / sizeof *runs; ++pass) {
    unsigned n = runs[pass];
    host = (Host){.state = 17, .close_at = pass == 2 || pass == 3 ? n : 0};
    held[0] = host.app = open_guest(r, argv[1], argv[2]);
    assert(host.app.type == ZX_OBJECT);
    if (held[2].type == ZX_FUNCTION) {
      zx_call(r, held[2], NULL, 0);
    }
    held[1] = button_callback(r, host.app);
    for (unsigned i = 0; i < 16; ++i) {
      check_reply(r, command(r, host.app));
    }
    uint64_t start = ticks();
    for (unsigned i = 0; i < n; ++i) {
      zx_call(r, held[1], NULL, 0);
      assert(host.saves == i + 1);
      if (host.saves != host.close_at) {
        check_reply(r, command(r, host.app));
      }
      if (i % 13 == 12) {
        zx_collect(r);
      }
      if (pass == 4 && i == 8) {
        zx_guest_pressure();
      }
    }
    uint64_t elapsed = ticks() - start;
    fprintf(stderr, "actions=%u elapsed_ns=%" PRIu64 " rss_kib=%ld\n", n, elapsed,
            peak_kib());
    close_guest(r, host.app);
    held[2] = held[1];
    zx_call(r, held[2], NULL, 0);
    assert(command(r, host.app).type == ZX_VOID && host.saves == n);
    printf("%u/%" PRIu32 "\n", n, host.state);
  }
  r->roots = NULL;
  zx_dispose(r);
  return 0;
}
