import struct

for i in range(-8, 8):
    print(struct.pack('>edf', i + 0.5, i * 1024.25, i / 8).hex())
