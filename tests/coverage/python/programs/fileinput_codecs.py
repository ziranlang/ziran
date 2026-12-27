# Covers: stdlib.fileinput stdlib.fileinput.hook_compressed
import fileinput
from pathlib import Path
from gzip import compress

Path('one.gz').write_bytes(compress('north\n南\n'.encode(), mtime=0))
Path('two.txt').write_text('plain\n')
Path('three.txt').write_bytes(b'caf\xe9\r\nlast')
print(list(fileinput.FileInput(['one.gz', 'two.txt'], openhook=fileinput.hook_compressed)))
print(list(fileinput.FileInput('three.txt', openhook=fileinput.hook_encoded('latin-1'))))
