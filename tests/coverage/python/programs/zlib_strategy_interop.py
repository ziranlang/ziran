# Covers: stdlib.zlib.Z_DEFAULT_STRATEGY stdlib.zlib.Z_FILTERED stdlib.zlib.Z_HUFFMAN_ONLY stdlib.zlib.Z_RLE stdlib.zlib.Z_FIXED
import zlib


# CPython 3.13.5, zlib 1.3.1, level 6. The same input can have several valid
# DEFLATE encodings. Check the full reference streams and the local framing.
reference = (
    '789c4b4c4a4e84a1aa449c9c0802808191899985958d9d83938b1b0006f41a79',
    '789c4b4c4a4e84a1aa449c9c0802808191899985958d9d83938b1b0006f41a79',
    '780105c1b701c2000003307a280f6ab5fd45ae474a972e5dba335dba74e9ce74e9d2a53b010000002ed7dbfdf17c1defcff7f70706f41a79',
    '780185c14701c34000c0b0662f82f9da6671e803a1128661d8c0300c1b188661e3fde337cdcbbaedc779ddcf0706f41a79',
    '78014b4c4a4e84a1aa449c9c0802808191899985958d9d83938b1b0006f41a79',
)


def encode(strategy, payload):
    writer = zlib.compressobj(level=6, strategy=strategy)
    return writer.compress(payload[:11]) + writer.compress(payload[11:]) + writer.flush()


payload = b'abcabcabcabcz' * 3 + b'X' * 32 + bytes(range(12))
strategies = (zlib.Z_DEFAULT_STRATEGY, zlib.Z_FILTERED, zlib.Z_HUFFMAN_ONLY,
              zlib.Z_RLE, zlib.Z_FIXED)
lengths = []
for strategy, packet in zip(strategies, reference):
    # Short matches distinguish filtered from default. Compare every byte.
    print(strategy, encode(strategy, b'~abc!abc:abc/abc').hex())
    original = bytes.fromhex(packet)
    wire = encode(strategy, payload)
    print(wire[:2].hex(), wire[-4:].hex(), zlib.decompress(original) == payload,
          zlib.decompress(wire) == payload)
    lengths.append(len(wire))
print(lengths[0] < lengths[3] < lengths[2], lengths[1] == lengths[0])
for invalid in (-1, 5):
    try:
        encode(invalid, payload)
    except ValueError as error:
        print(type(error).__name__, str(error))
