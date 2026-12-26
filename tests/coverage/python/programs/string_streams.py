# Covers: stdlib.io
# Calls: stdlib.io.BytesIO.close stdlib.io.BytesIO.flush stdlib.io.StringIO.flush stdlib.io.StringIO.isatty stdlib.io.StringIO.readable stdlib.io.StringIO.readlines stdlib.io.StringIO.seekable stdlib.io.StringIO.writable
import io
s = io.StringIO('a\nb\nc'); print([l for l in s], s.read()); s.seek(0); print(s.readlines(), s.readable(), s.writable(), s.seekable(), s.isatty(), s.flush())
s = io.StringIO(); print('x', 1, file=s, flush=True); print(repr(s.getvalue())); s.seek(0); print(next(s), end='')
try: next(s)
except StopIteration as e: print('end')
b = io.BytesIO(b'1\n2'); print(list(b), b.closed); b.close()
try: b.flush()
except ValueError as e: print(e)
