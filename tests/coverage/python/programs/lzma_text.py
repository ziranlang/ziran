# Covers: stdlib.lzma
import lzma

with lzma.open('lines.xz', 'xt', encoding='utf-8', newline='\r\n') as sink:
    print(sink.write('aé\nsecond\n'))
try:
    lzma.open('lines.xz', 'xb')
except FileExistsError:
    print('exists')
with lzma.open('lines.xz', 'ab', preset=0) as sink:
    print(sink.mode, sink.name, sink.write(b'final\n'))
with lzma.open('lines.xz', 'rb') as src:
    print(src.name, src.mode, src.read())
with lzma.open('lines.xz', 'rt', encoding='utf-8') as src:
    print(src.readlines())
