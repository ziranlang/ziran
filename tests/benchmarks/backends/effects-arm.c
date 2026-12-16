/* Freestanding check of the effect ABI. The Linux integration separately
 * exercises actual runtime roots, exceptions, closures and the byte module. */
typedef double Effect(void *, double, double);
extern double visit(void *, Effect *, Effect *, Effect *, Effect *, double, double);

typedef struct {
  double pair[2];
  unsigned step;
} Context;

static _Noreturn void finish(long code) {
  register long status __asm__("x0") = code;
  register long exit_call __asm__("x8") = 93;
  __asm__ volatile("svc 0" : : "r"(status), "r"(exit_call) : "memory");
  __builtin_unreachable();
}

static double allocate(void *data, double x, double y) {
  Context *ctx = data;
  if (ctx->step++ != 0 || x != 7 || y != 4) {
    finish(1);
  }
  ctx->pair[0] = x;
  ctx->pair[1] = y;
  return 0;
}

static double edit(void *data, double y, double unused) {
  Context *ctx = data;
  if (ctx->step++ != 1 || y != ctx->pair[1] || unused != 0) {
    finish(2);
  }
  ctx->pair[0] += y;
  return 3;
}

static double fail(void *data, double y, double unused) {
  return -edit(data, y, unused);
}

static double read_index(void *data, double index, double unused) {
  Context *ctx = data;
  if (ctx->step++ != 2 || index != 0 || unused != 0) {
    finish(3);
  }
  return ctx->pair[0];
}

static double raise_error(void *data, double x, double y) {
  Context *ctx = data;
  finish(ctx->step == 2 && ctx->pair[0] == 11 && !x && !y ? 0 : 4);
}

void _start(void) {
  Context ctx = {0};
  if (visit(&ctx, allocate, edit, read_index, raise_error, 7, 4) != 14 ||
      ctx.step != 3) {
    finish(5);
  }
  ctx.step = 0;
  visit(&ctx, allocate, fail, read_index, raise_error, 7, 4);
  finish(6);
}
