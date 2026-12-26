"""Collect standard LuaJIT tables from the versioned shared library."""
import ctypes as c
import hashlib
import json
import sys

jit = c.CDLL('libluajit-5.1.so.2.1.1737090214')
jit.luaL_newstate.restype = c.c_void_p
state = c.c_void_p(jit.luaL_newstate())
jit.lua_tolstring.restype = c.c_char_p
try:
    jit.luaL_openlibs(state)
    if len(sys.argv) == 2:
        error = (jit.luaL_loadstring(state, b"assert(jit.version == 'LuaJIT 2.1.1737090214')")
                 or jit.lua_pcall(state, 0, 0, 0)
                 or jit.luaL_loadfile(state, sys.argv[1].encode())
                 or jit.lua_pcall(state, 0, 0, 0))
        if error:
            raise ValueError(jit.lua_tolstring(state, -1, None))
        sys.exit(0)
    program = b'''
        assert(jit.version == 'LuaJIT 2.1.1737090214')
        local names = {}
        for key in pairs(_G) do names[key] = true end
        for _, name in ipairs({'bit','coroutine','debug','ffi','io','jit','jit.opt',
                                'jit.util','math','os','package','string','table'}) do
            names[name] = true
            for key in pairs(require(name)) do names[name .. '.' .. key] = true end
        end
        for _, name in ipairs({'table.new','table.clear'}) do require(name); names[name] = true end
        local list = {}
        for key in pairs(names) do table.insert(list, key) end
        table.sort(list)
        return table.concat(list, '\\n')
    '''
    error = jit.luaL_loadstring(state, program) or jit.lua_pcall(state, 0, 1, 0)
    result = jit.lua_tolstring(state, -1, None)
    if error:
        raise ValueError(result)
    print(json.dumps(dict(names=result.decode().splitlines(), source=dict(
        name='LuaJIT standard library names', version='2.1.1737090214',
        url='https://luajit.org/extensions.html', license='MIT',
        sha256=hashlib.sha256(result).hexdigest()))))
finally:
    jit.lua_close(state)
