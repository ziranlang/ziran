/* Count decoded instructions and frame slots without executing the image. */
#include "zx/image.h"
#include "zx/runtime.h"
#include "zx/opcodes.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
  FILE *file = argc == 2 ? fopen(argv[1], "rb") : NULL;
  if (!file || fseek(file, 0, SEEK_END)) {
    return 2;
  }
  long size = ftell(file);
  if (size <= 0 || fseek(file, 0, SEEK_SET)) {
    return 2;
  }
  unsigned char *bytes = malloc((size_t)size);
  if (!bytes || fread(bytes, 1, size, file) != (size_t)size || fclose(file)) {
    return 2;
  }
  ZxRuntime runtime = {0};
  zx_load_static(&runtime, bytes, size);
  size_t moves = 0, instructions = 0, slots = 0;
  for (uint32_t i = 0; i < runtime.program.function_count; ++i) {
    const ZxFunction *fn = runtime.program.functions + i;
    instructions += fn->length;
    slots += fn->registers;
    for (uint32_t pc = 0; pc < fn->length; ++pc) {
      moves += fn->code[pc].op == ZX_OP_MOVE;
    }
  }
  printf("%u functions, %zu instructions, %zu moves, %zu slots\n",
         runtime.program.function_count, instructions, moves, slots);
  zx_dispose(&runtime);
  free(bytes);
  return 0;
}
