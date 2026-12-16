# Covers: builtin.bytes builtin.bytearray builtin.memoryview builtin.TypeError builtin.ValueError
for data in (b'\x00\xffabc', bytearray.fromhex('00 ff 61 62 63'), memoryview(b'\x00\xffabc')):
    print(data.hex(), data.hex(':'), data.hex(b' ', 2), data.hex('-', -2))
    print(bytes.fromhex(data.hex(' ', -2)) == b'\x00\xffabc')
    render = data.hex
    print(render(sep='.', bytes_per_sep=3), render('_', 0), render(bytes_per_sep=2))
    for sep in ('', 'XY', b'\xff', 'á', None, 5):
        try:
            print(render(sep))
        except (TypeError, ValueError) as exc:
            print(type(exc).__name__, str(exc))
print(memoryview(b'abcdef')[::-2].hex('.', 2))
