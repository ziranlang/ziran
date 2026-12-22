import struct

# Python passes its own float objects to these packages. Each case is compared with
# CPython; known.txt names those that still differ.
x = 1.5
w = 2.0


def show(name, value):
    try:
        text = repr(value())
    except Exception as error:
        text = type(error).__name__ + ": " + str(error)
    print(name, "=>", text)


show("struct.pack('<d',x)", lambda: struct.pack('<d',x))
show("struct.pack('<d',w)", lambda: struct.pack('<d',w))
show("struct.pack('<f',w)", lambda: struct.pack('<f',w))
show("struct.pack('<2d',x,w)", lambda: struct.pack('<2d',x,w))
show("struct.unpack('<d',struct.pack('<d',w))", lambda: struct.unpack('<d',struct.pack('<d',w)))
show("struct.unpack('<2f',struct.pack('<2f',x,w))", lambda: struct.unpack('<2f',struct.pack('<2f',x,w)))
show("struct.pack('<i',w)", lambda: struct.pack('<i',w))
show("struct.pack('<i',x)", lambda: struct.pack('<i',x))
show("struct.pack('<?',0.0)", lambda: struct.pack('<?',0.0))
show("struct.pack('<e',w)", lambda: struct.pack('<e',w))
show("struct.Struct('<d').pack(w)", lambda: struct.Struct('<d').pack(w))
show("struct.unpack_from('<d',struct.pack('<dd',x,w),8)", lambda: struct.unpack_from('<d',struct.pack('<dd',x,w),8))
show("struct.pack('<d',3)", lambda: struct.pack('<d',3))
show("struct.calcsize('d')", lambda: struct.calcsize('d'))
