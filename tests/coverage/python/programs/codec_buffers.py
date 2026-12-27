# Covers: stdlib.codecs.StreamReader stdlib.codecs.StreamWriter stdlib.codecs.getencoder stdlib.codecs.getdecoder
# Calls: stdlib.codecs.StreamReader.read stdlib.codecs.StreamReader.readline stdlib.codecs.StreamReader.readlines stdlib.codecs.StreamReader.reset stdlib.codecs.StreamReader.seek stdlib.codecs.StreamWriter.reset stdlib.codecs.StreamWriter.seek stdlib.codecs.StreamWriter.write stdlib.codecs.StreamWriter.writelines
import codecs
import io

source = io.BytesIO()
writer = codecs.StreamWriter(source)
writer.encode = codecs.getencoder('utf-8')
print(writer.write('ñ\r\n'), writer.writelines(['🌟\n', 'hello\r', 'end']))
print(writer.reset(), writer.seek(0), source.getvalue())
reader = codecs.StreamReader(source)
reader.decode = codecs.utf_8_decode
print(reader.read(1), reader.readline(keepends=False), reader.readlines(keepends=False))
print(reader.seek(0), reader.read(2, 4), reader.read(0), reader.read())
print(reader.seek(0), reader.readline(), reader.reset(), reader.read())
print(reader.seek(0), list(reader))
reader.seek(0)
text, used = codecs.getdecoder('utf-8')(source.getvalue())
print(reader.read() == text, used == len(source.getvalue()))
