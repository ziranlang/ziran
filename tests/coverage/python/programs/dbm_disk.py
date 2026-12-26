# Covers: stdlib.dbm stdlib.pathlib
# Calls: stdlib.dbm.open stdlib.dbm.whichdb
import dbm.dumb
from pathlib import Path

print(dbm.whichdb('data'))
with dbm.dumb.open('data','n') as f:
    for k,v in [('a','hello'), ('π','αβ'), (b'\x00\xff',b'\x01\xfe'), ('empty',b'')]:
        f[k]=v
    print(len(f),f.keys(),f.items(),list(f))
    print('π' in f, b'a' in f, f.get('missing',b'no'))
    print(f.sync())
    print(Path('data.dir').read_bytes())
    print(len(Path('data.dat').read_bytes()))
print(dbm.whichdb('data'))
with dbm.dumb.open('data','w') as f:
    f['a']='XY'
    f['π']=b'z'*513
    del f[b'\0\xff']
    print(f.keys(),f[b'a'],len(f['π']))
    f.sync()
print(Path('data.dir').read_bytes())
print(len(Path('data.dat').read_bytes()))
with dbm.open('data','r') as d:
    print(d[b'a'],d['empty'],d.get('x'))
