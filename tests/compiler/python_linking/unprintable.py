"""repr() escapes what Unicode calls unprintable, on both sides of each edge."""
for point in (127, 160, 161, 172, 173, 174, 0x2028, 0x3000, 0x3001, 0xd7ff, 0xe000, 0xfeff, 0x1f600, 0x10ffff):
    print(repr(chr(point)))
print(repr("a\u00a0b\u200b\U0001f600\U000e0001"), ["\ud800x", 1])
