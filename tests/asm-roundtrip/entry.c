/* The native typed ABI takes a call budget, linear memory and a trace.
 * These no-argument scalar fixtures use neither memory nor tracing. */
extern int generated_main(unsigned, void *, void *) __asm__(BODY);

int main(void) {
  return generated_main(128, 0, 0);
}

/* A generated guard failure must always terminate the test. */
_Noreturn void zx_ir_typed_failure(void *memory, void *trace, unsigned reason,
                                   unsigned line, unsigned function) {
  __builtin_trap();
}
