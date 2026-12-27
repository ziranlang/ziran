# Covers: stdlib.gzip.open stdlib.gzip.GzipFile
import gzip

with gzip.open('archive.gz', 'wb') as output:
    print(output.write(b'first\n'))
with gzip.open('archive.gz', 'ab') as output:
    print(output.write(b'second\n'))
with gzip.GzipFile('archive.gz', 'r') as source:
    print(source.read(), source.myfileobj is source.fileobj)
with gzip.open('lines.gz', 'wt', encoding='utf-8', newline='\r\n') as output:
    print(output.write('café\ntwo\n'))
with gzip.open('lines.gz', 'rb') as source:
    print(source.read())
with gzip.open('lines.gz', 'rt', encoding='utf-8') as source:
    print(source.readlines())
try:
    gzip.open('lines.gz', 'rb', encoding='utf-8')
except ValueError as exc:
    print(str(exc))
