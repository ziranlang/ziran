# Covers: stdlib.tokenize stdlib.io stdlib.tokenize.detect_encoding stdlib.tokenize.tokenize stdlib.tokenize.untokenize
from tokenize import detect_encoding, tokenize, untokenize
from io import BytesIO

for data in [b'', b'x = 42\n', b'# coding: utf-8\n"\xc3\xa9"\n', b'\xef\xbb\xbfx = 1\n', b'#!/usr/bin/python\n# coding=latin-1\ns="\xe9"\n', b'# coding: utf_8\n# comment\n', b'# coding: wrong-codec\n', b'\xef\xbb\xbf# coding: latin-1\n', b'\xff\n']:
    reader = BytesIO(data)
    try:
        print(detect_encoding(reader.readline), reader.tell())
        tokens = list(tokenize(BytesIO(data).readline))
        print([(t.type, t.string, t.start, t.end) for t in tokens])
        print(list(untokenize(tokens)))
    except SyntaxError as error:
        print(type(error).__name__, str(error))
