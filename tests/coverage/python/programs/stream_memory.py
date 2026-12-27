# Covers: stdlib.io.DEFAULT_BUFFER_SIZE stdlib.io.SEEK_SET stdlib.io.SEEK_CUR stdlib.io.SEEK_END
# Calls: stdlib.io.BytesIO.isatty stdlib.io.BytesIO.read1 stdlib.io.BytesIO.readable stdlib.io.BytesIO.readinto stdlib.io.BytesIO.readinto1 stdlib.io.BytesIO.readline stdlib.io.BytesIO.readlines stdlib.io.BytesIO.seekable stdlib.io.BytesIO.writable stdlib.io.BytesIO.writelines stdlib.io.StringIO.close stdlib.io.StringIO.writelines
import io

print(io.DEFAULT_BUFFER_SIZE, io.SEEK_SET, io.SEEK_CUR, io.SEEK_END)
source = io.BytesIO(b'12\n345\n67\n')
print(source.readable(), source.writable(), source.seekable(), source.isatty())
print(source.readline(), source.readlines(3))
print(source.seek(-2, io.SEEK_END), source.read1(2))
print(source.seek(1, io.SEEK_SET), source.seek(1, io.SEEK_CUR))
output = bytearray(b'----')
print(source.readinto(output), bytes(output))
part = memoryview(output)[1:3]
print(source.readinto1(part), bytes(output), source.tell())
part.release()
source.seek(0, io.SEEK_END)
print(source.writelines([b'a', b'b\n']), source.getvalue())
text = io.StringIO('old')
print(text.writelines(s for s in ('cat\n', 'fish\n')), text.getvalue())
print(text.close(), text.close())
