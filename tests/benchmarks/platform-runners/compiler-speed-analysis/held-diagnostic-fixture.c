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

/* The second return must widen an existing result in the same bucket. */
static int replacement(void) {
  Type number = {.kind = ZX_NUMBER}, string = {.kind = ZX_STRING},
       boolean = {.kind = ZX_BOOLEAN};
  Type signature = {.kind = ZX_FUNCTION, .result = &number};
  Node left = {.kind = N_NAME, .type = &string, .loose = 1};
  Node right = {.kind = N_NAME, .type = &boolean, .loose = 1};
  Node second = {.kind = N_RETURN, .a = &right};
  Node first = {.kind = N_RETURN, .a = &left, .next = &second};
  Node body = {.kind = N_BLOCK, .items = &first};
  Node function = {.kind = N_FUNCTION, .type = &signature, .a = &body};
  Symbol symbol = {.type = &signature, .declaration = &function};
  Node callee = {.kind = N_NAME, .symbol = &symbol, .type = &signature};
  Node call = {.kind = N_CALL, .type = &number, .a = &callee, .next = &function};
  Node tree = {.kind = N_BLOCK, .items = &call};
  SourceModule module = {.source = {.path = "held.ts"}, .tree = &tree};
  FlowDoubt doubt = {.read = &left, .certain = 1, .name = &symbol, .type = &signature};
  Frontend frontend = {.modules = &module, .doubts = &doubt};
  frontend_held_types(&frontend);
  if (!call.loose || call.type->kind != TYPE_UNION ||
      !check_covers(&number, call.type) || !check_covers(&string, call.type) ||
      !check_covers(&boolean, call.type)) {
    return 1;
  }
  printf("%d %d %d %d\n", call.loose, call.type->kind, call.type->element->kind,
         call.type->result->kind);
  source_free(&frontend.arena);
  return 0;
}

int main(void) {
  if (getenv("HELD_SNAPSHOT")) {
    return !strcmp(getenv("HELD_SNAPSHOT"), "replacement") ? replacement() : snapshot();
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
