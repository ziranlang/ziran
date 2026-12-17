import binascii
import binding as encoding

text = binascii.hexlify(bytes([0, 15, 128, 255])).decode("ascii")
print(text)
print(binascii.unhexlify(text)[2])
decoded = encoding.decodeUtf16([65, 0, 233, 0, 61, 216, 0, 222], True)
if decoded.ok:
    print(decoded.text)
invalid = encoding.decodeUtf16([0, 216], True)
print(invalid.code)
