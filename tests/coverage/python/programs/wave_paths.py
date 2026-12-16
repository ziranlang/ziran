# Covers: stdlib.wave builtin.open
import wave
from pathlib import Path

with wave.open('music.wav', 'w') as out:
    out.setnchannels(1)
    out.setsampwidth(2)
    out.setframerate(8000.5)
    out.setcomptype("NONE", "not compressed")
    out.writeframes(bytearray([1, 2, 3, 4]))
    out.writeframesraw(memoryview(b'\x05\x06'))
    print(out.getframerate(), out.getnframes(), out.getparams())
print(list(Path('music.wav').read_bytes()))
with open('music.wav', 'rb') as stream:
    with wave.open(stream) as r:
        print(r.getparams()._asdict())
        print(list(r.readframes(20)))
    print(stream.closed)
with wave.Wave_read('music.wav') as r:
    print(r.getnchannels(), r.getsampwidth(), r.getframerate(), r.getnframes())
    r.setpos(r.getnframes())
    print(list(r.readframes(1)))
    try:
        r.setpos(4)
    except wave.Error as e:
        print(e)
