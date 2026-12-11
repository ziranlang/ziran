#include "library.h"
#include "process.h"
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* File handles keep libc stream ownership separate from Lua reachability.
   The registry retains only the defaults and standard streams; ordinary
   files and line iterators close when their last Lua reference is collected. */
typedef struct {
  FILE *stream;
  int standard;
  int pipe;
  int status;
  char *command;
  char mode[2];
} LuaFile;

static int close_stream(LuaFile *file) {
  FILE *stream = file->stream;
  file->stream = NULL;
  if (file->pipe) {
    return lua_process_close(stream, file->command, file->mode, file->status);
  }
  return fclose(stream);
}

static void finalize(void *data) {
  LuaFile *file = data;
  if (file->stream && !file->standard) {
    close_stream(file);
  }
  free(file->command);
  free(file);
}

static const ZxClass file_class = {"file", finalize, NULL};

static ZxValue state(ZxRuntime *r) {
  return zx_table_get_text(r, zx_lua_registry(r), "io.state");
}

static ZxValue field(ZxRuntime *r, ZxValue table, const char *name) {
  return zx_table_get_text(r, table, name);
}

static LuaFile *check_file(ZxRuntime *r, ZxValue value, const char *function) {
  LuaFile *file = zx_userdata_data(value, &file_class);
  if (!file) {
    lua_type_error(0, function, "FILE*", value);
  }
  if (!file->stream) {
    if (!lua_caller_frame(r)) {
      zx_throw(r, lua_text(r, "attempt to use a closed file"));
    }
    zx_error("attempt to use a closed file");
  }
  return file;
}

static ZxValue file_result(ZxRuntime *r, int ok, const char *name) {
  if (ok) {
    return zx_boolean(1);
  }
  int code = errno;
  char message[1024];
  snprintf(message, sizeof message, "%s%s%s", name ? name : "", name ? ": " : "",
           strerror(code));
  ZxValue values[] = {zx_void(), lua_text(r, message), zx_number(code)};
  return lua_values(r, values, 3);
}

static ZxValue new_file(ZxRuntime *r, FILE *stream, int standard) {
  LuaFile *file = calloc(1, sizeof *file);
  if (!file) {
    if (!standard) {
      fclose(stream);
    }
    zx_error("out of memory");
  }
  file->stream = stream;
  file->standard = standard;
  return zx_userdata(r, &file_class, file, field(r, state(r), "metatable"));
}

static ZxValue open_file(ZxRuntime *r, const char *name, const char *mode) {
  FILE *stream = fopen(name, mode);
  return stream ? new_file(r, stream, 0) : file_result(r, 0, name);
}

static ZxValue close_file(ZxRuntime *r, ZxValue value) {
  LuaFile *file = check_file(r, value, "close");
  if (file->standard) {
    ZxValue values[] = {zx_void(), lua_text(r, "cannot close standard file")};
    return lua_values(r, values, 2);
  }
  int status = close_stream(file);
  // Lua 5.1 reports successful pipe cleanup independently of child exit status.
  return file_result(r, file->pipe ? status != -1 : status == 0, NULL);
}

static ZxValue file_close(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return close_file(r, lua_argument(args, n, 0));
}

static ZxValue io_close(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue value = lua_argument(args, n, 0);
  return close_file(r, lua_is_nil(value) ? field(r, state(r), "output") : value);
}

static ZxValue file_gc(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  LuaFile *file = zx_userdata_data(lua_argument(args, n, 0), &file_class);
  if (file && file->stream && !file->standard) {
    close_stream(file);
  }
  return zx_void();
}

static ZxValue file_tostring(ZxRuntime *r, ZxValue self, const ZxValue *args,
                             size_t n) {
  (void)self;
  LuaFile *file = zx_userdata_data(lua_argument(args, n, 0), &file_class);
  char text[80];
  if (!file || !file->stream) {
    return lua_text(r, "file (closed)");
  }
  snprintf(text, sizeof text, "file (%p)", (void *)file->stream);
  return lua_text(r, text);
}

static ZxValue io_open(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  char *name = lua_check_bytes(r, args, n, 0, NULL, "open");
  char *mode = lua_optional_bytes(r, args, n, 1, "r", NULL, "open");
  ZxValue result = open_file(r, name, mode);
  free(mode);
  free(name);
  return result;
}

static ZxValue io_tmpfile(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  (void)args;
  (void)n;
  FILE *stream = tmpfile();
  return stream ? new_file(r, stream, 0) : file_result(r, 0, NULL);
}

static ZxValue io_popen(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  char *command = lua_check_bytes(r, args, n, 0, NULL, "popen");
  char *mode = lua_optional_bytes(r, args, n, 1, "r", NULL, "popen");
  if (strcmp(mode, "r") && strcmp(mode, "w")) {
    free(command);
    free(mode);
    lua_argument_error(1, "popen", "invalid mode");
  }
  int status = 0;
  FILE *stream = lua_process_open(command, mode, &status);
  if (!stream) {
    ZxValue result = file_result(r, 0, command);
    free(command);
    free(mode);
    return result;
  }
  ZxValue value = new_file(r, stream, 0);
  LuaFile *file = zx_userdata_data(value, &file_class);
  file->pipe = 1;
  file->command = command;
  file->mode[0] = mode[0];
  file->status = status;
  free(mode);
  return value;
}

static ZxValue io_type(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  LuaFile *file = zx_userdata_data(lua_argument(args, n, 0), &file_class);
  return file ? lua_text(r, file->stream ? "file" : "closed file") : zx_void();
}

static ZxValue default_file(ZxRuntime *r, const ZxValue *args, size_t n,
                            const char *which, const char *mode) {
  ZxValue value = lua_argument(args, n, 0);
  if (!lua_is_nil(value)) {
    if (value.type == ZX_STRING || value.type == ZX_NUMBER) {
      char *name = lua_check_bytes(r, args, n, 0, NULL, which);
      value = zx_lua_first(open_file(r, name, mode));
      if (lua_is_nil(value)) {
        int code = errno;
        free(name);
        lua_argument_error(0, which, strerror(code));
      }
      free(name);
    } else {
      check_file(r, value, which);
    }
    zx_table_set(r, state(r), lua_text(r, which), value);
  }
  return field(r, state(r), which);
}

static ZxValue io_input(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return default_file(r, args, n, "input", "r");
}

static ZxValue io_output(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return default_file(r, args, n, "output", "w");
}

static ZxValue flush(ZxRuntime *r, ZxValue value) {
  LuaFile *file = check_file(r, value, "flush");
  return file_result(r, fflush(file->stream) == 0, NULL);
}

static ZxValue file_flush(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return flush(r, lua_argument(args, n, 0));
}

static ZxValue io_flush(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  (void)args;
  (void)n;
  return flush(r, field(r, state(r), "output"));
}

static ZxValue write_values(ZxRuntime *r, ZxValue value, const ZxValue *args,
                            size_t n) {
  LuaFile *file = check_file(r, value, "write");
  for (size_t i = 0; i < n; i++) {
    if (args[i].type != ZX_STRING && args[i].type != ZX_NUMBER) {
      lua_type_error(i, "write", "string", args[i]);
    }
    size_t length;
    char *bytes = lua_check_bytes(r, args, n, i, &length, "write");
    int ok;
    if (file->stream == stdout && r->write) {
      r->write(r->host, bytes, length);
      ok = 1;
    } else {
      ok = fwrite(bytes, 1, length, file->stream) == length;
    }
    free(bytes);
    if (!ok) {
      return file_result(r, 0, NULL);
    }
  }
  return zx_boolean(1);
}

static ZxValue file_write(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return write_values(r, lua_argument(args, n, 0), n ? args + 1 : args, n ? n - 1 : 0);
}

static ZxValue io_write(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return write_values(r, field(r, state(r), "output"), args, n);
}

static ZxValue file_seek(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  LuaFile *file = check_file(r, lua_argument(args, n, 0), "seek");
  char *mode = lua_optional_bytes(r, args, n, 1, "cur", NULL, "seek");
  int origin = !strcmp(mode, "set")   ? SEEK_SET
               : !strcmp(mode, "cur") ? SEEK_CUR
               : !strcmp(mode, "end") ? SEEK_END
                                      : -1;
  free(mode);
  if (origin < 0) {
    lua_argument_error(1, "seek", "invalid option");
  }
  double offset = lua_optional_number(args, n, 2, 0, "seek");
  if (!isfinite(offset) || offset < (double)LONG_MIN || offset >= -(double)LONG_MIN) {
    lua_argument_error(2, "seek", "offset out of range");
  }
  if (fseek(file->stream, (long)offset, origin)) {
    return file_result(r, 0, NULL);
  }
  long position = ftell(file->stream);
  return position < 0 ? file_result(r, 0, NULL) : zx_number((double)position);
}

static ZxValue file_setvbuf(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  LuaFile *file = check_file(r, lua_argument(args, n, 0), "setvbuf");
  char *mode = lua_check_bytes(r, args, n, 1, NULL, "setvbuf");
  int buffering = !strcmp(mode, "no")     ? _IONBF
                  : !strcmp(mode, "full") ? _IOFBF
                  : !strcmp(mode, "line") ? _IOLBF
                                          : -1;
  free(mode);
  if (buffering < 0) {
    lua_argument_error(1, "setvbuf", "invalid option");
  }
  long long size = lua_optional_integer(args, n, 2, BUFSIZ, "setvbuf");
  if (size < 0 || (unsigned long long)size > SIZE_MAX) {
    lua_argument_error(2, "setvbuf", "size out of range");
  }
  return file_result(r, setvbuf(file->stream, NULL, buffering, (size_t)size) == 0,
                     NULL);
}

/* Grow only as data arrives, including for a read count larger than the file. */
static ZxValue read_bytes(ZxRuntime *r, FILE *stream, size_t limit, int line) {
  char *bytes = NULL;
  size_t used = 0, capacity = 0;
  int character = EOF;
  while (used < limit) {
    character = fgetc(stream);
    if (character == EOF || (line && character == '\n')) {
      break;
    }
    if (used == capacity) {
      size_t next = capacity ? capacity * 2 : 256;
      if (next < capacity) {
        free(bytes);
        zx_error("file too large");
      }
      char *grown = realloc(bytes, next);
      if (!grown) {
        free(bytes);
        zx_error("out of memory");
      }
      bytes = grown;
      capacity = next;
    }
    bytes[used++] = (char)character;
  }
  ZxValue value = line && !used && character == EOF ? zx_void()
                  : !line && limit != SIZE_MAX && !used
                      ? zx_void()
                      : zx_lua_string(r, bytes ? bytes : "", used);
  free(bytes);
  return value;
}

static void check_formats(ZxRuntime *r, const ZxValue *args, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (args[i].type == ZX_NUMBER) {
      double size = args[i].number;
      if (!isfinite(size) || size < 0 || size >= (double)SIZE_MAX) {
        lua_argument_error(i, "read", "invalid format");
      }
    } else {
      size_t length;
      char *format = lua_check_bytes(r, args, n, i, &length, "read");
      int valid =
          length == 2 && format[0] == '*' && format[1] && strchr("nla", format[1]);
      free(format);
      if (!valid) {
        lua_argument_error(i, "read", "invalid format");
      }
    }
  }
}

static ZxValue read_values(ZxRuntime *r, ZxValue value, const ZxValue *args, size_t n) {
  LuaFile *file = check_file(r, value, "read");
  check_formats(r, args, n);
  size_t count = n ? n : 1;
  ZxValue *values = calloc(count, sizeof *values);
  if (!values) {
    zx_error("out of memory");
  }
  ZxRoots roots = {r->roots, values, count};
  r->roots = &roots;
  clearerr(file->stream);
  size_t used = 0;
  for (size_t i = 0; i < count; i++) {
    if (n && args[i].type == ZX_NUMBER) {
      size_t limit = (size_t)args[i].number;
      if (!limit) {
        int c = fgetc(file->stream);
        if (c != EOF) {
          ungetc(c, file->stream);
        }
        values[used++] = c == EOF ? zx_void() : lua_text(r, "");
      } else {
        values[used++] = read_bytes(r, file->stream, limit, 0);
      }
    } else {
      char *format = n ? lua_check_bytes(r, args, n, i, NULL, "read") : NULL;
      char kind = format ? format[1] : 'l';
      free(format);
      if (kind == 'n') {
        double number;
        values[used++] =
            fscanf(file->stream, "%lf", &number) == 1 ? zx_number(number) : zx_void();
      } else {
        values[used++] = read_bytes(r, file->stream, SIZE_MAX, kind == 'l');
      }
    }
    if (lua_is_nil(values[used - 1])) {
      break;
    }
  }
  ZxValue result =
      ferror(file->stream) ? file_result(r, 0, NULL) : lua_values(r, values, used);
  r->roots = roots.parent;
  free(values);
  return result;
}

static ZxValue file_read(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return read_values(r, lua_argument(args, n, 0), n ? args + 1 : args, n ? n - 1 : 0);
}

static ZxValue io_read(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return read_values(r, field(r, state(r), "input"), args, n);
}

static ZxValue next_line(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)args;
  (void)n;
  ZxValue value = self.heap->items[0];
  LuaFile *file = check_file(r, value, "lines");
  ZxValue line = read_bytes(r, file->stream, SIZE_MAX, 1);
  if (ferror(file->stream)) {
    zx_error("%s", strerror(errno));
  }
  if (lua_is_nil(line) && zx_lua_truth(self.heap->items[1])) {
    close_file(r, value);
  }
  return line;
}

static ZxValue line_iterator(ZxRuntime *r, ZxValue value, int close) {
  check_file(r, value, "lines");
  ZxValue captures[] = {value, zx_boolean(close)};
  return zx_native_closure(r, next_line, captures, 2);
}

static ZxValue file_lines(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return line_iterator(r, lua_argument(args, n, 0), 0);
}

static ZxValue io_lines(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (lua_is_nil(lua_argument(args, n, 0))) {
    return line_iterator(r, field(r, state(r), "input"), 0);
  }
  char *name = lua_check_bytes(r, args, n, 0, NULL, "lines");
  FILE *stream = fopen(name, "r");
  if (!stream) {
    int code = errno;
    free(name);
    lua_argument_error(0, "lines", strerror(code));
  }
  free(name);
  return line_iterator(r, new_file(r, stream, 0), 1);
}

static const LuaFunctionEntry file_functions[] = {
    {"close", file_close}, {"flush", file_flush}, {"lines", file_lines},
    {"read", file_read},   {"seek", file_seek},   {"setvbuf", file_setvbuf},
    {"write", file_write}, {NULL, NULL}};

static const LuaFunctionEntry io_functions[] = {
    {"close", io_close}, {"flush", io_flush}, {"input", io_input},
    {"lines", io_lines}, {"open", io_open},   {"output", io_output},
    {"popen", io_popen}, {"read", io_read},   {"tmpfile", io_tmpfile},
    {"type", io_type},   {"write", io_write}, {NULL, NULL}};

void lua_open_io(ZxRuntime *r, ZxValue globals) {
  ZxValue registry = zx_lua_registry(r);
  ZxValue storage = zx_table(r, 0, 5);
  zx_table_set(r, registry, lua_text(r, "io.state"), storage);
  ZxValue methods = zx_table(r, 0, 10);
  zx_table_set(r, storage, lua_text(r, "metatable"), methods);
  lua_set_functions(r, methods, file_functions);
  zx_table_set(r, methods, lua_text(r, "__index"), methods);
  zx_table_set(r, methods, lua_text(r, "__gc"), zx_native_closure(r, file_gc, NULL, 0));
  zx_table_set(r, methods, lua_text(r, "__tostring"),
               zx_native_closure(r, file_tostring, NULL, 0));
  ZxValue io = lua_library(r, globals, "io", io_functions);
  ZxValue input = new_file(r, stdin, 1);
  zx_table_set(r, storage, lua_text(r, "input"), input);
  zx_table_set(r, io, lua_text(r, "stdin"), input);
  ZxValue output = new_file(r, stdout, 1);
  zx_table_set(r, storage, lua_text(r, "output"), output);
  zx_table_set(r, io, lua_text(r, "stdout"), output);
  zx_table_set(r, io, lua_text(r, "stderr"), new_file(r, stderr, 1));
}
