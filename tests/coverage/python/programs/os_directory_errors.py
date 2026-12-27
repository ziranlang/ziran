# Covers: stdlib.os.mkdir stdlib.os.makedirs stdlib.os.remove stdlib.os.rmdir stdlib.os.link stdlib.os.rename stdlib.os.readlink stdlib.os.listdir stdlib.os.unlink
import os

os.mkdir('folder')
with open('folder/f', 'w') as stream:
    stream.write('x')
for op in (lambda: os.mkdir('folder'), lambda: os.makedirs('folder/f/sub'),
           lambda: os.makedirs('folder/f', exist_ok=True), lambda: os.makedirs('folder/child/.'),
           lambda: os.remove('folder'), lambda: os.remove('folder/z'),
           lambda: os.rmdir('folder/f'), lambda: os.rmdir('folder'),
           lambda: os.link('missing', 'a'), lambda: os.rename('missing', 'other'),
           lambda: os.readlink('folder/f'), lambda: os.listdir('folder/f'),
           lambda: os.mkdir(''), lambda: os.unlink(''), lambda: os.mkdir('nul\0dir')):
    try:
        print(op())
    except Exception as error:
        print(type(error).__name__)
