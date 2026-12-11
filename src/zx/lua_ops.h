#ifndef ZIRAN_ZX_LUA_OPS_H
#define ZIRAN_ZX_LUA_OPS_H

/* Operation numbers shared by the Lua frontend and the Lua instructions. */
enum { ZX_LUA_ADD, ZX_LUA_SUB, ZX_LUA_MUL, ZX_LUA_DIV, ZX_LUA_MOD, ZX_LUA_POW };

enum { ZX_LUA_UNM, ZX_LUA_NOT, ZX_LUA_LEN };

enum { ZX_LUA_EQ, ZX_LUA_NE, ZX_LUA_LT, ZX_LUA_LE, ZX_LUA_GT, ZX_LUA_GE };

/* Call and constructor flags: keep every result, expand the last operand. */
enum { ZX_LUA_KEEP = 1, ZX_LUA_EXPAND = 2 };

/* Tail calls share the named-call operand with ordinary calls. Store the
   receiver flag above the image string index and existing low flags. */
#define ZX_LUA_RECEIVER 0x80000000u

/* ZxHeap.builtin marks for Lua values stored in core heap types. */
enum { ZX_HEAP_PACK = 1, ZX_HEAP_BYTES = 1, ZX_HEAP_TAIL = 2 };
#endif
