# Covers: stdlib.wave stdlib.struct stdlib.wave.Error
import wave, struct
from io import BytesIO


def chunk(tag, payload):
    return tag + struct.pack('<I', len(payload)) + payload + b'\0' * (len(payload) % 2)


for fmt, width, channels in [(1, 8, 1), (65534, 12, 2), (3, 32, 2), (1, 0, 1), (1, 8, 0)]:
    body = struct.pack('<HHIIHH', fmt, channels, 16000, 64000, 4, width)
    if fmt == 65534:
        body += struct.pack('<HHI', 22, 12, 3) + wave.KSDATAFORMAT_SUBTYPE_PCM
    data = b'WAVE' + chunk(b'JUNK', b'abc') + chunk(b'fmt ', body) + chunk(b'data', bytes(range(8)))
    try:
        with wave.open(BytesIO(chunk(b'RIFF', data))) as r:
            print(r.getparams(), list(r.readframes(1)), list(r.readframes(4)))
    except wave.Error as e:
        print(e)
