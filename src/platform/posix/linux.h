#ifndef ZIRAN_POSIX_LINUX_H
#define ZIRAN_POSIX_LINUX_H

#include "../../zx/numeric_views.h"
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

/* Kernel pointers refer to rooted byte views, never to C99 block addresses.
   Nested ABI structures describe their pointer fields explicitly. Patch those
   fields only during the syscall and restore them before entering ZX again. */
typedef struct {
  unsigned char *location;
  uintptr_t pointer;
  unsigned char original[sizeof(uintptr_t)];
} LinuxPointer;

typedef struct {
  ZxValue view;
  const void *storage;
  size_t length;
} LinuxBuffer;

typedef struct {
  ZxRuntime *runtime;
  ZxRoots roots;
  ZxValue rooted[256];
  LinuxBuffer buffers[70];
  size_t buffer_count;
  char *strings[64];
  size_t string_count;
  LinuxPointer pointers[64];
  size_t pointer_count;
} LinuxArguments;

static void linux_arguments_free(LinuxArguments *arguments) {
  arguments->runtime->roots = arguments->roots.parent;
  for (size_t i = 0; i < arguments->string_count; i++) {
    free(arguments->strings[i]);
  }
}

static void linux_argument_error(LinuxArguments *arguments, const char *message) {
  linux_arguments_free(arguments);
  zx_error("Linux syscall: %s", message);
}

static void linux_root(LinuxArguments *arguments, ZxValue value) {
  if (arguments->roots.count == 256) {
    linux_argument_error(arguments, "too many descriptor values");
  }
  arguments->rooted[arguments->roots.count++] = value;
}

static void linux_buffer(LinuxArguments *arguments, ZxValue view, const void *storage,
                         size_t length) {
  if (arguments->buffer_count == 70) {
    linux_argument_error(arguments, "too many buffer arguments");
  }
  arguments->buffers[arguments->buffer_count++] = (LinuxBuffer){view, storage, length};
}

static ZxValue linux_read_property(ZxRuntime *runtime, ZxValue function,
                                   const ZxValue *values, size_t count) {
  (void)function;
  (void)count;
  return zx_get(runtime, values[0], values[1]);
}

static ZxValue linux_property(LinuxArguments *arguments, ZxValue object,
                              const char *name) {
  ZxRuntime *runtime = arguments->runtime;
  ZxValue values[] = {object, zx_void()}, result;
  ZxRoots roots = {runtime->roots, values, 2};
  runtime->roots = &roots;
  values[1] = zx_utf8(runtime, name);
  ZxValue getter = zx_native_closure(runtime, linux_read_property, NULL, 0);
  int ok = zx_protected_call(runtime, getter, values, 2, &result);
  runtime->roots = roots.parent;
  if (!ok) {
    linux_arguments_free(arguments);
    zx_throw(runtime, result);
  }
  return result;
}

static int linux_integer(ZxValue value, double low, double high) {
  return value.type == ZX_NUMBER && isfinite(value.number) && value.number >= low &&
         value.number <= high && floor(value.number) == value.number;
}

static uintptr_t linux_argument(ZxRuntime *runtime, LinuxArguments *arguments,
                                ZxValue value, unsigned depth) {
  linux_root(arguments, value);
  if (depth > 8) {
    linux_argument_error(arguments, "pointer descriptors are nested too deeply");
  }
  if (value.type == ZX_NULL) {
    return 0;
  }
  if (linux_integer(value, sizeof(long) == 8 ? -9007199254740991.0 : LONG_MIN,
                    sizeof(long) == 8 ? 9007199254740991.0 : UINT32_MAX)) {
    return (uintptr_t)(int64_t)value.number;
  }
  if (value.type == ZX_STRING) {
    if (arguments->string_count == 64) {
      linux_argument_error(arguments, "too many string arguments");
    }
    size_t length;
    char *text = zx_to_utf8_bytes(runtime, value, &length);
    arguments->strings[arguments->string_count++] = text;
    if (memchr(text, 0, length)) {
      linux_argument_error(arguments, "path strings cannot contain NUL bytes");
    }
    return (uintptr_t)text;
  }
  if (value.type == ZX_ARRAY && value.heap->length == 2) {
    ZxValue low = value.heap->items[0], high = value.heap->items[1];
    if (!linux_integer(low, 0, UINT32_MAX) || !linux_integer(high, 0, UINT32_MAX)) {
      linux_argument_error(arguments, "word pairs need two unsigned 32-bit integers");
    }
    uint64_t bits = (uint32_t)low.number | ((uint64_t)(uint32_t)high.number << 32);
    if (sizeof(uintptr_t) < 8 && bits > UINTPTR_MAX) {
      linux_argument_error(arguments, "word pair exceeds this host's ABI width");
    }
    return (uintptr_t)bits;
  }
  int kind;
  size_t length;
  const void *storage = zx_numeric_elements(value, &kind, &length);
  if (storage && kind == ZX_TA_U8) {
    linux_buffer(arguments, value, storage, length);
    return (uintptr_t)storage;
  }
  if (value.type != ZX_OBJECT) {
    linux_argument_error(arguments,
                         "expected an integer, word pair, string or byte buffer");
  }
  ZxValue buffer = linux_property(arguments, value, "buffer");
  linux_root(arguments, buffer);
  storage = zx_numeric_elements(buffer, &kind, &length);
  if (!storage || kind != ZX_TA_U8) {
    linux_argument_error(arguments, "buffer descriptor requires a Uint8Array");
  }
  linux_buffer(arguments, buffer, storage, length);
  ZxValue offset = linux_property(arguments, value, "offset");
  size_t start = 0;
  if (offset.type != ZX_VOID) {
    if (!linux_integer(offset, 0, length)) {
      linux_argument_error(arguments, "buffer offset is outside the view");
    }
    start = (size_t)offset.number;
  }
  ZxValue pointers = linux_property(arguments, value, "pointers");
  linux_root(arguments, pointers);
  if (pointers.type != ZX_VOID) {
    if (pointers.type != ZX_ARRAY) {
      linux_argument_error(arguments, "pointer fields require an array");
    }
    for (size_t i = 0; i < pointers.heap->length; i++) {
      ZxValue entry = pointers.heap->items[i];
      if (entry.type != ZX_ARRAY || entry.heap->length != 2 ||
          length < sizeof(uintptr_t) ||
          !linux_integer(entry.heap->items[0], 0, length - sizeof(uintptr_t))) {
        linux_argument_error(arguments, "pointer field lies outside the buffer");
      }
      unsigned char *location =
          (unsigned char *)storage + (size_t)entry.heap->items[0].number;
      uintptr_t target =
          linux_argument(runtime, arguments, entry.heap->items[1], depth + 1);
      for (size_t k = 0; k < arguments->pointer_count; k++) {
        uintptr_t previous = (uintptr_t)arguments->pointers[k].location;
        uintptr_t current = (uintptr_t)location;
        if (current < previous + sizeof(uintptr_t) &&
            previous < current + sizeof(uintptr_t)) {
          linux_argument_error(arguments, "pointer fields overlap");
        }
      }
      if (arguments->pointer_count == 64) {
        linux_argument_error(arguments, "too many pointer fields");
      }
      LinuxPointer *patch = &arguments->pointers[arguments->pointer_count++];
      patch->location = location;
      patch->pointer = target;
    }
  }
  return (uintptr_t)storage + start;
}

static long linux_number(ZxRuntime *runtime, ZxValue name) {
  if (linux_integer(name, 0, INT_MAX)) {
    return (long)name.number;
  }
  if (name.type != ZX_STRING) {
    zx_error("Linux syscall requires a name or syscall number");
  }
  size_t length;
  char *text = zx_to_utf8_bytes(runtime, name, &length);

  static const struct {
    const char *name;
    long number;
  } calls[] = {

#define ZX_LINUX_SYSCALL(symbol) {#symbol, __NR_##symbol},
#include "linux_syscalls.h"
#undef ZX_LINUX_SYSCALL
  };
  long number = -1;
  size_t low = 0, high = sizeof calls / sizeof *calls;
  if (!memchr(text, 0, length)) {
    while (low < high) {
      size_t middle = low + (high - low) / 2;
      int order = strcmp(text, calls[middle].name);
      if (!order) {
        number = calls[middle].number;
        break;
      }
      if (order < 0) {
        high = middle;
      } else {
        low = middle + 1;
      }
    }
  }
  free(text);
  return number;
}

static ZxValue linux_abi(ZxRuntime *runtime, ZxValue function, const ZxValue *values,
                         size_t count) {
  (void)function;
  (void)values;
  if (count) {
    zx_error("Linux ABI query takes no arguments");
  }
#if defined(__x86_64__) && defined(__ILP32__)
  const char *architecture = "x32";
#elif defined(__x86_64__)
  const char *architecture = "x86_64";
#elif defined(__i386__)
  const char *architecture = "i386";
#elif defined(__aarch64__)
  const char *architecture = "aarch64";
#elif defined(__arm__)
  const char *architecture = "arm";
#elif defined(__riscv)
  const char *architecture = "riscv";
#else
  const char *architecture = "unknown";
#endif
  unsigned int endian = 1;
  ZxValue fields[8] = {0};
  ZxRoots roots = {runtime->roots, fields, 8};
  runtime->roots = &roots;
  fields[0] = zx_utf8(runtime, "architecture");
  fields[1] = zx_utf8(runtime, "pointerBytes");
  fields[2] = zx_utf8(runtime, "longBytes");
  fields[3] = zx_utf8(runtime, "byteOrder");
  fields[4] = zx_utf8(runtime, architecture);
  fields[5] = zx_number(sizeof(void *));
  fields[6] = zx_number(sizeof(long));
  fields[7] = zx_utf8(runtime, *(unsigned char *)&endian ? "little" : "big");
  ZxValue result = zx_object(runtime, fields, fields + 4, 4);
  runtime->roots = roots.parent;
  return result;
}

static ZxValue linux_syscall(ZxRuntime *runtime, ZxValue function,
                             const ZxValue *values, size_t count) {
  (void)function;
  if (count != 2 || values[1].type != ZX_ARRAY || values[1].heap->length > 6) {
    zx_error("Linux syscall requires a name and up to six arguments");
  }
  long number = linux_number(runtime, values[0]);
  LinuxArguments arguments = {.runtime = runtime};
  arguments.roots = (ZxRoots){runtime->roots, arguments.rooted, 0};
  runtime->roots = &arguments.roots;
  uintptr_t words[6] = {0};
  size_t argument_count = values[1].heap->length;
  ZxValue inputs[6];
  for (size_t i = 0; i < argument_count; i++) {
    inputs[i] = values[1].heap->items[i];
    linux_root(&arguments, inputs[i]);
  }
  for (size_t i = 0; i < argument_count; i++) {
    words[i] = linux_argument(runtime, &arguments, inputs[i], 0);
  }
  /* Descriptor getters may execute ZX. Recheck every borrowed view after all
     getters finish, before touching storage or entering the kernel. */
  for (size_t i = 0; i < arguments.buffer_count; i++) {
    LinuxBuffer *buffer = &arguments.buffers[i];
    int kind;
    size_t length;
    const void *storage = zx_numeric_elements(buffer->view, &kind, &length);
    if (storage != buffer->storage || kind != ZX_TA_U8 || length != buffer->length) {
      linux_argument_error(&arguments, "buffer changed while resolving arguments");
    }
  }
  for (size_t i = 0; i < arguments.pointer_count; i++) {
    LinuxPointer *patch = &arguments.pointers[i];
    memcpy(patch->original, patch->location, sizeof patch->original);
    memcpy(patch->location, &patch->pointer, sizeof patch->pointer);
  }
  errno = 0;
  long result = number < 0 ? -1
                           : syscall(number, words[0], words[1], words[2], words[3],
                                     words[4], words[5]);
  int error = number < 0 ? ENOSYS : result == -1 ? errno : 0;
  for (size_t i = 0; i < arguments.pointer_count; i++) {
    LinuxPointer *patch = &arguments.pointers[i];
    memcpy(patch->location, patch->original, sizeof patch->original);
  }
  linux_arguments_free(&arguments);
  /* ILP32 addresses above INT_MAX are valid results. Preserve the raw
     register width on success, and keep -1 sign-extended for errno. */
  int64_t returned = error               ? -1
                     : sizeof(long) == 4 ? (int64_t)(uint32_t)result
                                         : result;
  uint64_t bits = (uint64_t)returned;
  ZxValue fields[8] = {0};
  ZxRoots roots = {runtime->roots, fields, 8};
  runtime->roots = &roots;
  fields[0] = zx_utf8(runtime, "value");
  fields[1] = zx_utf8(runtime, "error");
  fields[2] = zx_utf8(runtime, "low");
  fields[3] = zx_utf8(runtime, "high");
  fields[4] = returned >= -9007199254740991LL && returned <= 9007199254740991LL
                  ? zx_number((double)returned)
                  : zx_void();
  fields[5] = zx_number(error);
  fields[6] = zx_number((uint32_t)bits);
  fields[7] = zx_number((uint32_t)(bits >> 32));
  ZxValue object = zx_object(runtime, fields, fields + 4, 4);
  runtime->roots = roots.parent;
  return object;
}

#endif
