/* Explicit Linux kernel boundary. Arguments use the native host ABI, including
 * structure layouts. C99 pointers are ZX block addresses and are never accepted
 * as kernel pointers: use Uint8Array values or {buffer, offset, pointers}.
 * Each pointer field is [byteOffset, targetArgument]. Fields are restored after
 * the syscall. A two-word [low, high] argument preserves all 64 bits.
 * Results contain value (when exactly representable), low, high and error.
 * The caller owns descriptor lifetimes, buffer sizes and kernel resources. */
#ifndef ZIRAN_LINUX_H
#define ZIRAN_LINUX_H
#include <ziran_value.h>

static zx_value zx_linux_syscall(zx_value name, zx_value arguments) {
  return zxv_call2(zxv_native("platform.linux.syscall"), name, arguments);
}

static zx_value zx_linux_abi(void) {
  return zxv_call0(zxv_native("platform.linux.abi"));
}

#endif
