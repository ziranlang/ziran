# Covers: stdlib.dbm stdlib.pathlib
from dbm import dumb
from pathlib import Path

with dumb.open('kv','c') as db:
    for i,k in enumerate([b'',b"'",b'"',b',',b'\\\n\t\r',b'a\x00\x1f',bytes(range(128,256)),b'aa\'"c']):
        db[k]=bytes([i])
    print(db.sync(),db.keys())
print(list(Path('kv.dir').read_bytes()))
with dumb.open('kv','r') as db:
    print([list(db[k]) for k in db.keys()])
with dumb.open('kv','n') as empty:
    print(len(empty),empty.keys())
print(Path('kv.dat').read_bytes(),Path('kv.dir').read_bytes())
