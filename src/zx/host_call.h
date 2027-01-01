#ifndef ZIRAN_ZX_HOST_CALL_H
#define ZIRAN_ZX_HOST_CALL_H

/* How machine code without values asks zx_ir_typed_call for a native function, or for
 * the function value at an address of program memory. In place of a function's number
 * it gives ZX_HOST_CALL with the parts below. The first word is then the number of the
 * name or the address, and the arguments follow. */
#define ZX_HOST_CALL (UINT32_C(1) << 31)

/* What it wants of the result: nothing, the number that it stands for, or the number or
 * the boolean that it must be. */
enum { ZX_HOST_NOTHING, ZX_HOST_NUMBER, ZX_HOST_UNBOX, ZX_HOST_UNBOX_BOOL };

/* A native function, and the portable types of the arguments with three bits each. */
enum { ZX_HOST_NATIVE = 4, ZX_HOST_TYPES = 3, ZX_HOST_ARGUMENTS = 9 };
#endif
