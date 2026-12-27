# Covers: stdlib.wave.Wave_read stdlib.wave.Wave_write
# Calls: stdlib.wave.Wave_read.getfp stdlib.wave.Wave_read.initfp stdlib.wave.Wave_write.initfp
from io import BytesIO
from wave import Wave_read, Wave_write

first, second = BytesIO(), BytesIO()
writer = Wave_write(first)
writer.setparams((1, 1, 8000, 0, 'NONE', 'not compressed'))
writer.writeframes(b'abcdef')
print(writer.tell(), first.tell(), writer.initfp(second), writer.tell())
writer.setparams((2, 1, 10000, 0, 'NONE', 'not compressed'))
writer.writeframes(b'12345678')
writer.close()
first.seek(0)
second.seek(0)
reader = Wave_read(first)
chunk = reader.getfp()
print(chunk is reader.getfp(), chunk.file is first, chunk.getname(), chunk.chunksize, chunk.tell())
print(reader.readframes(2), chunk.tell(), reader.tell())
reader.rewind()
print(reader.readframes(3), chunk.tell(), reader.tell())
print(reader.initfp(second), reader.tell(), reader.getparams())
other = reader.getfp()
print(other is chunk, other.file is second, other.getname(), other.chunksize, other.tell())
reader.setpos(2)
print(reader.readframes(20), other.tell(), reader.tell())
print(other.seek(0), other.read(4), other.tell(), other.seek(-2, 2), other.read())
reader.close()
print(reader.getfp(), first.closed, second.closed, other.closed)
chunk.close()
try:
    chunk.tell()
except ValueError as error:
    print(str(error))
