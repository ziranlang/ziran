# Covers: stdlib.io
# Calls: stdlib.io.StringIO.read stdlib.io.StringIO.tell stdlib.io.StringIO.write stdlib.io.StringIO.seek
import io


for text in ('x\ud800z', '\ud800\udfff', '\ud800\uffff', '🐍\udfff', '🐍\ud800🐍', '\ud800\n\udfff'):
    with io.StringIO(text) as stream:
        print(len(text), stream.seek(0, 2), ascii(stream.getvalue()))
        stream.seek(0)
        for i in range(len(text)):
            print(stream.tell(), ascii(stream.read(1)))
        stream.seek(0)
        print(stream.write(text), stream.tell(), ascii(stream.getvalue()))
        stream.seek(1)
        print(stream.write('!'), ascii(stream.getvalue()))
