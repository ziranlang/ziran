# Covers: stdlib.codecs.Codec stdlib.codecs.StreamReader stdlib.codecs.StreamWriter
# Calls: stdlib.codecs.Codec.encode stdlib.codecs.Codec.decode stdlib.codecs.StreamReader.encode stdlib.codecs.StreamReader.decode stdlib.codecs.StreamWriter.encode stdlib.codecs.StreamWriter.decode
import codecs
import io

for codec in (codecs.Codec(), codecs.StreamReader(io.BytesIO()), codecs.StreamWriter(io.BytesIO())):
    try:
        codec.encode('ab')
    except NotImplementedError as error:
        print(type(codec).__name__, isinstance(codec, codecs.Codec), error.args)
    try:
        codec.decode(b'ab', 'strict')
    except NotImplementedError as error:
        print(type(codec).__name__, isinstance(codec, codecs.Codec), error.args)
