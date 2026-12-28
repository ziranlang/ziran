# Covers: stdlib._apple_support
import _apple_support as apple
import sys


class Text(str):
    def splitlines(self, *args, **kwargs):
        raise AssertionError('should use plain str')


events = []


def record(level, message):
    events.append((level, message))


raw = apple.LogStream(record, 4)
print(repr(raw), raw.writable())
for data in (b'', b'a\0b', bytearray(b'\0\0'), memoryview(b'12345')[::2]):
    print(raw.write(data))
print(events)
log = apple.SystemLog(record, 8)
print(repr(log), log.line_buffering, log.writable(), log.closed, repr(log.buffer))
for stream, wrong in ((raw, 3), (raw, 'text'), (log, b'bytes')):
    try:
        stream.write(wrong)
    except TypeError as error:
        print(str(error))
events.clear()
print(log.write(''), log.write('part'), events)
print(log.write(Text('ial\nfoo\r\n雪\x00\ntail')), events)
print(log.flush(), events)
print(log.close(), log.closed)
raw.close()
events.clear()
stdout, stderr = sys.stdout, sys.stderr
try:
    apple.init_streams(record, 2, 9)
    print('out')
    print('err', file=sys.stderr)
    sys.stdout.write('end')
    sys.stdout.flush()
finally:
    sys.stdout, sys.stderr = stdout, stderr
print(events)
events.clear()
log = apple.SystemLog(record, 0, line_buffering=False, write_through=True,
                      encoding='ascii', errors='replace')
print(log.line_buffering, log.write_through, log.errors)
print(log.write('café\nλ'), events)
print(log.close(), log.closed)
