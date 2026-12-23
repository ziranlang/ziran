/* Link with src/zx/context.c and build/libzx.a using -ffunction-sections,
   -fdata-sections and -Wl,--gc-sections. Exercise the generated C helpers. */
#include "zx/compiled.c"
#include <assert.h>

static void check_poll(int byte_limit) {
  ZxRuntime runtime = {0};
  ZxValue registers[4] = {0};
  ZxValue text = zx_utf8(&runtime, "literal");
  ZxValue global = zx_array(&runtime, &text, 1);
  ZxValue captured = zx_utf8(&runtime, "captured");
  ZxValue cell = zx_cell(&runtime, captured);
  ZxModule module = {.slots = 1, .globals = &global};
  ZxFunction fn = {.captures = 1};
  runtime.program = (ZxProgram){.functions = &fn,
                                .function_count = 1,
                                .modules = &module,
                                .module_count = 1,
                                .strings = &text,
                                .string_count = 1};
  Invocation ctx = {.runtime = &runtime};
  ctx.native.frame = (ZxFrame){.registers = registers,
                               .nregisters = 4,
                               .closure = zx_closure(&runtime, 0, &cell, 1)};
  runtime.frame = &ctx.native.frame;
  zx_array(&runtime, NULL, 0);
  size_t before = runtime.heap_count;
  runtime.next_collection = byte_limit ? SIZE_MAX : before - 1;
  runtime.next_collection_bytes = byte_limit ? 1 : 0;
  assert(!byte_limit || runtime.allocation_bytes > 0);
  zx_op_LINE(&ctx, (uint32_t[]){37}, 1);
  zx_op_STRING(&ctx, (uint32_t[]){0, 0}, 2);
  zx_op_GLOBAL_GET(&ctx, (uint32_t[]){1, 0, 0}, 3);
  zx_op_CAPTURE_GET(&ctx, (uint32_t[]){2, 0}, 2);
  assert(runtime.heap_count == before && ctx.native.frame.line == 37);
  /* Drop the original references. The next poll must keep the copies alive. */
  text = global = *cell.heap->items = zx_void();
  before -= zx_runs_unused(&runtime);
  zx_ir_poll(&ctx);
  assert(runtime.heap_count == before - 1);
  assert(registers[0].heap->text[0] == 'l');
  assert(registers[1].heap->items[0].heap == registers[0].heap);
  assert(registers[2].heap->text[0] == 'c');
  runtime.next_collection = 0;
  zx_op_ARRAY(&ctx, (uint32_t[]){3, 2}, 2);
  assert(runtime.next_collection > 0 &&
         registers[3].heap->items[0].heap == captured.heap);
  runtime.program = (ZxProgram){0};
  runtime.frame = NULL;
  zx_dispose(&runtime);
}

int main(void) {
  check_poll(0);
  check_poll(1);
  puts("PASS native metadata reads, both heap limits, roots and allocation poll");
  return 0;
}
