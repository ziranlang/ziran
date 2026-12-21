/* In-process LuaJIT binding to the game's compiled provider modules. Each
 * benchmark process loads one image. The VM roots exported objects and
 * closures (including the catalog lookup) for the lifetime of that run. */
#include "zx/runner.h"
#include "../../../../modules/lua/native.h"
#include <lauxlib.h>
#include <lua.h>
#include <stdlib.h>

void zx_host_prepare(ZxRuntime *);
static ZxRuntime vm;
static RunProviders providers;
static lua_State *state;
static int handles;

static void push_value(lua_State *, ZxValue);
static ZxValue read_value(lua_State *, int);

static ZxValue callback(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  lua_rawgeti(state, LUA_REGISTRYINDEX, (int)self.heap->items[0].number);
  for (size_t i = 0; i < count; ++i) {
    push_value(state, args[i]);
  }
  lua_call(state, (int)count, 1);
  ZxValue result = read_value(state, -1);
  lua_pop(state, 1);
  return result;
}

static ZxValue read_value(lua_State *L, int index) {
  switch (lua_type(L, index)) {
  case LUA_TNIL:
    return zx_void();
  case LUA_TBOOLEAN:
    return zx_boolean(lua_toboolean(L, index));
  case LUA_TNUMBER:
    return zx_number(lua_tonumber(L, index));
  case LUA_TSTRING: {
    size_t size;
    const char *bytes = lua_tolstring(L, index, &size);
    return zx_byte_string(&vm, bytes, size);
  }
  case LUA_TFUNCTION: {
    lua_pushvalue(L, index);
    ZxValue ref = zx_number(luaL_ref(L, LUA_REGISTRYINDEX));
    return zx_native_closure(&vm, callback, &ref, 1);
  }
  case LUA_TTABLE: {
    if (lua_getmetatable(L, index)) {
      lua_getfield(L, -1, "__zx");
      int handle = lua_tointeger(L, -1);
      lua_pop(L, 2);
      if (handle) {
        return zx_get(&vm, vm.root, zx_number(handle));
      }
    }
    ZxValue values[] = {zlua_table(&vm, 0, 8), zx_void(), zx_void()};
    ZxRoots roots = {vm.roots, values, 3};
    vm.roots = &roots;
    int at = index < 0 ? lua_gettop(L) + index + 1 : index;
    lua_pushnil(L);
    while (lua_next(L, at)) {
      values[1] = read_value(L, -2);
      values[2] = read_value(L, -1);
      zlua_table_set(&vm, values[0], values[1], values[2]);
      lua_pop(L, 1);
    }
    vm.roots = roots.parent;
    return values[0];
  }
  default:
    luaL_error(L, "unsupported provider argument %s", luaL_typename(L, index));
    return zx_void();
  }
}

static ZxValue target(lua_State *L) {
  return zx_get(&vm, vm.root, zx_number(lua_tointeger(L, lua_upvalueindex(1))));
}

static int invoke(lua_State *L) {
  int count = lua_gettop(L);
  ZxValue args[count + 1];
  memset(args, 0, sizeof args);
  ZxRoots roots = {vm.roots, args, (size_t)count};
  vm.roots = &roots;
  for (int i = 0; i < count; ++i) {
    args[i] = read_value(L, i + 1);
  }
  push_value(L, zlua_call(&vm, 0, target(L), args, count));
  vm.roots = roots.parent;
  return 1;
}

static int member(lua_State *L) {
  push_value(L, zlua_index(&vm, target(L), read_value(L, 2)));
  // Reuse each bound method on subsequent frames.
  lua_pushvalue(L, 2);
  lua_pushvalue(L, -2);
  lua_rawset(L, 1);
  return 1;
}

static void push_value(lua_State *L, ZxValue value) {
  switch (value.type) {
  case ZX_VOID:
  case ZX_NULL:
    lua_pushnil(L);
    break;
  case ZX_BOOLEAN:
    lua_pushboolean(L, value.number != 0);
    break;
  case ZX_NUMBER:
    lua_pushnumber(L, value.number);
    break;
  case ZX_STRING: {
    size_t size;
    char *bytes = zx_to_utf8_bytes(&vm, value, &size);
    lua_pushlstring(L, bytes, size);
    free(bytes);
    break;
  }
  case ZX_FUNCTION:
    zx_set(&vm, vm.root, zx_number(++handles), value);
    lua_pushinteger(L, handles);
    lua_pushcclosure(L, invoke, 1);
    break;
  case ZX_OBJECT:
  case ZX_ARRAY:
    zx_set(&vm, vm.root, zx_number(++handles), value);
    lua_newtable(L);
    lua_newtable(L);
    lua_pushinteger(L, handles);
    lua_setfield(L, -2, "__zx");
    lua_pushinteger(L, handles);
    lua_pushcclosure(L, member, 1);
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, -2);
    break;
  default:
    luaL_error(L, "unsupported provider result %d", value.type);
  }
}

static int close_providers(lua_State *L) {
  (void)L;
  zx_dispose(&vm);
  zx_run_providers_dispose(providers);
  return 0;
}

int luaopen_shovey(lua_State *L) {
  char *argv[] = {"love", "--config", (char *)luaL_checkstring(L, 1),
                  (char *)luaL_checkstring(L, 2), NULL};
  state = L;
  providers = zx_run_image_load(&vm, 4, argv);
  zx_host_prepare(&vm);
  zx_run_providers_prepare(&vm, providers);
  zx_initialize(&vm);
  vm.root = zx_array(&vm, NULL, 0);
  ZxValue modules = zlua_table_get(zlua_globals(&vm), zx_utf8(&vm, "SHOVEY_PROVIDERS"));
  if (!zlua_is_table(modules)) {
    return luaL_error(L, "provider image did not initialize");
  }
  push_value(L, modules);
  lua_pushcfunction(L, close_providers);
  return 2;
}
