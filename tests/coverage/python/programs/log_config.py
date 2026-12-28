# Covers: stdlib.logging
import io
import logging
import os


stream = io.StringIO()
logging.basicConfig(stream=stream, level='INFO')
logging.basicConfig(level='DEBUG')
logging.debug('suppressed')
logging.info('value %d', 2)
logging.getLogger('client').warning('retry')
print(repr(stream.getvalue()))
logging.basicConfig(stream=stream, style='{', format='{name} {funcName} {message}', force=True)


def notice():
    logging.error('new format')


notice()
print(repr(stream.getvalue()))
path = 'events.log'
handler = logging.FileHandler(path, mode='w', encoding='utf-8', delay=True)
print(os.path.exists(path), handler.stream is None)
logging.basicConfig(handlers=[handler], style='$', force=True)
logging.critical('café')
logging.basicConfig(stream=stream, force=True)
print(handler.stream is None)
with open(path, encoding='utf-8') as f:
    print(repr(f.read()))
os.unlink(path)
for options in ({'stream': stream, 'filename': path}, {'stream': stream, 'handlers': []}):
    try:
        logging.basicConfig(force=True, **options)
    except ValueError as exc:
        print(str(exc))
logging.warning('default stream')
logging.basicConfig(filename=path, filemode='w', encoding='utf-8', force=True)
logging.error('saved ' + chr(0xdfff))
logging.basicConfig(stream=stream, force=True)
with open(path, encoding='utf-8') as f:
    print(repr(f.read()))
os.unlink(path)
with open(path, 'a', encoding='utf-8', errors='backslashreplace') as f:
    print(f.errors, f.write('hé\x00🐍\ud800/\udc80\n'), f.write(''))
with open(path, 'rb') as f:
    print(f.read())
os.unlink(path)
