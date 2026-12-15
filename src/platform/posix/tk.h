#ifndef ZIRAN_POSIX_TK_H
#define ZIRAN_POSIX_TK_H
#include <dlfcn.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* Tcl/Tk 8.6 public ABI. Resolve it only when the application creates an
 * interpreter. A headless ZX program has no Tk or display dependency. */
typedef struct Tcl_Interp Tcl_Interp;
typedef struct Tcl_Obj Tcl_Obj;
typedef int TkCommand(void *, Tcl_Interp *, int, Tcl_Obj *const *);

typedef struct {
  Tcl_Interp *(*Tcl_CreateInterp)(void);
  void (*Tcl_DeleteInterp)(Tcl_Interp *);
  void (*Tcl_FindExecutable)(const char *);
  int (*Tcl_Init)(Tcl_Interp *);
  int (*Tk_Init)(Tcl_Interp *);
  Tcl_Obj *(*Tcl_NewIntObj)(int);
  Tcl_Obj *(*Tcl_NewUnicodeObj)(const uint16_t *, int);
  uint16_t *(*Tcl_GetUnicodeFromObj)(Tcl_Obj *, int *);
  Tcl_Obj *(*Tcl_NewListObj)(int, Tcl_Obj *const *);
  int (*Tcl_ListObjGetElements)(Tcl_Interp *, Tcl_Obj *, int *, Tcl_Obj ***);
  int (*Tcl_EvalObjv)(Tcl_Interp *, int, Tcl_Obj *const *, int);
  Tcl_Obj *(*Tcl_GetObjResult)(Tcl_Interp *);
  void (*Tcl_SetObjResult)(Tcl_Interp *, Tcl_Obj *);
  void (*Tcl_DbIncrRefCount)(Tcl_Obj *, const char *, int);
  void (*Tcl_DbDecrRefCount)(Tcl_Obj *, const char *, int);
  void *(*Tcl_CreateObjCommand)(Tcl_Interp *, const char *, TkCommand *, void *,
                                void (*)(void *));
  int (*Tcl_DoOneEvent)(int);
  void *(*Tk_MainWindow)(Tcl_Interp *);
} TkAPI;

static _Thread_local TkAPI tk;

static void tk_load(ZxRuntime *r) {
  if (tk.Tcl_CreateInterp) {
    return;
  }
  void *tcl = dlopen("libtcl8.6.so", RTLD_NOW | RTLD_LOCAL);
  if (!tcl) {
    zx_throw_error(r, ZX_BUILTIN_ERROR, dlerror());
  }
  void *lib = dlopen("libtk8.6.so", RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    dlclose(tcl);
    zx_throw_error(r, ZX_BUILTIN_ERROR, "Cannot load libtk8.6.so");
  }
  TkAPI api = {0};
#define TK_LOAD(handle, name)                                                          \
  do {                                                                                 \
    api.name = dlsym(handle, #name);                                                   \
    if (!api.name) {                                                                   \
      dlclose(lib);                                                                    \
      dlclose(tcl);                                                                    \
      zx_throw_error(r, ZX_BUILTIN_ERROR, "Missing Tcl/Tk symbol " #name);             \
    }                                                                                  \
  } while (0)
  TK_LOAD(tcl, Tcl_CreateInterp);
  TK_LOAD(tcl, Tcl_DeleteInterp);
  TK_LOAD(tcl, Tcl_FindExecutable);
  TK_LOAD(tcl, Tcl_Init);
  TK_LOAD(lib, Tk_Init);
  TK_LOAD(tcl, Tcl_NewIntObj);
  TK_LOAD(tcl, Tcl_NewUnicodeObj);
  TK_LOAD(tcl, Tcl_GetUnicodeFromObj);
  TK_LOAD(tcl, Tcl_NewListObj);
  TK_LOAD(tcl, Tcl_ListObjGetElements);
  TK_LOAD(tcl, Tcl_EvalObjv);
  TK_LOAD(tcl, Tcl_GetObjResult);
  TK_LOAD(tcl, Tcl_SetObjResult);
  TK_LOAD(tcl, Tcl_DbIncrRefCount);
  TK_LOAD(tcl, Tcl_DbDecrRefCount);
  TK_LOAD(tcl, Tcl_CreateObjCommand);
  TK_LOAD(tcl, Tcl_DoOneEvent);
  TK_LOAD(lib, Tk_MainWindow);
#undef TK_LOAD
  tk = api;
  tk.Tcl_FindExecutable("/proc/self/exe");
}

typedef struct {
  ZxRuntime *runtime;
  Tcl_Interp *interp;
  ZxValue dispatch, exception;
  int failed, quit;
} TkContext;

static void tk_close(void *data) {
  TkContext *ctx = data;
  ctx->runtime = NULL;
  tk.Tcl_DeleteInterp(ctx->interp);
  free(ctx);
}

static void tk_trace(void *data, void (*mark)(ZxValue)) {
  TkContext *ctx = data;
  mark(ctx->dispatch);
  if (ctx->failed) {
    mark(ctx->exception);
  }
}

static const ZxClass tk_class = {"Tcl interpreter", tk_close, tk_trace};

static ZxValue tk_text(ZxRuntime *r, Tcl_Obj *obj) {
  int length;
  const uint16_t *units = tk.Tcl_GetUnicodeFromObj(obj, &length);
  return zx_string(r, units, length);
}

static Tcl_Obj *tk_word(ZxRuntime *r, ZxValue value, unsigned depth) {
  if (value.type == ZX_ARRAY) {
    if (depth > 64 || value.heap->length > INT_MAX) {
      zx_throw_error(r, ZX_BUILTIN_ERROR, "Invalid Tcl list");
    }
    size_t n = value.heap->length;
    Tcl_Obj **items = calloc(n, sizeof *items);
    if (n && !items) {
      zx_error("out of memory");
    }
    for (size_t i = 0; i < n; ++i) {
      items[i] = tk_word(r, value.heap->items[i], depth + 1);
    }
    Tcl_Obj *result = tk.Tcl_NewListObj((int)n, items);
    free(items);
    return result;
  }
  if (value.type == ZX_VOID || value.type == ZX_NULL) {
    return tk.Tcl_NewUnicodeObj(NULL, 0);
  }
  if (value.type == ZX_BOOLEAN) {
    return tk.Tcl_NewIntObj(value.number != 0);
  }
  if (value.type == ZX_NUMBER && value.number >= INT_MIN && value.number <= INT_MAX &&
      (int)value.number == value.number) {
    return tk.Tcl_NewIntObj((int)value.number);
  }
  ZxValue text = value.type == ZX_STRING ? value : zx_text(r, value);
  if (text.heap->length > INT_MAX) {
    zx_throw_error(r, ZX_BUILTIN_ERROR, "Tcl word too long");
  }
  return tk.Tcl_NewUnicodeObj(text.heap->text, (int)text.heap->length);
}

/* Keep exceptions inside the callback until Tcl has unwound. Nested calls
 * (a button changing its own label) are allowed and retain their arguments. */
static int tk_callback(void *data, Tcl_Interp *interp, int count,
                       Tcl_Obj *const *words) {
  TkContext *ctx = data;
  ZxRuntime *r = ctx->runtime;
  if (!r || ctx->failed || count < 2) {
    return 1;
  }
  ZxValue *argv = calloc(count, sizeof *argv);
  if (!argv) {
    zx_error("out of memory");
  }
  ZxRoots roots = {r->roots, argv, (size_t)count};
  r->roots = &roots;
  for (int i = 1; i < count; i++) {
    argv[i - 1] = tk_text(r, words[i]);
  }
  int ok = zx_protected_call(r, ctx->dispatch, argv, count - 1, &argv[count - 1]);
  if (ok) {
    tk.Tcl_SetObjResult(interp, tk_word(r, argv[count - 1], 0));
  } else {
    ctx->exception = argv[count - 1];
    ctx->failed = 1;
  }
  r->roots = roots.parent;
  free(argv);
  return 0;
}

static ZxValue tk_host(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  int op = (int)zx_check_number(args, count, 0, "platform.tk");
  if (op == 0 || op == 1) {
    tk_load(r);
    if (count < 2 || args[1].type != ZX_FUNCTION) {
      zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "Expected Tk dispatcher");
    }
    TkContext *ctx = calloc(1, sizeof *ctx);
    if (!ctx) {
      zx_error("out of memory");
    }
    ctx->runtime = r;
    ctx->dispatch = args[1];
    ctx->interp = tk.Tcl_CreateInterp();
    if (tk.Tcl_Init(ctx->interp) || (op && tk.Tk_Init(ctx->interp))) {
      ZxValue message = tk_text(r, tk.Tcl_GetObjResult(ctx->interp));
      tk_close(ctx);
      zx_throw(r, message);
    }
    tk.Tcl_CreateObjCommand(ctx->interp, "zxdispatch", tk_callback, ctx, NULL);
    return zx_userdata(r, &tk_class, ctx, zx_void());
  }
  TkContext *ctx = zx_check_userdata(args, count, 1, &tk_class, "platform.tk");
  Tcl_Interp *interp = ctx->interp;
  int status = 0;
  if (op == 4) {
    ctx->quit = 0;
    while (!ctx->quit && !ctx->failed && tk.Tk_MainWindow(interp)) {
      tk.Tcl_DoOneEvent(0);
    }
  } else if (op == 5) {
    ctx->quit = 1;
    return zx_null();
  } else if (op == 6) {
    status = tk.Tk_Init(interp);
  } else {
    if ((op != 2 && op != 3) || count < 3 || count > INT_MAX) {
      zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "Invalid Tk command");
    }
    int n = (int)count - 2;
    Tcl_Obj *local[16];
    Tcl_Obj **words =
        (size_t)n <= sizeof local / sizeof *local ? local : calloc(n, sizeof *words);
    if (!words) {
      zx_error("out of memory");
    }
    for (int i = 0; i < n; i++) {
      words[i] = tk_word(r, args[i + 2], 0);
      tk.Tcl_DbIncrRefCount(words[i], __FILE__, __LINE__);
    }
    status = tk.Tcl_EvalObjv(interp, n, words, 0);
    for (int i = 0; i < n; i++) {
      tk.Tcl_DbDecrRefCount(words[i], __FILE__, __LINE__);
    }
    if (words != local) {
      free(words);
    }
  }
  if (ctx->failed) {
    ctx->failed = 0;
    zx_throw(r, ctx->exception);
  }
  Tcl_Obj *result = tk.Tcl_GetObjResult(interp);
  if (status) {
    zx_throw(r, tk_text(r, result));
  }
  if (op == 3) {
    int size;
    Tcl_Obj **items;
    if (tk.Tcl_ListObjGetElements(interp, result, &size, &items)) {
      zx_throw(r, tk_text(r, tk.Tcl_GetObjResult(interp)));
    }
    ZxValue list = zx_array(r, NULL, 0);
    ZxRoots roots = {r->roots, &list, 1};
    r->roots = &roots;
    for (int i = 0; i < size; i++) {
      zx_set(r, list, zx_number(i), tk_text(r, items[i]));
    }
    r->roots = roots.parent;
    return list;
  }
  return op >= 4 ? zx_null() : tk_text(r, result);
}
#endif
