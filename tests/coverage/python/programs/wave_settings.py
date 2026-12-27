# Covers: stdlib.wave
# Calls: stdlib.wave.Wave_write.setnframes stdlib.wave.Wave_write.getnchannels stdlib.wave.Wave_write.getsampwidth stdlib.wave.Wave_write.getcomptype stdlib.wave.Wave_write.getcompname stdlib.wave.Wave_read.close
from io import BytesIO
import wave

buf = BytesIO()
with wave.open(buf, 'wb') as writer:
    writer.setnchannels(2)
    writer.setsampwidth(2)
    writer.setframerate(22050)
    writer.setnframes(3)
    writer.setcomptype('NONE', 'not compressed')
    print(writer.getnchannels(), writer.getsampwidth(), writer.getnframes())
    print(writer.getcomptype(), writer.getcompname())
    writer.writeframesraw(bytes(range(12)))
buf.seek(0)
reader = wave.open(buf, 'rb')
print(reader.getparams(), reader.readframes(1))
print(reader.close(), reader.close(), buf.closed)
