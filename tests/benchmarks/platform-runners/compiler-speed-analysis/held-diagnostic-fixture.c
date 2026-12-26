#include "compiler/semantics/checking/check.h"
#include "compiler/frontends/typescript/parser.h"
#include "compiler/codegen/encode.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* FLOW_DOUBT_DEFINITION */
/* SOLVER_UNDER_TEST */

/* A small checked tree covers effects that may leave the emitted image unchanged. */
static int snapshot(void) {
  Type number = {.kind = ZX_NUMBER}, string = {.kind = ZX_STRING},
       null = {.kind = ZX_NULL};
  Type *parameters[] = {&number};
  Type signature = {
      .kind = ZX_FUNCTION, .parameters = parameters, .arity = 1, .result = &number};
  Symbol source = {.type = &number}, field = {.type = &number},
         parameter = {.type = &number}, optional = {.type = &number, .held = &null};
  Node read = {.kind = N_NAME, .symbol = &source, .type = &number};
  FlowDoubt doubt = {.read = &read, .certain = 1, .name = &source, .type = &string};
  Node owner = {.kind = N_NAME},
       target = {.kind = N_GET, .a = &owner, .symbol = &field, .type = &number};
  Node assign = {
      .kind = N_BINARY, .text = "=", .a = &target, .b = &read, .type = &number};
  Node name = {.kind = N_NAME, .symbol = &parameter, .type = &number};
  Node param = {.kind = N_PARAM, .a = &name};
  Node callback = {.kind = N_FUNCTION, .type = &signature, .items = &param, .a = &read};
  Node argument = read, callee = {.kind = N_NAME};
  argument.next = &callback;
  Node call = {.kind = N_CALL, .a = &callee, .items = &argument, .type = &number};
  Node nullable = {.kind = N_NAME, .type = &number, .symbol = &optional};
  assign.next = &call;
  call.next = &nullable;
  Node tree = {.kind = N_BLOCK, .items = &assign};
  SourceModule module = {.source = {.path = "held.ts"}, .tree = &tree};
  Frontend frontend = {.modules = &module, .doubts = &doubt};
  frontend_held_types(&frontend);
  if (!read.loose || !field.held || !parameter.held || !nullable.nullable ||
      !target.loose || !call.loose || callback.type == &signature ||
      callback.type->parameters[0]->kind != TYPE_ANY) {
    return 1;
  }
  printf("%d %d %d %d %d %d %d %d %d\n", read.type->kind, field.held->kind,
         parameter.held->kind, nullable.nullable, target.type->kind, call.type->kind,
         callback.type->parameters[0]->kind, name.type->kind, assign.type->kind);
  source_free(&frontend.arena);
  return 0;
}

int main(void) {
  if (getenv("HELD_SNAPSHOT")) {
    return snapshot();
  }
  ZxRuntime runtime = {0}, loaded = {0};
  compiler_source(&runtime, "held.ts", getenv("ZIRAN_ROOT"), NULL, NULL, 0, NULL);
  CompilerImage image = zx_encode_graph(&runtime.program, &runtime, zx_void());
  zx_load(&loaded, image.data, image.length);
  FILE *out = fopen("out.zx", "wb");
  if (!out || !image.length ||
      fwrite(image.data, 1, image.length, out) != image.length || fclose(out)) {
    return 1;
  }
  zx_dispose(&loaded);
  zx_dispose(&runtime);
  return 0;
}
