# Covers: stdlib.xmlrpc.client.BytesIO stdlib.xmlrpc.client.BytesIO.close stdlib.xmlrpc.client.BytesIO.closed stdlib.xmlrpc.client.BytesIO.detach stdlib.xmlrpc.client.BytesIO.fileno stdlib.xmlrpc.client.BytesIO.flush stdlib.xmlrpc.client.BytesIO.getbuffer stdlib.xmlrpc.client.BytesIO.getvalue stdlib.xmlrpc.client.BytesIO.isatty stdlib.xmlrpc.client.BytesIO.read stdlib.xmlrpc.client.BytesIO.read1 stdlib.xmlrpc.client.BytesIO.readable stdlib.xmlrpc.client.BytesIO.readinto stdlib.xmlrpc.client.BytesIO.readinto1 stdlib.xmlrpc.client.BytesIO.readline stdlib.xmlrpc.client.BytesIO.readlines stdlib.xmlrpc.client.BytesIO.seek stdlib.xmlrpc.client.BytesIO.seekable stdlib.xmlrpc.client.BytesIO.tell stdlib.xmlrpc.client.BytesIO.truncate stdlib.xmlrpc.client.BytesIO.writable stdlib.xmlrpc.client.BytesIO.write stdlib.xmlrpc.client.BytesIO.writelines
import xmlrpc.client as rpc
import io

print(rpc.BytesIO is io.BytesIO)
f = rpc.BytesIO(b'first\nnext\n')
print(rpc.BytesIO.readable(f), rpc.BytesIO.writable(f), rpc.BytesIO.seekable(f), rpc.BytesIO.isatty(f))
print(rpc.BytesIO.closed.__get__(f), rpc.BytesIO.readline(f), rpc.BytesIO.tell(f))
print(rpc.BytesIO.readlines(f), rpc.BytesIO.seek(f, 0))
print(rpc.BytesIO.read(f, 2), rpc.BytesIO.read1(f, 1))
b = bytearray(3)
print(rpc.BytesIO.readinto(f, b), bytes(b), rpc.BytesIO.readinto1(f, b), bytes(b))
print(rpc.BytesIO.write(f, b'abc'), rpc.BytesIO.writelines(f, [b'x', b'y']), rpc.BytesIO.flush(f))
view = rpc.BytesIO.getbuffer(f)
view[0] = 65
print(rpc.BytesIO.getvalue(f))
view.release()
print(rpc.BytesIO.truncate(f, 5), rpc.BytesIO.getvalue(f))
for method in (rpc.BytesIO.detach, rpc.BytesIO.fileno):
    try:
        method(f)
    except io.UnsupportedOperation as exc:
        print(type(exc).__name__, str(exc))
print(rpc.BytesIO.close(f), rpc.BytesIO.closed.__get__(f))
