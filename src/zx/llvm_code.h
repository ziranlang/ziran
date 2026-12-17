#ifndef ZIRAN_ZX_LLVM_CODE_H
#define ZIRAN_ZX_LLVM_CODE_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
  const char *name;
  void (*address)(void);
} ZxGuestSymbol;

/* The optional compiler library returns RX code and read-only data.
   Results retain neither an LLVM engine nor VM roots. */
typedef struct {
  uintptr_t entry;
  void *base;
  size_t mapped, used, text;
  char error[192];
} ZxGuestCode;

typedef void (*ZxGuestCompile)(ZxGuestCode *, const ZxGuestSymbol *, const char *,
                               size_t);
#endif
