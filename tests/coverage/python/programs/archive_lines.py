# Covers: builtin.str builtin.bytes
for text in ['', 'a\n\n', '\r\nα\r🐍\nend', 'one\vtwo\fthree\x1cfour\x1dfive\x1eend', 'a\x85b\u2028c\u2029']:
    print([list(map(ord, line)) for line in str(text).splitlines()])
    print([list(map(ord, line)) for line in text.splitlines(keepends=True)])
    print([list(line) for line in bytes(text.encode()).splitlines(True)])
