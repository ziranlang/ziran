#ifndef ZIRAN_ZX_LUA_PROCESS_H
#define ZIRAN_ZX_LUA_PROCESS_H
#include <stdio.h>

FILE *lua_process_open(const char *command, const char *mode, int *status);
int lua_process_close(FILE *stream, const char *command, const char *mode, int status);

#endif
