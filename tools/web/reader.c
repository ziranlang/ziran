/* The browser uses the same ZX03 verifier and lowering as the native runner.
 * One Wasm instance owns a single decode, including its temporary graph.
 * The flat register records are the transfer layout for the JS execution IR. */
#include "zx/encode.h"
#include "zx/heap.h"
#include <stdlib.h>

__attribute__((import_module("zx"), import_name("error"))) void
reader_error(const char *message);

void zx_raise_message(const char *message) {
  reader_error(message);
  __builtin_trap();
}

void zx_report_error(const char *message) {
  reader_error(message);
}

const unsigned char *read_graph(const unsigned char *bytes, size_t size,
                                size_t *length) {
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, size);
  CompilerImage records = compiler_image(&runtime.program, 0);
  *length = records.length;
  return records.data;
}
