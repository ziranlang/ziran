# Covers: stdlib.wave stdlib.wave.Error
# Calls: stdlib.wave.Wave_write.getmark stdlib.wave.Wave_write.getmarkers stdlib.wave.Wave_write.setmark stdlib.wave.Wave_read.getmark stdlib.wave.Wave_read.getmarkers
import wave
from io import BytesIO

file = BytesIO()
with wave.open(file, 'wb') as writer:
    writer.setparams((1, 1, 8000, 0, 'NONE', 'not compressed'))
    writer.writeframes(b'abc')
    print(writer.getmarkers())
    try:
        writer.setmark(1, 2, 'intro')
    except wave.Error as error:
        print(str(error))
    try:
        writer.getmark(1)
    except wave.Error as error:
        print(str(error))
file.seek(0)
with wave.open(file, 'rb') as reader:
    print(reader.getmarkers())
    try:
        reader.getmark(1)
    except wave.Error as error:
        print(str(error))
    print(reader.readframes(3))
