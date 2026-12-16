#ifndef ZIRAN_POSIX_TK_H
#define ZIRAN_POSIX_TK_H
#include "../../zx/heap.h"
#include <dlfcn.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* Tcl/Tk 8.6 public ABI. Resolve it only when the application creates an
 * interpreter. A headless ZX program has no Tk or display dependency. */
typedef struct Tcl_Interp Tcl_Interp;

/* Public Tcl 8.6 object header, through typePtr. Inspect the existing type
 * before requesting a conversion: numeric-looking strings must stay strings. */
typedef struct Tcl_ObjType {
  const char *name;
} Tcl_ObjType;

typedef struct Tcl_Obj {
  int refCount;
  char *bytes;
  int length;
  const Tcl_ObjType *typePtr;
} Tcl_Obj;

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
  int (*Tcl_GetDoubleFromObj)(Tcl_Interp *, Tcl_Obj *, double *);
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
  TK_LOAD(tcl, Tcl_GetDoubleFromObj);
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

/* Bound command names and subcommands are immutable. Retaining a shared
   Tcl object also lets Tcl reuse its own command lookup and argument parsing.
   The cache belongs to one interpreter and holds only short, traced keys. */
enum { TK_PREFIX_SLOTS = 32, TK_SMALL_INTS = 512 };

typedef struct {
  ZxValue key;
  Tcl_Obj *word;
} TkPrefix;

typedef struct {
  ZxRuntime *runtime;
  Tcl_Interp *interp;
  ZxValue dispatch, exception;
  int failed, quit;
  TkPrefix prefix[TK_PREFIX_SLOTS];
  Tcl_Obj *integers[TK_SMALL_INTS];
} TkContext;

static void tk_close(void *data) {
  TkContext *ctx = data;
  ctx->runtime = NULL;
  for (unsigned i = 0; i < TK_PREFIX_SLOTS; i++) {
    if (ctx->prefix[i].word) {
      tk.Tcl_DbDecrRefCount(ctx->prefix[i].word, __FILE__, __LINE__);
    }
  }
  for (unsigned i = 0; i < TK_SMALL_INTS; ++i) {
    if (ctx->integers[i]) {
      tk.Tcl_DbDecrRefCount(ctx->integers[i], __FILE__, __LINE__);
    }
  }
  tk.Tcl_DeleteInterp(ctx->interp);
  free(ctx);
}

static void tk_trace(void *data, void (*mark)(ZxValue)) {
  TkContext *ctx = data;
  mark(ctx->dispatch);
  for (unsigned i = 0; i < TK_PREFIX_SLOTS; i++) {
    mark(ctx->prefix[i].key);
  }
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

static Tcl_Obj *tk_prefix_word(TkContext *ctx, ZxValue value) {
  if (value.type != ZX_STRING || value.heap->length > 128) {
    return tk_word(ctx->runtime, value, 0);
  }
  uintptr_t hash = (uintptr_t)value.heap >> 4;
  TkPrefix *slot = ctx->prefix + ((hash ^ (hash >> 7)) % TK_PREFIX_SLOTS);
  if (slot->key.heap != value.heap) {
    Tcl_Obj *word = tk_word(ctx->runtime, value, 0);
    tk.Tcl_DbIncrRefCount(word, __FILE__, __LINE__);
    if (slot->word) {
      tk.Tcl_DbDecrRefCount(slot->word, __FILE__, __LINE__);
    }
    *slot = (TkPrefix){value, word};
  }
  return slot->word;
}

/* Tcl evaluates an object vector. A bound command keeps its constant prefix
 * in traced ZX captures and appends the call arguments without constructing
 * intermediate ZX arrays. A nested callback gets its own word vector. */
static int tk_eval(ZxRuntime *r, TkContext *ctx, const ZxValue *prefix, size_t fixed,
                   const ZxValue *args, size_t count, int expand) {
  const ZxValue *tail = NULL;
  size_t extra = 0;
  if (expand && count > 1 && args[count - 1].type == ZX_ARRAY) {
    const ZxHeap *array = args[--count].heap;
    tail = array->items;
    extra = array->length;
  }
  if (fixed > INT_MAX || count > INT_MAX - fixed || extra > INT_MAX - fixed - count) {
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "Too many Tcl arguments");
  }
  int n = (int)(fixed + count + extra);
  Tcl_Obj *local[16];
  Tcl_Obj **words =
      (size_t)n <= sizeof local / sizeof *local ? local : calloc(n, sizeof *words);
  if (!words) {
    zx_error("out of memory");
  }
  for (int i = 0; i < n; i++) {
    size_t at = (size_t)i;
    ZxValue value = at < fixed           ? prefix[at]
                    : at < fixed + count ? args[at - fixed]
                                         : tail[at - fixed - count];
    /* Shared Tcl values retain their string representation through internal
       conversions. Keep small, repeated arguments local to this interpreter. */
    if (value.type == ZX_NUMBER && value.number >= 0 && value.number < TK_SMALL_INTS &&
        (int)value.number == value.number) {
      int index = (int)value.number;
      if (!ctx->integers[index]) {
        ctx->integers[index] = tk.Tcl_NewIntObj(index);
        tk.Tcl_DbIncrRefCount(ctx->integers[index], __FILE__, __LINE__);
      }
      words[i] = ctx->integers[index];
    } else {
      words[i] = at < fixed ? tk_prefix_word(ctx, value) : tk_word(r, value, 0);
    }
    /* Each invocation holds its own reference across nested calls and eviction. */
    tk.Tcl_DbIncrRefCount(words[i], __FILE__, __LINE__);
  }
  int status = tk.Tcl_EvalObjv(ctx->interp, n, words, 0);
  for (int i = 0; i < n; i++) {
    tk.Tcl_DbDecrRefCount(words[i], __FILE__, __LINE__);
  }
  if (words != local) {
    free(words);
  }
  return status;
}

static void tk_failure(ZxRuntime *r, TkContext *ctx, ZxValue error) {
  ZxValue message = tk_text(r, tk.Tcl_GetObjResult(ctx->interp));
  if (error.type == ZX_FUNCTION) {
    message = zx_call_values(r, error, &message, 1);
  }
  zx_throw(r, message);
}

typedef enum {
  TK_TEXT,
  TK_OPTIONAL_TEXT,
  TK_LIST,
  TK_NUMBERS,
  TK_DISCARD,
  TK_SCALAR
} TkResult;

static ZxValue tk_result(ZxRuntime *r, TkContext *ctx, int status, ZxValue error,
                         TkResult format) {
  Tcl_Interp *interp = ctx->interp;
  if (ctx->failed) {
    ctx->failed = 0;
    zx_throw(r, ctx->exception);
  }
  if (status) {
    tk_failure(r, ctx, error);
  }
  if (format == TK_DISCARD) {
    return zx_null();
  }
  Tcl_Obj *result = tk.Tcl_GetObjResult(interp);
  if (format == TK_SCALAR) {
    if (result->typePtr && !strcmp(result->typePtr->name, "double")) {
      double number;
      if (tk.Tcl_GetDoubleFromObj(interp, result, &number)) {
        tk_failure(r, ctx, error);
      }
      return zx_number(number);
    }
    return tk_text(r, result);
  }
  if (format == TK_TEXT || format == TK_OPTIONAL_TEXT) {
    int length;
    const uint16_t *text = tk.Tcl_GetUnicodeFromObj(result, &length);
    return format == TK_OPTIONAL_TEXT && !length ? zx_null()
                                                 : zx_string(r, text, length);
  }
  int size;
  Tcl_Obj **items;
  if (tk.Tcl_ListObjGetElements(interp, result, &size, &items)) {
    tk_failure(r, ctx, error);
  }
  ZxValue values = zx_heap_value(r, ZX_ARRAY, (size_t)size);
  ZxRoots roots = {r->roots, &values, 1};
  r->roots = &roots;
  for (int i = 0; i < size; i++) {
    ZxValue item;
    if (format == TK_NUMBERS) {
      double number;
      if (tk.Tcl_GetDoubleFromObj(interp, items[i], &number)) {
        tk_failure(r, ctx, error);
      }
      item = zx_number(number);
    } else {
      item = tk_text(r, items[i]);
    }
    values.heap->items[i] = item;
  }
  r->roots = roots.parent;
  return values;
}

static ZxValue tk_bound(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  const ZxValue *captures = fn.heap->items;
  TkContext *ctx = zx_userdata_data(captures[0], &tk_class);
  int numeric = zx_truth(captures[2]);
  int status = tk_eval(r, ctx, captures + 3, fn.heap->length - 3, args, count, numeric);
  return tk_result(r, ctx, status, captures[1],
                   numeric ? TK_NUMBERS : TK_OPTIONAL_TEXT);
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
  /* Bind (interpreter, error constructor, numeric vector flag, Tcl words...).
   * Tcl commands such as canvas coords accept and return numeric vectors. */
  if (op == 7) {
    if (count < 5 || args[2].type != ZX_FUNCTION || args[3].type != ZX_BOOLEAN) {
      zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "Invalid Tcl command prefix");
    }
    return zx_native_closure(r, tk_bound, args + 1, count - 1);
  }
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
    if ((op != 2 && op != 3 && op != 8) || count < 3 || count > INT_MAX) {
      zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "Invalid Tk command");
    }
    status = tk_eval(r, ctx, NULL, 0, args + 2, count - 2, 0);
  }
  return tk_result(r, ctx, status, zx_void(),
                   op == 8   ? TK_SCALAR
                   : op == 3 ? TK_LIST
                   : op == 2 ? TK_TEXT
                             : TK_DISCARD);
}
#endif
