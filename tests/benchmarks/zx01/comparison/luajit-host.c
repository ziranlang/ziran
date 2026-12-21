/* Explicit minimal embedding of the installed LuaJIT library, not the CLI. */
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <stdio.h>

int main(int argc, char **argv) {
  if (argc != 4) {
    return 2;
  }
  lua_State *state = luaL_newstate();
  if (!state) {
    return 2;
  }
  luaL_openlibs(state);
  lua_createtable(state, 3, 0);
  for (int i = 1; i < argc; i++) {
    lua_pushstring(state, argv[i]);
    lua_rawseti(state, -2, i - 1);
  }
  lua_setglobal(state, "arg");
  int status = luaL_loadfile(state, argv[1]);
  if (!status) {
    status = lua_pcall(state, 0, 0, 0);
  }
  if (status) {
    fprintf(stderr, "%s\n", lua_tostring(state, -1));
  }
  lua_close(state);
  return status ? 1 : 0;
}
