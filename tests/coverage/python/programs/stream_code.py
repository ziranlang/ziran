# Covers: stdlib.io.open_code stdlib.io.text_encoding
import io

print(io.text_encoding(None), io.text_encoding('latin-1'), io.text_encoding(''), io.text_encoding(None, 2))
with open('script.py', 'wb') as f:
    f.write(b'# coding: utf-8\nprint(123)\n')
with io.open_code('script.py') as f:
    print(f.read(), f.mode, f.name)
for name in (None, 3, b'x'):
    try:
        io.open_code(name)
    except TypeError as error:
        print(str(error))
for args in ((), (None, 1, 2), (None, 1.5), (None, 2**35)):
    try:
        io.text_encoding(*args)
    except (TypeError, OverflowError) as error:
        print(str(error))
