# Covers: stdlib.tomllib
import tomllib
from io import BytesIO, StringIO

print(tomllib.load(BytesIO('x = "雪"\r\ncount=2\r\n'.encode())))
print(tomllib.load(BytesIO(b'x = 3.14'), parse_float=str))
try:
    tomllib.load(StringIO('k=1'))
except TypeError as e:
    print(str(e))
print(issubclass(tomllib.TOMLDecodeError, ValueError))
