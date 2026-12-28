# Covers: stdlib.bz2
import bz2

with bz2.open('test.bz2', 'xb') as out:
    print(out.name, out.mode, out.write(b'first\n'))
try:
    bz2.open('test.bz2', 'xb')
except FileExistsError:
    print('exists')
with bz2.open('test.bz2', 'ab') as out:
    print(out.name, out.mode, out.write(b'second\n'))
with bz2.open('test.bz2', 'rb') as inp:
    print(inp.name, inp.mode, inp.read())
with bz2.open('hello.bz2', 'wt', encoding='utf-8', newline='\r\n') as out:
    print(out.write('héllo\nworld\n'))
with bz2.open('hello.bz2', 'rb') as inp:
    print(inp.read())
with bz2.open('hello.bz2', 'rt', encoding='utf-8') as inp:
    print(inp.readlines())
