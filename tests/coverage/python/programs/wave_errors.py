# Covers: stdlib.wave
# Calls: stdlib.wave.Wave_write stdlib.wave.Wave_write.close
from io import BytesIO
import wave

for data in [b'', b'RIFF\x04\x00\x00\x00WAVE', b'RIFX\x00\x00\x00\x00', b'RIFF\x04\x00\x00\x00TEST', b'RIFF\x0c\0\0\0WAVEdata\0\0\0\0']:
    try:
        wave.open(BytesIO(data))
    except (EOFError, wave.Error) as e:
        print(type(e).__name__, str(e))
try:
    wave.open(BytesIO(), 'a')
except wave.Error as e:
    print(e)
stream = BytesIO()
w = wave.Wave_write(stream)
for func, args in [(w.getparams, ()), (w.getnchannels, ()), (w.getsampwidth, ()), (w.getframerate, ()), (w.setnchannels, (0,)), (w.setsampwidth, (5,)), (w.setframerate, (0,)), (w.setcomptype, ('x', 'y'))]:
    try:
        func(*args)
    except wave.Error as e:
        print(e)
w.setparams((1, 1, 8000, 0, 'NONE', 'not compressed'))
w.writeframes(b'hi')
try:
    w.setnchannels(2)
except wave.Error as e:
    print(e)
w.close()
w.close()
print(list(stream.getvalue()[36:]))
