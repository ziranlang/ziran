# Covers: stdlib.os.confstr_names stdlib.os.pathconf_names stdlib.os.sysconf_names
import os
import posix

for table, native, key in ((os.confstr_names, posix.confstr_names, 'CS_PATH'),
                           (os.pathconf_names, posix.pathconf_names, 'PC_NAME_MAX'),
                           (os.sysconf_names, posix.sysconf_names, 'SC_PAGESIZE')):
    print(type(table).__name__, len(table), table is native)
    print(list(table.items()))
    original = table[key]
    table[key] = -1
    print(native[key], native.get('missing'), list(table).index(key))
    native[key] = original
    print(table[key], [name for name in table if table[name] == original])
