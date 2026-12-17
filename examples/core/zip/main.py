import gzip

packed = gzip.compress(bytes([0, 255, 65, 66]), compresslevel=6)
original = gzip.decompress(packed)
print(len(original))
print(original[1])
