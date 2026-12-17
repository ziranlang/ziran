/* A command-line entry into the actual stock LuaJIT shared engine.
   Link the exact parent-verified libluajit, record its digest and the headers,
   and pass this executable as run.py --lua. No language behavior is emulated. */
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <stdio.h>

int main(int argc, char **argv) {
  if (argc != 2) {
    fputs("usage: stock-lua SOURCE.lua\n", stderr);
    return 2;
  }
  lua_State *state = luaL_newstate();
  if (!state) {
    fputs("cannot allocate stock LuaJIT state\n", stderr);
    return 2;
  }
  luaL_openlibs(state);
  int status = luaL_loadfile(state, argv[1]);
  if (!status) {
    status = lua_pcall(state, 0, LUA_MULTRET, 0);
  }
  if (status) {
    fprintf(stderr, "%s\n", lua_tostring(state, -1));
  }
  lua_close(state);
  return status ? 1 : 0;
}
