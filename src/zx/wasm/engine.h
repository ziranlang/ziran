#ifndef ZIRAN_ZX_WASM_ENGINE_H
#define ZIRAN_ZX_WASM_ENGINE_H
#include "zx/runtime.h"

/* What generated code calls in the engine. CTX is the running invocation of
   compiled.c, and every function follows the interpreter's rules. */

/* Offsets in the invocation: the line being run and the running closure. */
extern const uint32_t zx_wasm_line_offset, zx_wasm_closure_offset;
#ifdef ZX_RESUMABLE
/* And the instruction whose call may wait. */
extern const uint32_t zx_wasm_at_offset;
#endif
/* The function that carries out instruction OP, as a table index. */
uint32_t zx_wasm_operation(uint32_t op);
void zx_wasm_call(void *ctx, const uint32_t *operands, uint32_t count);
void zx_wasm_method(void *ctx, const uint32_t *operands, uint32_t count);
int zx_wasm_truth(void *ctx, uint32_t slot);
/* The value that instruction PC takes is not of its declared type. */
void zx_wasm_unbox(void *ctx, uint32_t pc);
/* A data field of a record without a side index, or NULL. PLACE remembers its
   position for the next time. */
ZxValue *zx_wasm_field(const ZxValue *object, const ZxValue *key, uint32_t *place);
/* The same for a store: NULL for a field that holds one kind of number only. */
ZxValue *zx_wasm_stored_field(const ZxValue *object, const ZxValue *key,
                              uint32_t *place);
/* Zero when the element needs the general way. */
int zx_wasm_element_get(const ZxValue *object, double key, ZxValue *to);
int zx_wasm_view_length(const ZxRuntime *r, const ZxValue *view, ZxValue *to);
int zx_wasm_element_set(const ZxValue *object, double key, const ZxValue *from);
void zx_wasm_memory_check(ZxMemory *, uint32_t address, uint32_t width, uint32_t line,
                          uint32_t id);
uint32_t zx_wasm_word(double);
double zx_wasm_remainder(double, double);
double zx_wasm_power(double, double);
double zx_wasm_fmod(double, double);
float zx_wasm_fmodf(float, float);

/* DATA is Asyncify's {position, end}. Both run while the stack unwinds or is
   built again, so they must not be prepared for suspension themselves. PLACE is the
   instruction where the call stopped. */
void zx_wasm_suspended(uint32_t *data, uint32_t function, uint32_t place);
uint32_t zx_wasm_resume_slot(uint32_t *data, uint32_t function);

/* Added to a place where the interpreter was running the rest of the call. */
#define ZX_WASM_REST (UINT32_C(1) << 31)

/* The call that zx_wasm_resume_slot found: OPERATION is the engine function that
   suspended it, with its operands, or 0 in the rest. */
typedef struct {
  uint32_t function, place, operation, operands, count;
} ZxWasmGoing;

extern ZxWasmGoing zx_wasm_going;
/* Interprets the call from PLACE to its end. Returns the register of the result. */
uint32_t zx_wasm_rest(void *ctx, const ZxValue *arguments, uint32_t count,
                      uint32_t place);

/* Shared with the bodies that LLVM compiles. */
void zx_ir_typed_trap(ZxMemory *, uint32_t code, uint32_t line, uint32_t id);
uint32_t zx_ir_typed_i32(const ZxValue *, uint32_t index);
uint64_t zx_ir_typed_i64(const ZxValue *, uint32_t index);
uint32_t zx_ir_memory(ZxMemory *, uint32_t op, uint32_t a, uint32_t b, uint32_t c);
void zx_ir_missing_return(void);

#endif
