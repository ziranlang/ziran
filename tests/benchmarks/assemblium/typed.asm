; Linux x86-64 SysV zx_ir_typed_call(memory, id, caller, line, ...).
; Tail-call the two bound i32 slots. Preserve all arguments (including AL
; and stack arguments) for every other call and for the generic modes.
section .text
global __wrap_zx_ir_typed_call
extern browser_read_id, browser_write_id, browser_read_word, browser_write_word
extern __real_zx_ir_typed_call
__wrap_zx_ir_typed_call:
    cmp esi, [rel browser_read_id]
    je browser_read_word
    cmp esi, [rel browser_write_id]
    jne __real_zx_ir_typed_call
    mov edi, r8d
    jmp browser_write_word
