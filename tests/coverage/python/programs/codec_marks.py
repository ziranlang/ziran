# Covers: stdlib.codecs.BOM stdlib.codecs.BOM32_BE stdlib.codecs.BOM32_LE stdlib.codecs.BOM64_BE stdlib.codecs.BOM64_LE stdlib.codecs.BOM_BE stdlib.codecs.BOM_LE stdlib.codecs.BOM_UTF16 stdlib.codecs.BOM_UTF16_BE stdlib.codecs.BOM_UTF16_LE stdlib.codecs.BOM_UTF32 stdlib.codecs.BOM_UTF32_BE stdlib.codecs.BOM_UTF32_LE stdlib.codecs.BOM_UTF8
import codecs as c
import sys

for mark in (c.BOM_UTF8, c.BOM_UTF16_BE, c.BOM_UTF16_LE, c.BOM_UTF32_BE, c.BOM_UTF32_LE):
    print(mark, mark.hex(), len(mark))
print(c.BOM_BE is c.BOM32_BE is c.BOM_UTF16_BE, c.BOM_LE is c.BOM32_LE is c.BOM_UTF16_LE)
print(c.BOM64_BE is c.BOM_UTF32_BE, c.BOM64_LE is c.BOM_UTF32_LE)
print(c.BOM is c.BOM_UTF16, c.BOM_UTF16, c.BOM_UTF32, sys.byteorder)
print((c.BOM_UTF8 + 'café'.encode()).removeprefix(c.BOM_UTF8).decode())
