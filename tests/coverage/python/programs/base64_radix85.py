# Covers: stdlib.base64.a85decode stdlib.base64.a85encode stdlib.base64.b85decode stdlib.base64.b85encode stdlib.base64.z85decode stdlib.base64.z85encode
import base64

for data in (b'', b'x', b'xy', b'xyz', b'wxyz', b'\0\0\0\0', b'hello\xff', b'\x86\x4f\xd2\x6f\xb5\x59\xf7\x5b'):
    ascii85 = base64.a85encode(data)
    git85 = base64.b85encode(data)
    zmq85 = base64.z85encode(data)
    print(data, ascii85, git85, zmq85)
    print(base64.a85decode(ascii85), base64.b85decode(git85), base64.z85decode(zmq85))
print(base64.a85decode(b' z \t\nz  '), base64.z85decode('HelloWorld'))
