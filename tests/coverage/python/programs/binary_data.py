# Covers: builtin.bytes
print(list(bytes([0, 1, 255])), list(b'hi\x00'))
