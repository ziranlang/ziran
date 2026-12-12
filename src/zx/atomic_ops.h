/* Names are shared by the TypeScript value namespace and ZX closures. */
#define ZX_ATOMIC_OPERATIONS(X)                                                        \
  X(LOAD, load)                                                                        \
  X(STORE, store)                                                                      \
  X(EXCHANGE, exchange)                                                                \
  X(COMPARE, compareExchange)                                                          \
  X(ADD, add)                                                                          \
  X(SUB, sub)                                                                          \
  X(AND, and)                                                                          \
  X(OR, or)                                                                            \
  X(XOR, xor)                                                                          \
  X(WAIT, wait)                                                                        \
  X(ASYNC, waitAsync)                                                                  \
  X(NOTIFY, notify)                                                                    \
  X(LOCK_FREE, isLockFree)                                                             \
  X(PAUSE, pause)
#define ZX_ATOMIC_ID(id, name) ZX_ATOM_##id,

enum { ZX_ATOMIC_OPERATIONS(ZX_ATOMIC_ID) ZX_ATOM_COUNT };

#undef ZX_ATOMIC_ID
#define ZX_ATOMIC_NAME(id, name) #name,
static const char *const atomic_names[] = {ZX_ATOMIC_OPERATIONS(ZX_ATOMIC_NAME)};
#undef ZX_ATOMIC_NAME
#undef ZX_ATOMIC_OPERATIONS

static int atomic_integer_view(int kind) {
  return (kind >= ZX_TA_I8 && kind <= ZX_TA_U32 && kind != ZX_TA_CLAMPED) ||
         kind == ZX_TA_BIG_I64 || kind == ZX_TA_BIG_U64;
}
