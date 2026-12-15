# Covers: builtin.open stdlib.io stdlib._io stdlib._pyio
import io
import _io
import _pyio

with open('stream.txt', 'w+', encoding='utf-8') as f:
    print(f.name, f.mode, f.closed)
    print(f.write('A🐍\r\nsecond\rlast'), f.tell(), f.seek(0))
    print(repr(f.read(2)), f.tell(), repr(f.readline()), repr(f.readline()), repr(f.read()))
print(f.closed)
f.close()
try:
    f.read()
except ValueError:
    print('closed')
with io.open('stream.txt', 'ab') as f:
    print(f.write(b'\x00!'))
with open('stream.txt', 'rb') as f:
    print(list(f.read(6)), f.seek(-2, 2), list(f.read()))
try:
    open('stream.txt', 'x')
except FileExistsError:
    print('exists')
try:
    open('absent.dat')
except FileNotFoundError:
    print('missing')
with open('bad.txt', 'wb') as f:
    f.write(b'\xff')
try:
    with open('bad.txt') as f:
        f.read()
except UnicodeDecodeError:
    print('unicode')
try:
    open('bad.txt', 'rb', encoding='utf8')
except ValueError:
    print('binary encoding')

with _io.open('extra', 'w+b') as f:
    print(f.mode, f.readable(), f.writable(), f.seekable())
    f.write(b'ab')
    f.flush()
with _pyio.open('extra', 'ab+') as f:
    print(f.mode, f.tell())
    f.seek(0)
    f.write(b'c')
with open(file='extra', mode='r') as f:
    print(f.readable(), f.writable(), f.read())
try:
    open('extra', file='other')
except TypeError:
    print('duplicate')
