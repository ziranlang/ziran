# Covers: stdlib.ntpath
# Calls: stdlib.ntpath.expandvars stdlib.ntpath.isreserved
import ntpath as nt

for name in ['.', '..', 'ok', 'a.', 'x ', 'a:b', 'foo:stream', 'LPT1.txt', 'nul .log', 'CONIN$', 'console', 'com0', 'COM¹', 'com10.txt', 'C:/aux/data', 'folder/a|b', 'C:/x/*']:
    print(name, nt.isreserved(name))
for name in ['$$', '%%', '%ZX_UNDEFINED_VAR%', '${ZX_UNDEFINED_VAR}', '$ZX_UNDEFINED_VAR', "'%%'", 'abc$$def%%ghi']:
    print(nt.expandvars(name))
for call in [lambda: nt.commonpath([]), lambda: nt.commonpath(['a', '/root']), lambda: nt.commonpath(['c:abc', 'c:/a']),
             lambda: nt.commonpath(['c:/a', 'e:/a']), lambda: nt.relpath('D:/a', 'E:/b'), lambda: nt.relpath(''),
             lambda: nt.join('abc', b'def'), lambda: nt.commonpath(['a', b'b'])]:
    try:
        call()
    except (ValueError, TypeError) as e:
        print(type(e).__name__, str(e))
