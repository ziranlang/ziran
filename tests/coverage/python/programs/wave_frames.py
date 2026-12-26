# Covers: stdlib.wave stdlib.io
# Calls: stdlib.wave.Wave_read.getcompname stdlib.wave.Wave_read.getcomptype stdlib.wave.Wave_read.rewind stdlib.wave.Wave_read.tell stdlib.wave.Wave_write.setparams stdlib.wave.Wave_write.tell
import wave
from io import BytesIO

for channels, width in [(1, 1), (2, 2), (3, 3), (1, 4)]:
    stream = BytesIO()
    frame = bytes(range(width * channels))
    with wave.open(stream, 'wb') as w:
        w.setparams((channels, width, 11025, 7, 'NONE', 'uncompressed'))
        print(w.getparams(), w.getnframes(), w.tell())
        w.writeframesraw(frame * 2)
        print(w.getparams().nframes, w.getnframes(), w.tell())
        w.writeframes(frame)
    print(stream.closed, list(stream.getvalue()[:44]))
    stream.seek(0)
    with wave.open(stream) as r:
        print(r.getparams(), r.getcomptype(), r.getcompname())
        print(list(r.readframes(0)), list(r.readframes(2)), r.tell())
        print(list(r.readframes(10)), r.tell(), list(r.readframes(1)))
        r.setpos(1)
        print(r.tell(), list(r.readframes(-1)))
        r.rewind()
        print(r.tell(), list(r.readframes(1)))
    print(stream.closed)
