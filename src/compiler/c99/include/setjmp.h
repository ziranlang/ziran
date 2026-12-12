#ifndef ZIRAN_SETJMP_H
#define ZIRAN_SETJMP_H
/* A saved continuation is an opaque ZX value held by the calling C frame. */
typedef __zx_value jmp_buf[1];
int __zxv_c_setjmp(jmp_buf);
void __zxv_c_longjmp(jmp_buf, int);
#define setjmp(env) __zxv_c_setjmp(env)

static inline void longjmp(jmp_buf env, int value) {
  __zxv_c_longjmp(env, value ? value : 1);
}
#endif
